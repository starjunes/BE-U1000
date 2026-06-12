/**
 *****************************************************************************
 *  @file       source/hal/driver/c/BE_uart_drv.c
 *  @brief      BE-U1000 UART driver (interrupt-driven, ring-buffered)
 *
 *              Ported from AC7840x ac_uart_drv.c.
 *              ARM APIs replaced with BE-U1000 SDK equivalents:
 *                GPIO_DRV_SetMuxModeSel → CRU_SetPinAF
 *                UART_DRV_*             → UART_* (bmcu_uart.h)
 *                AC_IRQ_*               → CLIC_* (basis_core_riscv.h)
 *****************************************************************************
 */
#include "hal_include.h"
#include "yx_loopbuf.h"
#include "BE_uart_reg.h"
#include "BE_uart_drv.h"
#include "bmcu_uart.h"
#include "bmcu_cru.h"
#include "be_u1000.h"
#include "bsp.h"

/* ====== Internal defines ====== */
#define _OPEN           0x80
#define _SENDING        0x01
#define UART_RX_FIFO_SZ 16

/* ====== Per-UART state ====== */
typedef struct {
    INT8U       status;         /* _OPEN | _SENDING */
    UART_CFG_T  cfg;            /* Last opened config */
    LOOP_BUF_T  rx_ring;        /* RX ring buffer */
    LOOP_BUF_T  tx_ring;        /* TX ring buffer */
    INT8U      *rx_buf;         /* RX ring buffer memory */
    INT8U      *tx_buf;         /* TX ring buffer memory */
} UART_DEV_T;

static UART_DEV_T s_uart[UART_COM_MAX];

/* ====== Helpers ====== */

static void _uart_pins_config(const UART_TBL_T *p, INT8U on)
{
    if (on) {
        CRU_SetPinAF(p->port, p->pin_tx, p->tx_af);
        CRU_SetPinAF(p->port, p->pin_rx, p->rx_af);
    } else {
        CRU_SetPinAF(p->port, p->pin_tx, 0);   /* AF0 = GPIO / disabled */
        CRU_SetPinAF(p->port, p->pin_rx, 0);
    }
}

static void _uart_hw_init(const UART_TBL_T *p)
{
    (void)p;

    /* Exact same sequence as SDK bsp_serial_init() — verified working */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_UART0);
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);

    UART_DeInit(BSP_UART_INSTANCE);

    UART_InitStruct_TypeDef init;
    UART_StructInit(&init);
    init.BaudRate   = 115200UL;
    init.DataWidth  = UART_DATAWIDTH_8B;
    init.StopBits   = UART_STOP_1BIT;
    init.Parity     = UART_PARITY_NONE;
    init.Transfer9b = UART_TRANSFER_9B_DISABLE;
    init.CtrlFIFO   = DISABLE;
    UART_Init(BSP_UART_INSTANCE, &init);

    /* Enable RX interrupt at UART peripheral level */
    UART_EnableIT(BSP_UART_INSTANCE, UART_IT_RDA);

    /* Configure UART0 interrupt in CLIC (one-time) */
    static INT8U clic_done = 0;
    if (!clic_done) {
        clic_done = 1;
        CLIC_ConfigIRQ(CLIC_UART0_IRQn,
                       CLIC_INTATTR_MODE_MACHINE,
                       1U, 1U,
                       CLIC_INTATTR_SHV_VECTORED,
                       CLIC_INTATTR_TRIG_TYPE_LEVEL,
                       CLIC_INTATTR_TRIG_POL_P);
        CLIC_EnableIRQ(CLIC_UART0_IRQn);
    }
}

/* ====== Public API ====== */

void BE_UART_InitDrv(void)
{
    YX_MEMSET(&s_uart, 0, sizeof(s_uart));

    /* Open debug UART by default if EN_DEBUG enabled */
#if EN_DEBUG > 0
    UART_CFG_T cfg;
    YX_MEMSET(&cfg, 0, sizeof(cfg));
    cfg.com     = UART_COM_0;
    cfg.baud    = 115200;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    cfg.rx_len  = 256;
    cfg.tx_len  = 1024;
    BE_UART_OpenUart(&cfg);
#endif
}

BOOLEAN BE_UART_OpenUart(UART_CFG_T *cfg)
{
    if (!cfg || cfg->com >= UART_COM_MAX) return FALSE;
    if (!cfg->tx_len || !cfg->rx_len)       return FALSE;

    INT8U com = (INT8U)cfg->com;
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p || !p->enable) return FALSE;

    UART_DEV_T *dev = &s_uart[com];

    /* If already open, close first */
    if (dev->status & _OPEN) {
        BE_UART_CloseUart(com);
    }

    /* Allocate ring buffers */
    if (!dev->rx_buf || dev->cfg.rx_len != cfg->rx_len) {
        if (dev->rx_buf) YX_DYM_Free(dev->rx_buf);
    }
    if (!dev->rx_buf) {
        dev->rx_buf = YX_DYM_Alloc(cfg->rx_len);
        if (!dev->rx_buf) return FALSE;
    }
    YX_InitLoopBuffer(&dev->rx_ring, dev->rx_buf, cfg->rx_len);

    if (!dev->tx_buf || dev->cfg.tx_len != cfg->tx_len) {
        if (dev->tx_buf) YX_DYM_Free(dev->tx_buf);
    }
    if (!dev->tx_buf) {
        dev->tx_buf = YX_DYM_Alloc(cfg->tx_len);
        if (!dev->tx_buf) return FALSE;
    }
    YX_InitLoopBuffer(&dev->tx_ring, dev->tx_buf, cfg->tx_len);

    /* Configure pins and UART hardware */
    _uart_pins_config(p, TRUE);
    _uart_hw_init(p);

    YX_MEMCPY(&dev->cfg, sizeof(dev->cfg), cfg, sizeof(UART_CFG_T));
    dev->status = _OPEN;

    return TRUE;
}

BOOLEAN BE_UART_CloseUart(INT8U com)
{
    if (com >= UART_COM_MAX) return FALSE;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return FALSE;

    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (p) {
        _uart_pins_config(p, FALSE);
        UART_DeInit((UART_TypeDef *)p->uart);
    }

    if (dev->rx_buf) { YX_DYM_Free(dev->rx_buf); dev->rx_buf = 0; }
    if (dev->tx_buf) { YX_DYM_Free(dev->tx_buf); dev->tx_buf = 0; }

    YX_MEMSET(dev, 0, sizeof(*dev));
    return TRUE;
}

INT32S BE_UART_ReadChar(INT8U com)
{
    if (com >= UART_COM_MAX) return -1;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return -1;
    return YX_ReadLoopBuffer(&dev->rx_ring);
}

BOOLEAN BE_UART_WriteChar(INT8U com, INT8U data)
{
    if (com >= UART_COM_MAX) return FALSE;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return FALSE;

    YX_WriteLoopBuffer(&dev->tx_ring, data);

    /* Kick TX if not already sending */
    OS_ENTER_CRITICAL();
    if (!(dev->status & _SENDING)) {
        dev->status |= _SENDING;
        BE_UARTx_TxIRQHandler(com);
    }
    OS_EXIT_CRITICAL();
    return TRUE;
}

BOOLEAN BE_UART_WriteBlock(INT8U com, INT8U *sptr, INT16U slen)
{
    if (!sptr || !slen) return FALSE;
    if (com >= UART_COM_MAX) return FALSE;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return FALSE;

    YX_WriteBlockLoopBuffer(&dev->tx_ring, sptr, slen);

    OS_ENTER_CRITICAL();
    if (!(dev->status & _SENDING)) {
        dev->status |= _SENDING;
        BE_UARTx_TxIRQHandler(com);
    }
    OS_EXIT_CRITICAL();
    return TRUE;
}

INT32U BE_UART_GetRecvBytes(INT8U com)
{
    if (com >= UART_COM_MAX) return 0;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return 0;
    return YX_UsedOfLoopBuffer(&dev->rx_ring);
}

UART_CFG_T *BE_UART_GetLastCfg(INT8U com)
{
    if (com >= UART_COM_MAX) return 0;
    UART_DEV_T *dev = &s_uart[com];
    if (!dev->cfg.tx_len) return 0;
    return &dev->cfg;
}

/* ====== ISR handlers (called from UART0_IRQHandler) ====== */

void BE_UARTx_TxIRQHandler(INT8U com)
{
    if (com >= UART_COM_MAX) return;
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p) return;
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    INT32S ch = YX_ReadLoopBuffer_INT(&dev->tx_ring);
    if (ch >= 0) {
        /* Wait for THR empty, then send */
        while (!(UART_GetLineStatus(uart) & UART_LINE_STATUS_THRE));
        UART_TransmitData8b(uart, (INT8U)ch);
    } else {
        /* TX ring buffer empty → stop sending */
        dev->status &= ~_SENDING;
        /* Disable TX interrupt to avoid spinning */
        UART_DisableIT(uart, UART_IT_THRE);
    }
}

void BE_UARTx_RxIRQHandler(INT8U com)
{
    if (com >= UART_COM_MAX) return;
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p) return;
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    /* Drain RX FIFO */
    while (UART_GetLineStatus(uart) & UART_LINE_STATUS_DR) {
        INT8U data = UART_ReceiveData8b(uart);
        YX_WriteLoopBuffer_INT(&dev->rx_ring, data);
    }
}

/* ====== UART0 ISR (registered in CLIC vector table as UART0_IRQHandler) ====== */
void __attribute__((interrupt)) UART0_IRQHandler(void)
{
    UART_TypeDef *uart = (UART_TypeDef *)BSP_UART_INSTANCE;

    /* Read IIR to identify interrupt source.
     * Reading IIR auto-clears RX interrupts on BE-U1000. */
    uint32_t iid = uart->IIR & UART_IIR_IID_Msk;

    switch (iid) {
    case UART_IIR_IID_RX_DATA_AVAILABLE:    /* 0x4 */
    case UART_IIR_IID_CHAR_TIMEOUT:         /* 0xC — FIFO timeout */
        BE_UARTx_RxIRQHandler(0);
        break;
    case UART_IIR_IID_THR_EMPTY:            /* 0x2 */
        BE_UARTx_TxIRQHandler(0);
        break;
    default:
        break;
    }
}
