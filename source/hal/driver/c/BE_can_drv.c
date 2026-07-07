/******************************************************************************
**
** Filename:     BE_can_drv.c
** Copyright:
** Description:  CAN 驱动实现（适配 BE-U1000 平台）
**
*******************************************************************************
**             Revision history
**-----------------------------------------------------------------------------
**| 2026/06/18 | 刘俊 |  创建文件
*******************************************************************************/
#include "hal_include.h"
#include "BE_can_drv.h"
#include "bmcu_canfd.h"
#include "bmcu_cru.h"
/* IRQ functions provided by os_bsp.h */

/*
********************************************************************************
* 宏定义
********************************************************************************
*/
#define MAX_DIAG_IDS            4

/*
********************************************************************************
* 波特率配置表（BE-U1000 CAN 时钟 80MHz）
********************************************************************************
*/
typedef struct {
    INT16U prescaler;
    INT8U  sjw;
    INT16U ts1;
    INT8U  ts2;
} CAN_BITRATE_CFG_T;

static const CAN_BITRATE_CFG_T s_bitrate_ap[CAN_BAUD_MAX] = {
    {640, 1, 7, 2},     /* 125K: 80MHz / 640 / (1+7+2) */
    {320, 1, 7, 2},     /* 250K: 80MHz / 320 / 10 */
    {160, 1, 7, 2},     /* 500K: 80MHz / 160 / 10 */
    {100, 1, 7, 2},     /* 800K: 80MHz / 100 / 10 */
    {80,  1, 7, 2},     /* 1M:   80MHz / 80  / 10 */
};

static const CAN_BITRATE_CFG_T s_bitrate_dp[CANFD_BAUD_MAX] = {
    {40, 1, 7, 2},      /* 2M: 80MHz / 40 / 10 */
    {20, 1, 7, 2},      /* 4M: 80MHz / 20 / 10 */
    {16, 1, 7, 2},      /* 5M: 80MHz / 16 / 10 */
};

/*
********************************************************************************
* 数据结构定义
********************************************************************************
*/
typedef struct {
    CAN_DATA_T *pmsg;
    INT16U     used;
    INT16U     pos;
    INT16U     max;
} CAN_Q_T;

typedef struct {
    INT8U        status;
    INT8U        mode;
    CAN_Q_T      recv_norm;
    CAN_Q_T      recv_diag;
    CAN_Q_T      send_q;
    INT32U       tx_busy;
    CAN_SEND_CFG_T send_cfg;
    INT32U       diag_ids[MAX_DIAG_IDS];
} CAN_DEV_T;

/*
********************************************************************************
* 模块变量
********************************************************************************
*/
static CAN_DEV_T s_can[CAN_COM_MAX];

static CAN_DATA_T s_buf_recv_norm[CAN_COM_MAX][CAN_RECV_NORM_SIZE];
static CAN_DATA_T s_buf_recv_diag[CAN_COM_MAX][CAN_RECV_DIAG_SIZE];
static CAN_DATA_T s_buf_send[CAN_COM_MAX][CAN_SEND_QUEUE_SIZE];

static CanSendCallback s_cb_send = NULL;

/*
********************************************************************************
* 内部函数声明
********************************************************************************
*/
static void _pinmux_init(INT8U com);
static void _can_clk_enable(INT8U com);
static BOOLEAN _hw_init(INT8U com, CAN_CFG_T *cfg);
static CANFD_OpMode_TypeDef _mode_map(INT8U mode);
static INT8U _dlc2bytes(CANFD_DLC_TypeDef dlc);
static CANFD_DLC_TypeDef _bytes2dlc(INT8U bytes);
static BOOLEAN _is_diag(INT8U com, INT32U id);
static BOOLEAN _send_ok(INT8U com, INT32U id);
static BOOLEAN _hw_send(INT8U com, CAN_DATA_T *data);
static void _rx_isr(INT8U com);
static void _tx_isr(INT8U com);
static void _err_isr(INT8U com);

static void _q_init(CAN_Q_T *q, CAN_DATA_T *buf, INT16U max);
static BOOLEAN _q_put(CAN_Q_T *q, CAN_DATA_T *d);
static BOOLEAN _q_put_isr(CAN_Q_T *q, CAN_DATA_T *d);
static BOOLEAN _q_get(CAN_Q_T *q, CAN_DATA_T *d);
static BOOLEAN _q_get_isr(CAN_Q_T *q, CAN_DATA_T *d);
static INT16U _q_cnt(CAN_Q_T *q);

/*****************************************************************************
** 队列操作
*****************************************************************************/

static void _q_init(CAN_Q_T *q, CAN_DATA_T *buf, INT16U max)
{
    q->pmsg = buf;
    q->used = 0;
    q->pos  = 0;
    q->max  = max;
}

static BOOLEAN _q_put(CAN_Q_T *q, CAN_DATA_T *d)
{
    volatile INT32U sr;
    OS_ENTER_CRITICAL();
    if (q->used >= q->max) { OS_EXIT_CRITICAL(); return FALSE; }
    q->pmsg[(q->pos + q->used) % q->max] = *d;
    q->used++;
    OS_EXIT_CRITICAL();
    return TRUE;
}

static BOOLEAN _q_put_isr(CAN_Q_T *q, CAN_DATA_T *d)
{
    if (q->used >= q->max) return FALSE;
    q->pmsg[(q->pos + q->used) % q->max] = *d;
    q->used++;
    return TRUE;
}

static BOOLEAN _q_get(CAN_Q_T *q, CAN_DATA_T *d)
{
    volatile INT32U sr;
    OS_ENTER_CRITICAL();
    if (q->used == 0) { OS_EXIT_CRITICAL(); return FALSE; }
    *d = q->pmsg[q->pos];
    q->pos = (q->pos + 1) % q->max;
    q->used--;
    OS_EXIT_CRITICAL();
    return TRUE;
}

static BOOLEAN _q_get_isr(CAN_Q_T *q, CAN_DATA_T *d)
{
    if (q->used == 0) return FALSE;
    *d = q->pmsg[q->pos];
    q->pos = (q->pos + 1) % q->max;
    q->used--;
    return TRUE;
}

static INT16U _q_cnt(CAN_Q_T *q)
{
    volatile INT32U sr;
    INT16U n;
    OS_ENTER_CRITICAL();
    n = q->used;
    OS_EXIT_CRITICAL();
    return n;
}

/*****************************************************************************
** DLC 转换
*****************************************************************************/

static INT8U _dlc2bytes(CANFD_DLC_TypeDef dlc)
{
    static const INT8U t[] = {0,1,2,3,4,5,6,7,8,12,16,20,24,32,48,64};
    return (dlc <= 0xF) ? t[dlc] : 0;
}

static CANFD_DLC_TypeDef _bytes2dlc(INT8U bytes)
{
    if (bytes <= 8)       return (CANFD_DLC_TypeDef)bytes;
    else if (bytes <= 12) return CANFD_DLC_12BYTES;
    else if (bytes <= 16) return CANFD_DLC_16BYTES;
    else if (bytes <= 20) return CANFD_DLC_20BYTES;
    else if (bytes <= 24) return CANFD_DLC_24BYTES;
    else if (bytes <= 32) return CANFD_DLC_32BYTES;
    else if (bytes <= 48) return CANFD_DLC_48BYTES;
    else                  return CANFD_DLC_64BYTES;
}

/*****************************************************************************
** 模式转换
*****************************************************************************/

static CANFD_OpMode_TypeDef _mode_map(INT8U mode)
{
    switch (mode) {
        case CAN_MODE_NORMAL:          return CANFD_OPMODE_NORMAL;
        case CAN_MODE_LOOPBACK:        return CANFD_OPMODE_LOOPBACK;
        case CAN_MODE_SILENT:          return CANFD_OPMODE_SNOOP;
        case CAN_MODE_SILENT_LOOPBACK: return CANFD_OPMODE_LOOPBACK;
        default:                        return CANFD_OPMODE_NORMAL;
    }
}

/*****************************************************************************
** 诊断 ID 判断
*****************************************************************************/

static BOOLEAN _is_diag(INT8U com, INT32U id)
{
    INT8U i;
    for (i = 0; i < MAX_DIAG_IDS; i++) {
        if (s_can[com].diag_ids[i] == 0) break;
        if (s_can[com].diag_ids[i] == id) return TRUE;
    }
    return FALSE;
}

/*****************************************************************************
** 发送许可判断
*****************************************************************************/

static BOOLEAN _send_ok(INT8U com, INT32U id)
{
    CAN_SEND_CFG_T *c = &s_can[com].send_cfg;
    switch (c->policy) {
        case CAN_SEND_DISABLE:   return FALSE;
        case CAN_SEND_ALL:       return TRUE;
        case CAN_SEND_UDS:       return (id == c->uds_id);
        case CAN_SEND_NM:        return (id == c->nm_id);
        case CAN_SEND_UDS_NM:    return (id == c->uds_id) || (id == c->nm_id);
        case CAN_SEND_UDS_APP:   return (id == c->uds_id) || (id != c->nm_id);
        default:                 return FALSE;
    }
}

/*****************************************************************************
** 硬件发送（BE-U1000: CANFD_Transmit 自动分配 TX Buffer）
*****************************************************************************/

static BOOLEAN _hw_send(INT8U com, CAN_DATA_T *data)
{
    const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
    CANFD_TxMsg_TypeDef msg;
    INT8U i, buf;

    if (!reg) return FALSE;

    msg.IDE = (data->idtype) ? CANFD_IDE_EXT : CANFD_IDE_STD;
    if (msg.IDE == CANFD_IDE_STD)
        msg.StdId = data->id;
    else
        msg.ExtId = data->id;

    msg.RTR = (data->datatype) ? CANFD_RTR_REMOTE : CANFD_RTR_DATA;
    msg.DLC = _bytes2dlc(data->dlc);
    msg.EDL = (data->encanfd) ? CANFD_EDL_CANFD : CANFD_EDL_CAN;
    msg.BRS = (data->brs) ? CANFD_BRS_ENABLE : CANFD_BRS_DISABLE;
    msg.EFC = CANFD_EFC_DISABLE;
    msg.MM  = 0;

    if (data->dlc > 64) return FALSE;
    for (i = 0; i < data->dlc; i++)
        msg.Data[i] = data->data[i];

    /* CANFD_Transmit auto-allocates a TX buffer, returns its index (0-31) or 0xFF */
    buf = CANFD_Transmit(reg->can_base, &msg);
    if (buf == CANFD_TX_NO_BUFFER) return FALSE;

    s_can[com].tx_busy |= (1UL << buf);
    return TRUE;
}

/*****************************************************************************
** 引脚复用配置（BE-U1000: CRU 集中式引脚复用）
*****************************************************************************/

static void _pinmux_init(INT8U com)
{
    const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
    if (!reg) return;

    /* BE-U1000 引脚复用由 CRU 集中管理，不需要 GPIO_Init */
    CRU_SetPinAF(reg->tx_port, reg->tx_pin, reg->tx_af);
    CRU_SetPinAF(reg->rx_port, reg->rx_pin, reg->rx_af);
}

/*****************************************************************************
** CAN 时钟使能
*****************************************************************************/

static void _can_clk_enable(INT8U com)
{
    (void)com;
    /* CAN 控制器时钟: CANx2CLK = 100MHz (PLL/2), CANCLK = 50MHz */
    CRU_SetCANx2CLKPrescaler(CRU_CLK_DIV_2);
    CRU_CANx2CLKPrescaler_Enable();
    CRU_SetCANx2CLKSource(CRU_CLK_SRC_PLL);

    /* 使能 CAN 控制器 APB 时钟 */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_CANFD0);
}

/*****************************************************************************
** 硬件初始化
*****************************************************************************/

static BOOLEAN _hw_init(INT8U com, CAN_CFG_T *cfg)
{
    const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
    const CAN_BITRATE_CFG_T *ap, *dp;

    if (!reg) return FALSE;
    if (cfg->baud >= CAN_BAUD_MAX || cfg->fd_baud >= CANFD_BAUD_MAX)
        return FALSE;

    ap = &s_bitrate_ap[cfg->baud];
    dp = &s_bitrate_dp[cfg->fd_baud];

    CANFD_InitStruct_TypeDef init;
    init.Mode          = _mode_map(cfg->mode);
    init.AP_Prescaler  = ap->prescaler;
    init.AP_SJW        = ap->sjw;
    init.AP_TS1        = ap->ts1;
    init.AP_TS2        = ap->ts2;
    init.DP_Prescaler  = dp->prescaler;
    init.DP_SJW        = dp->sjw;
    init.DP_TS1        = dp->ts1;
    init.DP_TS2        = dp->ts2;
    init.DP_TDC        = (cfg->fd_baud >= CANFD_BAUD_2M) ? ENABLE : DISABLE;
    init.DP_TDCOFF     = 0;
    init.BRSD          = DISABLE;
    init.DAR           = DISABLE;
    init.DPEE          = DISABLE;
    init.ABR           = cfg->en_abr ? ENABLE : DISABLE;

    CANFD_Init(reg->can_base, &init);
    CANFD_RequestMode(reg->can_base, CANFD_OPMODE_NORMAL);

    CANFD_EnableIT(reg->can_base, CANFD_IT_RXOK);
    CANFD_EnableIT(reg->can_base, CANFD_IT_TXOK);
    CANFD_EnableIT(reg->can_base, CANFD_IT_ERROR);
    CANFD_EnableIT(reg->can_base, CANFD_IT_BSOFF);

    return TRUE;
}

/*****************************************************************************
** RX 中断处理
*****************************************************************************/

static void _rx_isr(INT8U com)
{
    const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
    CANFD_RxMsg_TypeDef rx;
    CAN_DATA_T d;
    INT8U i;

    if (!reg) return;

    while (CANFD_RX_FIFO_GetFillLevel(reg->can_base, CANFD_RX_FIFO0) > 0) {
        CANFD_Receive(reg->can_base, CANFD_RX_FIFO0, &rx);

        memset(&d, 0, sizeof(d));
        d.id      = (rx.IDE == CANFD_IDE_STD) ? rx.StdId : rx.ExtId;
        d.idtype  = (INT8U)rx.IDE;
        d.datatype= (INT8U)rx.RTR;
        d.dlc     = _dlc2bytes(rx.DLC);
        d.encanfd = (rx.EDL == CANFD_EDL_CANFD) ? 1 : 0;
        d.brs     = (rx.BRS == CANFD_BRS_ENABLE) ? 1 : 0;

        for (i = 0; i < d.dlc && i < 64; i++)
            d.data[i] = rx.Data[i];

        if (_is_diag(com, d.id))
            _q_put_isr(&s_can[com].recv_diag, &d);
        else
            _q_put_isr(&s_can[com].recv_norm, &d);
    }
}

/*****************************************************************************
** TX 中断处理
*****************************************************************************/

static void _tx_isr(INT8U com)
{
    const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
    INT8U i;

    if (!reg) return;

    /* Clear completion status for all busy buffers */
    for (i = 0; i < 32; i++) {
        uint32_t mask = (1UL << i);
        if ((s_can[com].tx_busy & mask) &&
            (CANFD_TransmitStatus(reg->can_base, i) == CANFD_TX_STATUS_OK)) {
            s_can[com].tx_busy &= ~mask;
        }
    }

    s_can[com].status &= ~CAN_STATUS_SENDING;

    /* Push next frame from send queue */
    CAN_DATA_T d;
    if (_q_get_isr(&s_can[com].send_q, &d)) {
        if (_hw_send(com, &d))
            s_can[com].status |= CAN_STATUS_SENDING;
    }
}

/*****************************************************************************
** 错误中断处理
*****************************************************************************/

static void _err_isr(INT8U com)
{
    const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
    CANFD_TypeDef *base;
    uint32_t isr_val;

    if (!reg) return;

    base    = reg->can_base;
    isr_val = base->ISR;

    if (isr_val & (1UL << CANFD_IT_BSOFF)) {
        CANFD_ClearIT(base, CANFD_IT_BSOFF);
        s_can[com].status |= CAN_STATUS_BUSOFF;
    }

    if (isr_val & (1UL << CANFD_IT_ERROR)) {
        CANFD_ClearIT(base, CANFD_IT_ERROR);
        if (CANFD_IsActiveFlag(base, CANFD_FLAG_ERRWRN))
            s_can[com].status |= CAN_STATUS_PASSIVE;
    }

    if (isr_val & (1UL << CANFD_IT_ARBLOST))
        CANFD_ClearIT(base, CANFD_IT_ARBLOST);

    if (isr_val & (1UL << CANFD_IT_RXFOFLW))
        CANFD_ClearIT(base, CANFD_IT_RXFOFLW);
}

/*****************************************************************************
** 统一中断入口
*****************************************************************************/

void __attribute__((interrupt)) CAN_IRQHandler(void)
{
    INT8U i;
    static INT8U last_com = 0;
    uint32_t isr_val;

    for (i = 0; i < CAN_COM_MAX; i++) {
        INT8U com = (last_com + i) % CAN_COM_MAX;

        if (!(s_can[com].status & CAN_STATUS_OPEN))
            continue;

        const CAN_REG_T *reg = BE_CAN_GetRegInfo(com);
        if (!reg) continue;

        isr_val = reg->can_base->ISR;

        if (isr_val & (1UL << CANFD_IT_RXOK)) {
            CANFD_ClearIT(reg->can_base, CANFD_IT_RXOK);
            _rx_isr(com);
            last_com = com;
            return;
        }

        if (isr_val & (1UL << CANFD_IT_TXOK)) {
            CANFD_ClearIT(reg->can_base, CANFD_IT_TXOK);
            _tx_isr(com);
            last_com = com;
            return;
        }

        if (isr_val & ((1UL << CANFD_IT_ERROR)  |
                       (1UL << CANFD_IT_BSOFF)  |
                       (1UL << CANFD_IT_ARBLOST)|
                       (1UL << CANFD_IT_RXFOFLW))) {
            _err_isr(com);
            last_com = com;
            return;
        }
    }
}

/*****************************************************************************
** 公共 API
*****************************************************************************/

void BE_CAN_InitDrv(void)
{
    memset(s_can, 0, sizeof(s_can));
    memset(s_buf_recv_norm, 0, sizeof(s_buf_recv_norm));
    memset(s_buf_recv_diag, 0, sizeof(s_buf_recv_diag));
    memset(s_buf_send, 0, sizeof(s_buf_send));
}

BOOLEAN BE_CAN_OpenCan(CAN_CFG_T *cfg)
{
    INT8U com;

    if (!cfg || cfg->com >= CAN_COM_MAX) return FALSE;
    if (s_can[cfg->com].status & CAN_STATUS_OPEN) return FALSE;

    com = cfg->com;

    _q_init(&s_can[com].recv_norm,  s_buf_recv_norm[com], CAN_RECV_NORM_SIZE);
    _q_init(&s_can[com].recv_diag,  s_buf_recv_diag[com], CAN_RECV_DIAG_SIZE);
    _q_init(&s_can[com].send_q,     s_buf_send[com],      CAN_SEND_QUEUE_SIZE);

    s_can[com].send_cfg.policy   = CAN_SEND_ALL;
    s_can[com].send_cfg.uds_id   = 0x74C;
    s_can[com].send_cfg.nm_id    = 0x600;
    s_can[com].diag_ids[0] = 0x74C;
    s_can[com].diag_ids[1] = 0x7DF;

    _pinmux_init(com);
    _can_clk_enable(com);

    if (!_hw_init(com, cfg)) return FALSE;

    s_can[com].status = CAN_STATUS_OPEN;
    s_can[com].mode   = cfg->mode;

    return TRUE;
}

BOOLEAN BE_CAN_CloseCan(INT8U com)
{
    const CAN_REG_T *reg;
    if (com >= CAN_COM_MAX || !(s_can[com].status & CAN_STATUS_OPEN))
        return FALSE;

    reg = BE_CAN_GetRegInfo(com);
    if (!reg) return FALSE;

    CANFD_DisableIT(reg->can_base, CANFD_IT_RXOK);
    CANFD_DisableIT(reg->can_base, CANFD_IT_TXOK);
    CANFD_DisableIT(reg->can_base, CANFD_IT_ERROR);
    CANFD_DisableIT(reg->can_base, CANFD_IT_BSOFF);

    CANFD_DeInit(reg->can_base);
    memset(&s_can[com], 0, sizeof(CAN_DEV_T));

    return TRUE;
}

BOOLEAN BE_CAN_IsOpened(INT8U com)
{
    if (com >= CAN_COM_MAX) return FALSE;
    return (s_can[com].status & CAN_STATUS_OPEN) ? TRUE : FALSE;
}

BOOLEAN BE_CAN_SendData(INT8U com, CAN_DATA_T *data)
{
    volatile INT32U sr;

    if (!data || com >= CAN_COM_MAX || !(s_can[com].status & CAN_STATUS_OPEN))
        return FALSE;

    if (!_send_ok(com, data->id)) return FALSE;
    if (s_cb_send) s_cb_send(com, data);
    if (!_q_put(&s_can[com].send_q, data)) return FALSE;

    OS_ENTER_CRITICAL();
    if (!(s_can[com].status & CAN_STATUS_SENDING)) {
        CAN_DATA_T d;
        if (_q_get_isr(&s_can[com].send_q, &d)) {
            if (_hw_send(com, &d))
                s_can[com].status |= CAN_STATUS_SENDING;
        }
    }
    OS_EXIT_CRITICAL();

    return TRUE;
}

BOOLEAN BE_CAN_SendDataDir(INT8U com, CAN_DATA_T *data)
{
    volatile INT32U sr;
    BOOLEAN ok;

    if (!data || com >= CAN_COM_MAX || !(s_can[com].status & CAN_STATUS_OPEN))
        return FALSE;

    if (!_send_ok(com, data->id)) return FALSE;
    if (s_cb_send) s_cb_send(com, data);

    OS_ENTER_CRITICAL();
    ok = _hw_send(com, data);
    if (ok) s_can[com].status |= CAN_STATUS_SENDING;
    OS_EXIT_CRITICAL();

    return ok;
}

BOOLEAN BE_CAN_ReadData(INT8U com, CAN_DATA_T *data)
{
    if (!data || com >= CAN_COM_MAX || !(s_can[com].status & CAN_STATUS_OPEN))
        return FALSE;
    return _q_get(&s_can[com].recv_norm, data);
}

BOOLEAN BE_CAN_ReadDataDiag(INT8U com, CAN_DATA_T *data)
{
    if (!data || com >= CAN_COM_MAX || !(s_can[com].status & CAN_STATUS_OPEN))
        return FALSE;
    return _q_get(&s_can[com].recv_diag, data);
}

INT16U BE_CAN_GetRecvCount(INT8U com)
{
    if (com >= CAN_COM_MAX) return 0;
    return _q_cnt(&s_can[com].recv_norm);
}

INT16U BE_CAN_GetRecvDiagCount(INT8U com)
{
    if (com >= CAN_COM_MAX) return 0;
    return _q_cnt(&s_can[com].recv_diag);
}

BOOLEAN BE_CAN_SetFilterList(INT8U com, INT8U idtype, INT8U idnum, INT32U *pfilterid)
{
    const CAN_REG_T *reg;
    INT8U i;

    if (com >= CAN_COM_MAX || !pfilterid || idnum == 0) return FALSE;
    reg = BE_CAN_GetRegInfo(com);
    if (!reg) return FALSE;

    for (i = 0; i < idnum && i < 32; i++) {
        CANFD_FilterInitStruct_TypeDef f;
        f.Index    = i;
        f.Ctrl     = ENABLE;
        f.IDE      = (idtype) ? CANFD_IDE_EXT : CANFD_IDE_STD;
        f.CtrlIDE  = ENABLE;
        f.RTR      = CANFD_RTR_DATA;
        f.CtrlRTR  = DISABLE;
        f.SRR      = CANFD_RTR_DATA;
        f.CtrlSRR  = DISABLE;

        if (idtype) {
            f.ExtId     = pfilterid[i];
            f.ExtIdMask = 0x1FFFFFFF;
        } else {
            f.StdId     = pfilterid[i];
            f.StdIdMask = 0x7FF;
        }

        CANFD_FilterInit(reg->can_base, &f);
    }

    return TRUE;
}

BOOLEAN BE_CAN_SetFilterMask(INT8U com, INT8U idtype, INT8U idnum,
                              INT32U *pfilterid, INT32U *pmaskid)
{
    const CAN_REG_T *reg;
    INT8U i;

    if (com >= CAN_COM_MAX || !pfilterid || !pmaskid || idnum == 0) return FALSE;
    reg = BE_CAN_GetRegInfo(com);
    if (!reg) return FALSE;

    for (i = 0; i < idnum && i < 32; i++) {
        CANFD_FilterInitStruct_TypeDef f;
        f.Index    = i;
        f.Ctrl     = ENABLE;
        f.IDE      = (idtype) ? CANFD_IDE_EXT : CANFD_IDE_STD;
        f.CtrlIDE  = ENABLE;
        f.RTR      = CANFD_RTR_DATA;
        f.CtrlRTR  = DISABLE;
        f.SRR      = CANFD_RTR_DATA;
        f.CtrlSRR  = DISABLE;

        if (idtype) {
            f.ExtId     = pfilterid[i];
            f.ExtIdMask = pmaskid[i];
        } else {
            f.StdId     = pfilterid[i];
            f.StdIdMask = pmaskid[i];
        }

        CANFD_FilterInit(reg->can_base, &f);
    }

    return TRUE;
}

BOOLEAN BE_CAN_SetFilterSingle(INT8U com, INT8U index, INT8U idtype,
                                INT32U filterid, INT32U maskid, BOOLEAN enable)
{
    const CAN_REG_T *reg;
    CANFD_FilterInitStruct_TypeDef f;

    if (com >= CAN_COM_MAX || index >= 32) return FALSE;
    reg = BE_CAN_GetRegInfo(com);
    if (!reg) return FALSE;

    f.Index    = index;
    f.Ctrl     = enable ? ENABLE : DISABLE;
    f.IDE      = (idtype) ? CANFD_IDE_EXT : CANFD_IDE_STD;
    f.CtrlIDE  = ENABLE;
    f.RTR      = CANFD_RTR_DATA;
    f.CtrlRTR  = DISABLE;
    f.SRR      = CANFD_RTR_DATA;
    f.CtrlSRR  = DISABLE;

    if (idtype) {
        f.ExtId     = filterid;
        f.ExtIdMask = maskid;
    } else {
        f.StdId     = filterid;
        f.StdIdMask = maskid;
    }

    CANFD_FilterInit(reg->can_base, &f);

    return TRUE;
}

BOOLEAN BE_CAN_SetDiagIds(INT8U com, INT8U idnum, INT32U *pdiagids)
{
    INT8U i;

    if (com >= CAN_COM_MAX || !pdiagids || idnum == 0 || idnum > MAX_DIAG_IDS)
        return FALSE;

    for (i = 0; i < MAX_DIAG_IDS; i++) {
        if (i < idnum)
            s_can[com].diag_ids[i] = pdiagids[i];
        else
            s_can[com].diag_ids[i] = 0;
    }

    return TRUE;
}

BOOLEAN BE_CAN_SetSendPolicy(INT8U com, CAN_SEND_CFG_T *cfg)
{
    if (com >= CAN_COM_MAX || !cfg) return FALSE;
    s_can[com].send_cfg = *cfg;
    return TRUE;
}

BOOLEAN BE_CAN_BusoffRecovery(INT8U com)
{
    const CAN_REG_T *reg;
    if (com >= CAN_COM_MAX) return FALSE;

    s_can[com].status &= ~CAN_STATUS_BUSOFF;
    reg = BE_CAN_GetRegInfo(com);
    if (!reg) return FALSE;

    CANFD_RequestMode(reg->can_base, CANFD_OPMODE_BR);
    while (!CANFD_IsActiveFlag(reg->can_base, CANFD_FLAG_NORMAL)) {
        ;
    }

    return TRUE;
}

BOOLEAN BE_CAN_GetStatus(INT8U com, CAN_STATUS_T *status)
{
    const CAN_REG_T *reg;

    if (com >= CAN_COM_MAX || !status) return FALSE;

    reg = BE_CAN_GetRegInfo(com);
    if (!reg) return FALSE;

    memset(status, 0, sizeof(CAN_STATUS_T));
    status->busoff  = (s_can[com].status & CAN_STATUS_BUSOFF)  ? TRUE : FALSE;
    status->passive = (s_can[com].status & CAN_STATUS_PASSIVE) ? TRUE : FALSE;
    status->warning = CANFD_IsActiveFlag(reg->can_base, CANFD_FLAG_ERRWRN) ? TRUE : FALSE;
    status->rec     = CANFD_GetReceiveErrorCounter(reg->can_base);
    status->tec     = CANFD_GetTransmitErrorCounter(reg->can_base);

    return TRUE;
}

void BE_CAN_RegisterSendCallback(CanSendCallback callback)
{
    s_cb_send = callback;
}