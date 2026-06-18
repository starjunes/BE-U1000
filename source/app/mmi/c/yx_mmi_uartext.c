/********************************************************************************
**
** 文件名:     yx_mmi_uartext.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现串口扩展功能
**
*********************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者   |  修改记录
**===============================================================================
**| 2014/05/22 | 叶德焰 |  创建第一版本
********************************************************************************/
#include "yx_include.h"
#include "yx_dym_drv.h"
#include "hal_flash_drv.h"
#include "dal_gpio_cfg.h"
#include "yx_debug.h"
#include "yx_mmi_uartext.h"

#if EN_MMI > 0
#include "yx_mmi_drv.h"
#include "hal_can_drv.h"
#include "yx_uds_did.h"
#include "yx_loopbuf.h"
/*
********************************************************************************
* 定义模块配置参数
********************************************************************************
*/
#define PERIOD_LOW          _TICK, 2
#define PERIOD_HIGH         _TICK, 1

#define UARTEXT_START       UART_COM_DEBUG
// can虚拟串口
#define UARTEXT_CAN         CAN_COM_0
#define GZ_RECV_ID          0x7F0          /* 工装测试接收ID */
#define GZ_SEND_ID          0x7F1          /* 工装测试发送ID */
#define URTEXT_CAN_SIZE     256
/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef struct {
    LOOP_BUF_T send_loop; 
    LOOP_BUF_T recv_loop;
    INT8U      sendBuf[URTEXT_CAN_SIZE];
    INT8U      recvBuf[URTEXT_CAN_SIZE];
} EXT_CAN_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_scantmr;

static EXT_CAN_T s_ext_can;

INT16U g_gz_reced = 0;

/*****************************************************************************
**  函数名:  IsFactoryMode
**  函数描述: 是否为工厂模式
**  参数:    无
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
static BOOLEAN IsFactoryMode(void)
{
    INT8U len;
    INT8U* pData;
    pData = YX_UDS_DID_GetDidData(DID_NUM_742B, &len);
    if ((pData != NULL) && (len == 1)) {
        if (pData[0] == 0x01) {
            return TRUE;
        }
    }
    return FALSE;
}

/*****************************************************************************
**  函数名:  ExtCanHdl
**  函数描述  : can扩展为串口通道处理
**  参数:    无
**  返回:    无
*****************************************************************************/
static void ExtCanHdl(void) 
{
    STREAM_T   *wstrm;    
    INT32U     i, readlen;
    CAN_DATA_T candata;
    
    static INT8U period = 0;   

    readlen = YX_UsedOfLoopBuffer_INT(&s_ext_can.send_loop);
    if (readlen) {
        candata.id       = GZ_SEND_ID;
        candata.dlc      = 8;
        candata.index    = 16;
        candata.idtype   = CAN_ID_TYPE_STD;
        candata.datatype = CAN_RTR_TYPE_DATA;
        memset(candata.data, 0x7E, 8);

        // 1次最多发8字节
        if (readlen > 8) {
            readlen = 8;
        }
        
        for (i = 0; i < readlen; i++) {
            candata.data[i] = YX_ReadLoopBuffer(&s_ext_can.send_loop);
        } 

        HAL_CAN_SendData(UARTEXT_CAN, &candata); 
    }
    
    // 接收处理
    if (YX_UsedOfLoopBuffer_INT(&s_ext_can.recv_loop)) {
        // 100ms上报
        if (++period >= 10) {    
            period = 0;
            readlen = YX_UsedOfLoopBuffer_INT(&s_ext_can.recv_loop);
            wstrm = YX_STREAM_GetBufferStream();
            YX_WriteBYTE_Strm(wstrm, UART_EXT_CAN + 1);
            YX_WriteHWORD_Strm(wstrm, readlen);
            for (i = 0; i < readlen; i++) {
                YX_WriteBYTE_Strm(wstrm, (INT8U)YX_ReadLoopBuffer(&s_ext_can.recv_loop));
            }
            YX_MMI_DirSend(UP_PE_CMD_UART_DATA_SEND, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
        }

        // 固定长度上报
        readlen = YX_UsedOfLoopBuffer_INT(&s_ext_can.recv_loop);
        if (readlen > 80) {
            readlen = 80;
            wstrm = YX_STREAM_GetBufferStream();
            YX_WriteBYTE_Strm(wstrm, UART_EXT_CAN + 1);
            YX_WriteHWORD_Strm(wstrm, readlen);
            for (i = 0; i < readlen; i++) {
                YX_WriteBYTE_Strm(wstrm, (INT8U)YX_ReadLoopBuffer(&s_ext_can.recv_loop));
            }
            YX_MMI_DirSend(UP_PE_CMD_UART_DATA_SEND, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
        }
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_SET_UART_PARA
** 函数描述:   设置扩展串口参数
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_SET_UART_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U port, databit, stopbit, checkbit;
    INT32U baud;
    UART_CFG_T cfg;
    STREAM_T rstrm;
    STREAM_T *wstrm;
    
    YX_InitStrm(&rstrm, data, datalen);
    port     = YX_ReadBYTE_Strm(&rstrm);
    baud     = YX_ReadLONG_Strm(&rstrm);
    databit  = YX_ReadBYTE_Strm(&rstrm);
    stopbit  = YX_ReadBYTE_Strm(&rstrm);
    checkbit = YX_ReadBYTE_Strm(&rstrm);
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, port);
    if (port - 1 >= UART_EXT_MAX) {
        YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
        YX_MMI_DirSend(UP_PE_ACK_SET_UART_PARA, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
        return;
    }
    
    switch (databit)
    {
    case 0x01:
        databit = UART_DATABIT_5;
        break;
    case 0x02:
        databit = UART_DATABIT_6;
        break; 
    case 0x03:
        databit = UART_DATABIT_7;
        break;   
     case 0x04:
        databit = UART_DATABIT_8;
        break;         
     case 0x05:
        databit = UART_DATABIT_9;
        break;
    default:
        databit = UART_DATABIT_8;
        break;
    }
    
    switch (stopbit)
    {
    case 0x01:
        stopbit = UART_STOPBIT_1;    
        break;
    case 0x02:
        stopbit = UART_STOPBIT_2;
        break;
    case 0x03:
        stopbit = UART_STOPBIT_0_5;
        break;
    case 0x04:
        stopbit = UART_STOPBIT_1_5;
        break;
    default:
        stopbit = UART_STOPBIT_1;
        break;
    }
    
    switch (checkbit)
    {
    case 0x01:
        checkbit = UART_PARITY_DISABLED;    
        break;
    case 0x02:
        checkbit = UART_PARITY_EVEN;
        break;
    case 0x03:
        checkbit = UART_PARITY_ODD;
        break;
    #if 0
    case 0x04:
        checkbit = UART_PARITY_SPACE;
        break;
    case 0x05:
        checkbit = UART_PARITY_MARK;
        break;    
    #endif    
    default:
        checkbit = UART_PARITY_DISABLED;
        break;
    }
    
    cfg.com     = UARTEXT_START + port - 1;
    cfg.baud    = baud;
    cfg.parity  = checkbit;
    cfg.databit = databit;
    cfg.stopbit = stopbit;
    
    cfg.rx_fcm = UART_FCM_NULL;
    cfg.tx_fcm = UART_FCM_NULL;
    
    cfg.rx_len = 1024;
    cfg.tx_len = 1024;
    if ((port - 1) == UART_EXT_CAN) {    // can虚拟串口默认成功
        YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
    } else {
        if (BE_UART_OpenUart(&cfg)) {
            YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
        } else {
            YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
        }
    }

    YX_MMI_DirSend(UP_PE_ACK_SET_UART_PARA, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
    
    if (baud <= 19200) {
        OS_StartTmr(s_scantmr,  PERIOD_LOW);
    } else {
        OS_StartTmr(s_scantmr,  PERIOD_HIGH);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CTL_UART_POWER
** 函数描述:   控制扩展串口电源
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CTL_UART_POWER(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U port, ctl;
    STREAM_T rstrm;
    STREAM_T *wstrm;
    
    YX_InitStrm(&rstrm, data, datalen);
    port = YX_ReadBYTE_Strm(&rstrm);
    ctl  = YX_ReadBYTE_Strm(&rstrm);
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, port);
    YX_WriteBYTE_Strm(wstrm, ctl);
    YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
    
    YX_MMI_ListSend(UP_PE_ACK_CTL_UART_POWER, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_UART_DATA_SEND
** 函数描述:   UART数据上行透传请求应答
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_UART_DATA_SEND(INT16U cmd, INT8U *data, INT16U datalen)
{
    YX_MMI_ListAck(UP_PE_CMD_UART_DATA_SEND, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_UART_DATA_SEND
** 函数描述:   UART数据下行透传请求
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_UART_DATA_SEND(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U port;
    INT16U packetlen;
    STREAM_T rstrm;
    STREAM_T *wstrm;
    
    YX_InitStrm(&rstrm, data, datalen);
    port      = YX_ReadBYTE_Strm(&rstrm);
    packetlen = YX_ReadHWORD_Strm(&rstrm);
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, port);
    if (port - 1 >= UART_EXT_MAX) {
        YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
    } else {
        if ((port - 1) == UART_EXT_CAN) {    // can虚拟串口
            if (IsFactoryMode()) {           // 工厂模式才能透传can报文
                if (YX_WriteBlockLoopBuffer_INT(&s_ext_can.send_loop, YX_GetStrmPtr(&rstrm), packetlen)) {
                    YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
                } else {
                    YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
                }
            } else {
                YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
            }
        } else {
            if (BE_UART_WriteBlock(UARTEXT_START + port - 1, YX_GetStrmPtr(&rstrm), packetlen)) {
                YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
            } else {
                YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
            }
        }
    }
    YX_MMI_DirSend(UP_PE_ACK_UART_DATA_SEND, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

static FUNCENTRY_MMI_T s_functionentry[] = {
                       DN_PE_CMD_SET_UART_PARA,              HdlMsg_DN_PE_CMD_SET_UART_PARA      /* 设置扩展串口参数 */
                      ,DN_PE_CMD_CTL_UART_POWER,             HdlMsg_DN_PE_CMD_CTL_UART_POWER     /* 控制扩展串口电源 */
                      ,DN_PE_ACK_UART_DATA_SEND,             HdlMsg_DN_PE_ACK_UART_DATA_SEND     /* UART数据上行透传请求应答 */
                      ,DN_PE_CMD_UART_DATA_SEND,             HdlMsg_DN_PE_CMD_UART_DATA_SEND     /* UART数据下行透传请求 */
};


/*******************************************************************
** 函数名:     ScanTmrProc
** 函数描述:   定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void ScanTmrProc(void *pdata)
{
    INT32U i, readlen;
    STREAM_T *wstrm;
    
    if (g_gz_reced) {
        g_gz_reced--;
    }
    
    if (!YX_MMI_IsON()) {
        return;
    }

    for (i = 0; i < UART_EXT_MAX; i++) {
        if (i == UART_EXT_CAN) {
            if (IsFactoryMode()) {
                ExtCanHdl();
            }
        } else {
            readlen = BE_UART_GetRecvBytes(UARTEXT_START + i);
            if (readlen > 80) {
                readlen = 80;
            }

            if (readlen > 0) {
                wstrm = YX_STREAM_GetBufferStream();
                YX_WriteBYTE_Strm(wstrm, i + 1);
                YX_WriteHWORD_Strm(wstrm, readlen);
                for (; readlen > 0; readlen--) {
                    YX_WriteBYTE_Strm(wstrm, BE_UART_ReadChar(UARTEXT_START + i));
                }
                YX_MMI_DirSend(UP_PE_CMD_UART_DATA_SEND, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            
                #if EN_DEBUG > 1
                printf_com("调试串口接收到数据(%d):",YX_GetStrmLen(wstrm)-3);
                printf_hex(YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
                #endif
            }
        }
    }
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtCanRecv
**  函数描述: 扩展串口can虚拟通道数据接收
**  参数:    [in] com     : can通道
**           [in] canData : 接收id
**  返回:    无
*****************************************************************************/
void YX_MMI_ExtCanRecv(INT8U com, INT32U id, INT8U* data, INT8U dlc)
{
    if (com != UARTEXT_CAN) return;
    if (id == GZ_RECV_ID) { 
        g_gz_reced = 500;
    }
    if (IsFactoryMode()) {
        if (id == GZ_RECV_ID) {
            if (dlc <= 8) {
                g_gz_reced = 500;
                YX_WriteBlockLoopBuffer_INT(&s_ext_can.recv_loop, data, dlc);
            }
        }
    }
}

/*******************************************************************
** 函数名:     YX_MMI_InitUartext
** 函数描述:   功能初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitUartext(void)
{
    INT8U i;

    YX_MEMSET(&s_ext_can, 0, sizeof(EXT_CAN_T));
    YX_InitLoopBuffer(&s_ext_can.send_loop, s_ext_can.sendBuf, sizeof(s_ext_can.sendBuf));
    YX_InitLoopBuffer(&s_ext_can.recv_loop, s_ext_can.recvBuf, sizeof(s_ext_can.recvBuf));
    
    for (i = 0; i < sizeof(s_functionentry) / sizeof(s_functionentry[0]); i++) {
        YX_MMI_Register(s_functionentry[i].cmd, s_functionentry[i].entryproc);
    }
    
    s_scantmr  = OS_CreateTmr(TSK_ID_APP, (void *)0, ScanTmrProc);
    OS_StartTmr(s_scantmr,  PERIOD_LOW);
}
#endif

