/********************************************************************************
**
** 文件名:     yx_mmi_can.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现CAN通信管理功能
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
#include "hal_rtc_drv.h"
#include "hal_can_drv.h"
#include "dal_gpio_cfg.h"
#include "dal_pulse_drv.h"
#include "dal_pp_drv.h"
#include "yx_debug.h"
#include "yx_can_drv.h"
#include "yx_can_j1939.h"
#include "yx_can_uds.h"
#include "yx_can_period.h"

#include "yx_uds_drv.h"
#include "yx_uds_did.h"
#include "yx_dtc_drv.h"

#if EN_MMI > 0
#include "yx_mmi_drv.h"
#include "hal_can_reg.h"
/*
********************************************************************************
*宏定义
********************************************************************************
*/
#define PERIOD_SCAN          _TICK, 1

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/


/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_scantmr;
#if EN_CAN > 0
static INT8U s_count;
static CAN_STATUS_T s_canstatus[CAN_COM_MAX];  
/*******************************************************************
** 函数名:     SendAck
** 函数描述:   发送应答
** 参数:       [in]cmd:    命令编码
**             [in]type:   应答类型
** 返回:       无
********************************************************************/
static void SendAck(INT16U cmd, INT8U com, INT16U flownum, INT8U type)
{
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteHWORD_Strm(wstrm, flownum);
    YX_WriteBYTE_Strm(wstrm, com);
    YX_WriteBYTE_Strm(wstrm, type);
    YX_MMI_ListSend(cmd, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}
#endif

#if EN_CAN > 0
/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_SET_PARA
** 函数描述:   CAN通信参数设置请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_SET_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U result, com, idtype;
    CAN_CFG_T cfg;
    STREAM_T rstrm; 
    INT16U flownum;

    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道号 */
    
    #if EN_DEBUG > 0
    printf_com("***can configure test 1 : CAN%d\r\n", com);
    #endif
    
    if ((com > CAN_COM_MAX)) {
        #if EN_DEBUG > 0
        printf_com("can fail return test 1\r\n");
        #endif
        return;
    }

    cfg.com    = com - 1;                                                      /* 通道编号 */
    cfg.baud   = YX_ReadLONG_Strm(&rstrm);                                     /* 总线波特率 */ 

    idtype     = YX_ReadBYTE_Strm(&rstrm);                                     /* 帧ID类型 */
    if (idtype == 0x01) {
        cfg.idtype = CAN_ID_TYPE_STD;
    } else {
        cfg.idtype = CAN_ID_TYPE_EXT;
    }
    cfg.mode   = YX_ReadBYTE_Strm(&rstrm);                                     /* 工作模式 */
    
    #if EN_DEBUG > 0
    printf_com("<CAN通信参数设置(%d)(%d)(%d)(%d)>\r\n", cfg.com, cfg.baud, cfg.idtype, cfg.mode);
    #endif
    #if 0
    if (HAL_CAN_OpenCan(&cfg)) {
        result = PE_ACK_MMI;
    } else {
        result = PE_NAK_MMI;
    }
    #else 
    result = PE_ACK_MMI;
    #endif
    SendAck(UP_PE_ACK_CAN_SET_PARA, com, flownum, result);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_CLOSE
** 函数描述:   CAN通信关闭请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_CLOSE(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U com;
    STREAM_T rstrm;
    INT16U flownum;
    #if EN_DEBUG > 0
    printf_com("<CAN总线关闭请求>\r\n");
    #endif
    
    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道号 */

    #if EN_DEBUG > 0
    printf_com("***can configure test 2 : CAN%d\r\n", com);
    #endif
    if ((com > CAN_COM_MAX)) {
        #if EN_DEBUG > 0
        printf_com("can fail return test 2\r\n");
        #endif
        return;
    }
    #if 0
    HAL_CAN_CloseCan(com - 1);
    #endif
    SendAck(UP_PE_ACK_CAN_CLOSE, com, flownum, PE_ACK_MMI);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_RESET
** 函数描述:   CAN总线复位请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_RESET(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U com, type;
    STREAM_T rstrm;
    INT16U flownum;
    STREAM_T *wstrm;
    
    #if EN_DEBUG > 0
    printf_com("<CAN总线复位请求>\r\n");
    #endif
    
    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道号 */
    type    = YX_ReadBYTE_Strm(&rstrm);                                        /* 复位类型 */
    #if EN_DEBUG > 0
    printf_com("***can configure test 3 : CAN%d\r\n", com);
    #endif
    if ((com > CAN_COM_MAX)) {
        #if EN_DEBUG > 0
        printf_com("can fail return test 3\r\n");
        #endif
        return;
    }
    YX_CAN_Close(com - 1);
    YX_CAN_ReBaud_Set(com - 1);
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteHWORD_Strm(wstrm, flownum);
    YX_WriteBYTE_Strm(wstrm, com);
    YX_WriteBYTE_Strm(wstrm, type);
    YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
    YX_MMI_ListSend(cmd, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);    
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_LIST
** 函数描述:   CAN滤波ID参数设置,列表式
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_LIST(INT16U cmd, INT8U *data, INT16U datalen)
{
    #if 0
    INT8U i, result, com, attr, idnum, idtype;
    INT32U *memptr;
    STREAM_T rstrm;
    INT16U flownum;
    idtype = 1;
    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                        /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                         /* 通道 */
    attr    = YX_ReadBYTE_Strm(&rstrm);                                         /* 设置属性 */
    idnum   = YX_ReadBYTE_Strm(&rstrm);                                         /* ID个数 */

    #if EN_DEBUG > 0
    printf_com("***can configure test 4 : CAN%d\r\n", com);
    #endif
    
    if ((com > CAN_COM_MAX)) {
        #if EN_DEBUG > 0
        printf_com("can fail return test 4\r\n");
        #endif
        return;
    }
    
    #if EN_DEBUG > 0
    printf_com("<(seq:%d)CAN滤波ID参数设置,列表式(%d)(%d)(%d)>\r\n", flownum, com, idtype, idnum);
    #endif
    
    
    memptr = (INT32U *)YX_DYM_Alloc(idnum * 4 + 1);
    if (memptr == 0) {
        #if EN_DEBUG > 0
        printf_com("<HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_LIST malloc memory fail>\r\n");
        #endif
        SendAck(UP_PE_ACK_CAN_SET_FILTER_ID_LIST, com, flownum, PE_NAK_MMI);
        return;
    }
    
    for (i = 0; i < idnum; i++) {
        memptr[i] = YX_ReadLONG_Strm(&rstrm);                                  /* 滤波ID */
    }
    
    if (HAL_CAN_SetFilterParaByList(com - 1, idtype - 1, idnum, memptr)) {
        result = PE_ACK_MMI;
    } else {
        result = PE_NAK_MMI;
    }
    
    YX_DYM_Free(memptr,45);
    SendAck(UP_PE_ACK_CAN_SET_FILTER_ID_LIST, com, flownum, result);
    #endif
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_MASK
** 函数描述:   CAN滤波ID参数设置,掩码式
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_MASK(INT16U cmd, INT8U *data, INT16U datalen)
{
    STREAM_T rstrm;
    STREAM_T *wstrm;
    INT16U flownum;
    const CAN_REG_T * caninfo;
    INT32U filterid, filteridmask;
    INT8U i, result, com, attr, idnum, idtype, mb_idx;
    
    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道 */
    attr    = YX_ReadBYTE_Strm(&rstrm);                                        /* 属性 */
    idnum   = YX_ReadBYTE_Strm(&rstrm);                                        /* ID个数 */

    result = 0x01;
    
    if (com > CAN_COM_MAX) {
        #if EN_DEBUG > 0
        printf_com("can(%d)滤波设置通道错误\r\n", com - 1);
        #endif
        result = 0x05;
        goto RESULT;
    }

    if (!HAL_CAN_IsOpened(com - 1)) {
        #if EN_DEBUG > 0
        printf_com("can(%d)滤波设置通道未打开\r\n", com - 1);
        #endif
        result = 0x02;
        goto RESULT;        
    }
    
    #if EN_DEBUG > 0
    printf_com("<CAN滤波ID参数设置,掩码式(flow:%d)(can:%d)(attr:%d)(num:%d)>\r\n", flownum, com - 1, attr, idnum);
    #endif

    //暂时只支持清空重填类型
    if (attr == 0x01) {
        caninfo = HAL_CAN_GetRegTblInfo(com - 1);
        /* 判断接收滤波邮箱数量述符超过总数 */
        if (idnum > caninfo->mb_rx_count) {
            result = 0x05;
            goto RESULT;
        }
        
        for (i = 0; i < idnum; i++) {
            filterid     = YX_ReadLONG_Strm(&rstrm);       /* 滤波ID */
            filteridmask = YX_ReadLONG_Strm(&rstrm);       /* 掩码ID */
            if (filterid <= 0x7FF) {
                idtype = CAN_ID_TYPE_STD;
            } else {
                idtype = CAN_ID_TYPE_EXT;
            }
            //设置接收邮箱
            mb_idx = caninfo->mb_rx_start + i;
            if (!HAL_CAN_SetFilterParaByMask2(com - 1, mb_idx, idtype, filterid, filteridmask, TRUE)) {
                #if EN_DEBUG > 0
                printf_com("can(%d)使能滤波设置出错, mb(%d), id(0x%x), mask(0x%x)\r\n", com - 1, mb_idx, filterid, filteridmask);
                #endif
                result = 0x07;                
                break;
            }
        }

        /* 将剩余的邮箱通道关闭 */
        for (; i < caninfo->mb_rx_count; i++) {
             filterid     = 0x0;                          /* 滤波ID */
             filteridmask = 0xFFFFFFFF;                  /* 掩码ID */
             if (filterid <= 0x7FF) {
                 idtype = CAN_ID_TYPE_STD;
             } else {
                 idtype = CAN_ID_TYPE_EXT;
             }
             mb_idx = caninfo->mb_rx_start + i;
             if (!HAL_CAN_SetFilterParaByMask2(com - 1, mb_idx, idtype, filterid, filteridmask, FALSE)) {
                #if EN_DEBUG > 0
                printf_com("can(%d)关闭滤波设置出错, mb(%d), id(0x%x), mask(0x%x)\r\n", com - 1, mb_idx, filterid, filteridmask);
                #endif                
             }
         }        
        
    } else {
        result = 0x05;
    }

RESULT:   

    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteHWORD_Strm(wstrm, flownum);
    YX_WriteBYTE_Strm(wstrm, com);
    YX_WriteBYTE_Strm(wstrm, attr);
    YX_WriteBYTE_Strm(wstrm, result);
    YX_MMI_DirSend(UP_PE_ACK_CAN_SET_FILTER_ID_MASK, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_CAN_DATA_REPORT
** 函数描述:   主动上报CAN数据请求的应答
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_CAN_DATA_REPORT(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT16U flownum;
    STREAM_T rstrm;
    
    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                             /* 流水号 */
    YX_ReadBYTE_Strm(&rstrm);                                        /* 通道 */
    
    #if DEBUG_MMI > 0
    printf_com("<主动上报CAN数据请求的应答(%d)>\r\n", flownum);
    #endif
    
    YX_MMI_ListSeqAck(UP_PE_CMD_CAN_DATA_REPORT, flownum, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_SEND_DATA
** 函数描述:   发送CAN数据请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_SEND_DATA(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U com, result, packnum, pack_idx;
    CAN_DATA_T candata;
    STREAM_T rstrm;
    INT16U flownum;

    INT32U id, ackid; 
    INT16U packlen;
    INT8U idtype, framtype, protoltype;
    CAN_DATA_PACKET_T packet;
    
    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com = YX_ReadBYTE_Strm(&rstrm);                                            /* 通道 */
    packnum = YX_ReadBYTE_Strm(&rstrm);                                        /* 包数 */

    #if EN_DEBUG > 1
    printf_com("<**** [0x0909]主机下发can数据 ****>\r\n");
    printf_hex(data , datalen);    
    #endif
    
    if ((com > CAN_COM_MAX)) {
        return;
    }
    result = PE_NAK_MMI;
    for (pack_idx = 0; pack_idx < packnum; pack_idx++) {
        id       = YX_ReadLONG_Strm(&rstrm);
        ackid    = YX_ReadLONG_Strm(&rstrm);
        idtype   = YX_ReadBYTE_Strm(&rstrm) - 1;
        framtype = YX_ReadBYTE_Strm(&rstrm) - 1;
        protoltype = YX_ReadBYTE_Strm(&rstrm);
        packlen  = YX_ReadHWORD_Strm(&rstrm);

        if (protoltype == 0x00) {//普通报文
            candata.id       = id;                               /* 帧ID,标准帧则取值0~0x7FF,扩展帧则取值0~0x1FFFFFFF. */
            candata.idtype   = idtype;                           /* 帧ID类型,见 CAN_ID_TYPE_E */
            candata.datatype = framtype;                         /* 帧数据类型,见 CAN_RTR_TYPE_E */
            candata.dlc      = packlen;                          /* 数据长度,取值0~8 */
            candata.encanfd  = 1;
            YX_ReadDATA_Strm(&rstrm, candata.data, candata.dlc > 8 ? 8 : candata.dlc);
            
            if (HAL_CAN_SendData(com - 1, &candata)) {
                result = PE_ACK_MMI;
            } else {
                result = PE_NAK_MMI;
            }

        } else if (protoltype == 0x01) {//J1939
            YX_MEMSET(&packet, 0, sizeof(CAN_DATA_PACKET_T));
            
            packet.type     = CAN_PROTOCOL_TYPE_J1939;
            packet.id       = id;
            packet.rid      = ackid;
            packet.idtype   = idtype;
            packet.datatype = framtype;
            packet.dlc      = packlen;
            packet.data     = YX_GetStrmPtr(&rstrm);
            YX_MovStrmPtr(&rstrm, packlen);

            if (YX_CAN_SendPacket(com - 1, &packet)) {
                result = PE_ACK_MMI;
            } else {
                result = PE_NAK_MMI;
            }
        } else if (protoltype == 0x02) {//ISO15765(UDS)
            if (packlen < 8) {
                result = PE_NAK_MMI;
            } else if (packlen == 8) {
                candata.id       = id;                               /* 帧ID,标准帧则取值0~0x7FF,扩展帧则取值0~0x1FFFFFFF. */
                candata.idtype   = idtype;                           /* 帧ID类型,见 CAN_ID_TYPE_E */
                candata.datatype = framtype;                         /* 帧数据类型,见 CAN_RTR_TYPE_E */
                candata.dlc      = packlen;                          /* 数据长度,取值0~8 */
                candata.encanfd  = 1;
                YX_ReadDATA_Strm(&rstrm, candata.data, candata.dlc);
                YX_CAN_UDS_SetFlowidRespon();                        /* 启动流控超时计数 */
                if (HAL_CAN_SendData(com - 1, &candata)) {
                    result = PE_ACK_MMI;
                } else {
                    result = PE_NAK_MMI;
                }
            }
            #if 0 
            else if (packlen <= 64) {
                candata.id       = id;                               /* 帧ID,标准帧则取值0~0x7FF,扩展帧则取值0~0x1FFFFFFF. */
                candata.idtype   = idtype;                           /* 帧ID类型,见 CAN_ID_TYPE_E */
                candata.datatype = framtype;                         /* 帧数据类型,见 CAN_RTR_TYPE_E */
                candata.dlc      = packlen;                          /* 数据长度,取值0~8 */
                candata.encanfd  = 1;
                
                YX_MovStrmPtr(&rstrm, 2);
                candata.data[0] = 0;
                candata.data[1] = candata.dlc - 2;
                YX_ReadDATA_Strm(&rstrm, &candata.data[2], candata.dlc - 2);
                YX_CAN_UDS_SetFlowidRespon();                        /* 启动流控超时计数 */
                if (HAL_CAN_SendData(com - 1, &candata)) {
                    result = PE_ACK_MMI;
                } else {
                    result = PE_NAK_MMI;
                }
            }
            #endif
             else {
                YX_MEMSET(&packet, 0, sizeof(CAN_DATA_PACKET_T));
                
                packet.type     = CAN_PROTOCOL_TYPE_ISO15765;
                packet.id       = id;
                packet.rid      = ackid;
                packet.idtype   = idtype;
                packet.datatype = framtype;
                #if 1//数据内容包含偏移2字节UDS长度数据
                packet.dlc      = packlen - 2;
                YX_MovStrmPtr(&rstrm, 2);
                #else
                packet.dlc      = packlen;
                #endif
                //从UDS的 SID服务号开始的内容
                packet.data     = YX_GetStrmPtr(&rstrm);
                YX_MovStrmPtr(&rstrm, packlen);

                if (YX_CAN_SendPacket(com - 1, &packet)) {
                    result = PE_ACK_MMI;
                } else {
                    result = PE_NAK_MMI;
                }
            }
        } else {
            result = PE_NAK_MMI;
        }
        
        if (result == PE_NAK_MMI) {
            break;
        }
        if (YX_GetStrmLeftLen(&rstrm) <= 13) {
            break;
        }
    }
    SendAck(UP_PE_ACK_CAN_SEND_DATA, com, flownum, result);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_CAN_BUS_STATUS_REPORT
** 函数描述:   主动上报CAN总线状态的应答
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_CAN_BUS_STATUS_REPORT(INT16U cmd, INT8U *data, INT16U datalen)
{
    YX_MMI_ListAck(UP_PE_CMD_CAN_BUS_STATUS_REPORT, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_PERIOD_DATA
** 函数描述:   主机数据通过CAN周期发送请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_PERIOD_DATA(INT16U cmd, INT8U *data, INT16U datalen)
{
    CAN_DATA_T candata;
    STREAM_T rstrm,*wstrm;
    INT16U seq, num, i, send_times, len;
    INT32U can_id, period;
    INT8U com, result, id_type, data_type, ctr_attr, index;

    wstrm = YX_STREAM_GetBufferStream();
    YX_InitStrm(&rstrm, data, datalen); 

    seq       = YX_ReadHWORD_Strm(&rstrm);   /* 流水号 */
    com       = YX_ReadBYTE_Strm(&rstrm);    /* 通道 */
    ctr_attr  = YX_ReadBYTE_Strm(&rstrm);    /* 操作属性 */

    if (com > CAN_COM_MAX) {
        return;
    }

    result = 0x01;
    if (ctr_attr == 0x01) {    /* 修改 */
        num = YX_ReadBYTE_Strm(&rstrm);               /* 个数 */
        for(i = 0; i < num; i++) {
            index      = YX_ReadBYTE_Strm(&rstrm);    /* 索引号 */
            period     = YX_ReadLONG_Strm(&rstrm);    /* 发送周期(单位ms) */
            send_times = YX_ReadHWORD_Strm(&rstrm);   /* 发送次数 */            
            can_id     = YX_ReadLONG_Strm(&rstrm);    /* can id */
            id_type    = YX_ReadBYTE_Strm(&rstrm) - 1;    /* id类型 */
            data_type  = YX_ReadBYTE_Strm(&rstrm) - 1;    /* 数据类型类型 */
            len        = YX_ReadHWORD_Strm(&rstrm);    /* 数据长度 */

            if (len > 64) {
                result = 0x03;
                break;
            }

            candata.id  = can_id;                    /* 帧ID,标准帧则取值0~0x7FF,扩展帧则取值0~0x1FFFFFFF. */
            candata.dlc = len; 
            candata.encanfd  = 1;
            //if (len > 8) {
                //candata.dlc = 8;  
            //}
            #if 1
            if (id_type == CAN_ID_TYPE_STD) {
                candata.idtype = CAN_ID_TYPE_STD;      /* 帧ID类型,见 CAN_ID_TYPE_E */
            } else {
                candata.idtype   = CAN_ID_TYPE_EXT;    /* 帧ID类型,见 CAN_ID_TYPE_E */   
            }
            #else
            if (can_id <= 0x7ff) {
                candata.idtype   = CAN_ID_TYPE_STD;                                         /* 帧ID类型,见 CAN_ID_TYPE_E */
            } else {
                candata.idtype   = CAN_ID_TYPE_EXT;                                         /* 帧ID类型,见 CAN_ID_TYPE_E */
            }
            #endif
            
            if (data_type == 0x00) {
                candata.datatype = CAN_RTR_TYPE_DATA;                                       /* 帧数据类型,见 CAN_RTR_TYPE_E */
            } else {
                candata.datatype = CAN_RTR_TYPE_DATA;                                       /* 帧数据类型,见 CAN_RTR_TYPE_E */
            }

            YX_ReadDATA_Strm(&rstrm, candata.data, candata.dlc);                            /* 数据内容 */
            if (send_times == 0) {
                send_times = 0xFFFF;    // 表示一直发送
            }
            if (YX_CAN_ConfigPeriodSend(com-1, index, period, send_times, &candata) == 0x02) {
                result = 0x02;
                break;
            }
        }        
    } else if (ctr_attr == 0x02) {
        /* 停止 */
        num = YX_ReadBYTE_Strm(&rstrm);               /* 个数 */
        for(i = 0; i < num; i++) {
            index = YX_ReadBYTE_Strm(&rstrm);         /* 索引号 */
            if (YX_CAN_DelPeriodSend(index) == 0x02) {
                result = 0x02;
                break;
            }     
        }
    } else if (ctr_attr == 0xFF) {
        /* 清空所有 */
        YX_CAN_DelAllPeriodSend();
        result = 0x01;
    } else {
        result = 0x03;
    }    

    YX_WriteHWORD_Strm(wstrm, seq);
    YX_WriteBYTE_Strm(wstrm, com);
    YX_WriteBYTE_Strm(wstrm, result);
    YX_MMI_ListSend(UP_PE_CAN_CAN_PERIOD_SEND_DATA, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_UDS_ID_CONFIG
** 函数描述:  ISO15765(UDS)规则配置
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_UDS_ID_CONFIG(INT16U cmd, INT8U *data, INT16U datalen)
{
    STREAM_T rstrm;
    INT16U flownum;
    INT32U funid, phyid, responid;
    INT8U  com, type, num, i, start_idx, result;    
    
    #if EN_DEBUG > 0
    printf_com("<**** [0x0910]主机下发uds配置****>\r\n");
    printf_hex(data , datalen);    
    #endif
        
    YX_InitStrm(&rstrm, data, datalen);
    flownum  = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com      = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道 */
    num      = YX_ReadBYTE_Strm(&rstrm);

    if (com > CAN_COM_MAX) return;

    result = 0x01;
    
    start_idx = 0;
    if (YX_CAN_UDS_IsSetUdsId(com - 1, 0)) {
        start_idx++;
        if (YX_CAN_UDS_IsSetUdsId(com - 1, 1)) {
            start_idx++;
        }           
    }
#if 1
    // 清除uds id
    YX_CAN_UDS_ClearId(com - 1, start_idx);
    for (i = 0; i < num; i++) {
        type     = YX_ReadBYTE_Strm(&rstrm);
        funid    = YX_ReadLONG_Strm(&rstrm);
        phyid    = YX_ReadLONG_Strm(&rstrm);
        responid = YX_ReadLONG_Strm(&rstrm);

        type  = type;
        funid = funid;

        if (!YX_CAN_SetUDS_List(com - 1, i + start_idx, /*phyid, responid*/ responid, phyid)) {
            result = 0x02;
            break;
        }
    }
#endif
    SendAck(UP_PE_ACK_CAN_UDS_ID_CONFIG, com, flownum, result);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_UDS_DATA_QUERY_MPU
** 函数描述:   主机查询MCU的UDS相关数据
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_UDS_DATA_QUERY_MPU(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT16U flownum;
    INT8U  com, type, qrerynum, i;
    STREAM_T rstrm;
    INT16U list[50];
    INT32U dtc_list[50];

    YX_InitStrm(&rstrm, data, datalen);
    flownum  = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com      = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道 */
    type     = YX_ReadBYTE_Strm(&rstrm);
    qrerynum = YX_ReadBYTE_Strm(&rstrm);
    
    #if EN_DEBUG > 1
    printf_com("<**** [0x0912]主机UDS数据查询 ****>\r\n");
    printf_hex(data , datalen);    
    #endif

    if ((com > CAN_COM_MAX) || (type == 0x00) || (type > 0x03) || (qrerynum > 50)) {
        return;
    }

    if (type == 0x01) {// DID数据
        for (i = 0; i < qrerynum; i++) {
            list[i] = YX_ReadHWORD_Strm(&rstrm);
        }
        YX_UDS_DID_Report(UP_PE_ACK_CAN_UDS_DATA_QUERY_MPU, com - 1, flownum, list, qrerynum);
    } else if (type == 0x02) {//DTC数据
        for (i = 0; i < qrerynum; i++) {
            dtc_list[i]  = YX_ReadBYTE_Strm(&rstrm) << 16;
            dtc_list[i] |= YX_ReadBYTE_Strm(&rstrm) << 8;
            dtc_list[i] |= YX_ReadBYTE_Strm(&rstrm);
        }    
        YX_UDS_DTC_Report(UP_PE_ACK_CAN_UDS_DATA_QUERY_MPU, com - 1, flownum, dtc_list, qrerynum);
    } else if (type == 0x03) {//其他数据
        for (i = 0; i < qrerynum; i++) {
            list[i] = YX_ReadHWORD_Strm(&rstrm);
        }
        YX_UDS_ReportStatus(UP_PE_ACK_CAN_UDS_DATA_QUERY_MPU, com - 1, flownum, list, qrerynum);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_CAN_UDS_DATA_QUERY_MCU
** 函数描述:   MCU查询主机的UDS相关数据
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_CAN_UDS_DATA_QUERY_MCU(INT16U cmd, INT8U *data, INT16U datalen)
{
    
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAN_UDS_DATA_SYNC_MPU
** 函数描述:   主机UDS相关数据同步
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAN_UDS_DATA_SYNC_MPU(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT16U flownum, did;
    INT8U  com, type, num, i, attr, len, result, status;
    STREAM_T rstrm;
    STREAM_T* wstrm;
    INT32U dtc;
    INT8U dtc_tmp[3];
    
    YX_InitStrm(&rstrm, data, datalen);
    flownum  = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com      = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道 */
    type     = YX_ReadBYTE_Strm(&rstrm);
    num      = YX_ReadBYTE_Strm(&rstrm);


    #if EN_DEBUG > 1
    printf_com("<**** [0x0914]主机UDS数据同步 ****>\r\n");
    printf_hex(data , datalen);    
    #endif

    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteHWORD_Strm(wstrm, flownum);
    YX_WriteBYTE_Strm(wstrm, com);
    YX_WriteBYTE_Strm(wstrm, type);
    
    if ((com > CAN_COM_MAX) || (type == 0x00) || (type > 0x03) || (num > 50)) {
        YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
        YX_MMI_DirSend(UP_PE_ACK_CAN_UDS_DATA_SYNC_MPU, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));  
        return;
    }

    result = PE_ACK_MMI;
    if (type == 0x01) {
        for (i = 0; i < num; i++) {
            did  = YX_ReadHWORD_Strm(&rstrm);
            attr = YX_ReadBYTE_Strm(&rstrm);
            len  = YX_ReadBYTE_Strm(&rstrm);
            if (!YX_UDS_MpuUpdateDid(did, attr, YX_GetStrmPtr(&rstrm), len)) {
                result = PE_NAK_MMI;
                break;
            } else {
                YX_MovStrmPtr(&rstrm, len);
            }
        }
    } else if (type == 0x02) {
        for (i = 0; i < num; i++) {
            dtc_tmp[0] = YX_ReadBYTE_Strm(&rstrm);
            dtc_tmp[1] = YX_ReadBYTE_Strm(&rstrm);
            dtc_tmp[2] = YX_ReadBYTE_Strm(&rstrm);

            dtc  = (INT32U)dtc_tmp[0] << 16;
            dtc |= (INT32U)dtc_tmp[1] << 8;
            dtc |= (INT32U)dtc_tmp[2];

            status = YX_ReadBYTE_Strm(&rstrm);
            if (!YX_UDS_MpuUpdateDtc(dtc, status)) {
                result = PE_NAK_MMI;
                break;
            } 
        }
    } 
    else if (type == 0x03) {
        for (i = 0; i < num; i++) {
            did = YX_ReadHWORD_Strm(&rstrm);
            len = YX_ReadBYTE_Strm(&rstrm);
            status = YX_ReadBYTE_Strm(&rstrm);
            if (!YX_UDS_Config(did, status)) {
                result = PE_NAK_MMI;
                break;
            } 
        }        
    }
     
    YX_WriteBYTE_Strm(wstrm, result);
    YX_MMI_DirSend(UP_PE_ACK_CAN_UDS_DATA_SYNC_MPU, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));  
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_CAN_UDS_DATA_SYNC_MCU
** 函数描述:   MCU UDS相关数据同步
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_CAN_UDS_DATA_SYNC_MCU(INT16U cmd, INT8U *data, INT16U datalen)
{
    YX_MMI_ListAck(DN_PE_ACK_CAN_UDS_DATA_SYNC_MCU, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CAN_SET_SOFT_FILTERID_MODE
** 函数描述:   配置软件滤波模式
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CAN_SET_SOFT_FILTERID_MODE(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U result, com, attr;
    STREAM_T rstrm; 
    INT16U flownum;

    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道号 */
    attr     = YX_ReadBYTE_Strm(&rstrm);                                       /* 通道号 */
    
    if ((com > CAN_COM_MAX) || (attr >= CAN_SOFT_FILTER_MODE_MAX)) {
        return;
    }

    result = PE_NAK_MMI;
    /* 该接口close模式同时会把软件滤波参数清空，需要重新配置软件列表 */
    if (YX_CAN_SetSoftFilterMode(com - 1, attr)) {
        result = PE_ACK_MMI;
    }

    SendAck(UP_PE_ACK_CAN_SET_SOFT_FILTERID_MODE, com, flownum, result);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CAN_SET_SOFT_FILTERID
** 函数描述:   配置软件滤波参数
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CAN_SET_SOFT_FILTERID(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U result, com, attr;
    STREAM_T rstrm; 
    INT16U flownum, num, i;
    CAN_SOFT_FILTER_T sf_para;
    INT8U covery_mode, start_idx, left;

    YX_InitStrm(&rstrm, data, datalen);
    flownum = YX_ReadHWORD_Strm(&rstrm);                                       /* 流水号 */
    com     = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道号 */
    attr    = YX_ReadBYTE_Strm(&rstrm);                                        /* 通道号 */

    if (com > CAN_COM_MAX) {
        return;
    }

    // 暂时只支持清空重填\追加模式
    if (attr == 0x01) {
        result = PE_ACK_MMI;
        num = YX_ReadHWORD_Strm(&rstrm);

        /* 清空软件滤波表 */
        YX_CAN_ClearSoftFilter(com - 1);
        
        for (i = 0; i < num; i++) {
            sf_para.id    = YX_ReadLONG_Strm(&rstrm);
            sf_para.mask  = YX_ReadLONG_Strm(&rstrm);
            sf_para.cache = YX_ReadBYTE_Strm(&rstrm);

            //覆盖模式，暂时不支持
            covery_mode   = YX_ReadBYTE_Strm(&rstrm);
            covery_mode   = covery_mode;
            
            sf_para.index = i; 
            
            if (!YX_CAN_SetSoftFilter(com - 1, &sf_para)) {
                result = PE_NAK_MMI;
                break;
            }
        }
    }    else if (attr == 0x02) {  
        result = PE_ACK_MMI;
        num = YX_ReadHWORD_Strm(&rstrm);
        start_idx = 0;
        left = 0;
        if (YX_CAN_GetSofterFilterLeft(com - 1, &start_idx, &left)) {
            if (left < num) {
                result = PE_NAK_MMI;
            } else {
                for (i = 0; i < num; i++) {
                    sf_para.id    = YX_ReadLONG_Strm(&rstrm);
                    sf_para.mask  = YX_ReadLONG_Strm(&rstrm);
                    sf_para.cache = YX_ReadBYTE_Strm(&rstrm);
                
                    //覆盖模式，暂时不支持
                    covery_mode   = YX_ReadBYTE_Strm(&rstrm);
                    covery_mode   = covery_mode;
                    
                    sf_para.index = i + start_idx; 
                    
                    if (!YX_CAN_SetSoftFilter(com - 1, &sf_para)) {
                        result = PE_NAK_MMI;
                        break;
                    }
                }       
            }
        } else {
            result = PE_NAK_MMI;
        }
    } else {
        result = PE_NAK_MMI;
    }

    SendAck(UP_PE_ACK_CAN_SET_SOFT_FILTERID, com, flownum, result);
}

#endif

static FUNCENTRY_MMI_T s_functionentry[] = {
#if EN_CAN > 0
     {DN_PE_CMD_CAN_SET_PARA,                HdlMsg_DN_PE_CMD_CAN_SET_PARA}             // CAN通信参数设置请求
    ,{DN_PE_CMD_CAN_CLOSE,                   HdlMsg_DN_PE_CMD_CAN_CLOSE}                // CAN通信关闭请求
    ,{DN_PE_CMD_CAN_RESET,                   HdlMsg_DN_PE_CMD_CAN_RESET}                // CAN通信总线复位请求
       
    ,{DN_PE_CMD_CAN_SET_FILTER_ID_LIST,      HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_LIST}   // CAN滤波ID设置,列表式
    ,{DN_PE_CMD_CAN_SET_FILTER_ID_MASK,      HdlMsg_DN_PE_CMD_CAN_SET_FILTER_ID_MASK}   // CAN滤波ID设置,掩码式
       
    ,{DN_PE_ACK_CAN_DATA_REPORT,             HdlMsg_DN_PE_ACK_CAN_DATA_REPORT}          // 主动上报CAN数据请求的应答
    ,{DN_PE_CMD_CAN_SEND_DATA,               HdlMsg_DN_PE_CMD_CAN_SEND_DATA}            // 发送CAN数据请求
    ,{DN_PE_ACK_CAN_BUS_STATUS_REPORT,       HdlMsg_DN_PE_ACK_CAN_BUS_STATUS_REPORT}    // 主动上报CAN总线状态的应答


    ,{DN_PE_CAN_CAN_PERIOD_SEND_DATA,        HdlMsg_DN_PE_CMD_CAN_PERIOD_DATA}          // 主机数据通过CAN周期发送请求    

    // 软件滤波
    ,{DN_PE_CMD_CAN_SET_SOFT_FILTERID_MODE,  HdlMsg_DN_PE_CAN_SET_SOFT_FILTERID_MODE}
    ,{DN_PE_CMD_CAN_SET_SOFT_FILTERID,       HdlMsg_DN_PE_CAN_SET_SOFT_FILTERID}
    
    // UDS相关
    ,{DN_PE_CMD_CAN_UDS_ID_CONFIG,           HdlMsg_DN_PE_CMD_CAN_UDS_ID_CONFIG}
    ,{DN_PE_CMD_CAN_UDS_DATA_QUERY_MPU,      HdlMsg_DN_PE_CMD_CAN_UDS_DATA_QUERY_MPU}
    ,{DN_PE_ACK_CAN_UDS_DATA_QUERY_MCU,      HdlMsg_DN_PE_ACK_CAN_UDS_DATA_QUERY_MCU}
    ,{DN_PE_CMD_CAN_UDS_DATA_SYNC_MPU,       HdlMsg_DN_PE_CMD_CAN_UDS_DATA_SYNC_MPU}
    ,{DN_PE_ACK_CAN_UDS_DATA_SYNC_MCU,       HdlMsg_DN_PE_ACK_CAN_UDS_DATA_SYNC_MCU}    
    
#endif
};

static INT8U s_funnum = sizeof(s_functionentry)/sizeof(s_functionentry[0]);

/*******************************************************************
** 函数名:     ScanTmrProc
** 函数描述:   定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void ScanTmrProc(void *pdata)
{
#if EN_CAN > 0
    INT8U i, num, num_temp;
    CAN_DATA_T candata;
    CAN_STATUS_T canstatus;
    STREAM_T *wstrm; 
    
    OS_StartTmr(s_scantmr, PERIOD_SCAN);

    #if EN_DEBUG > 1
    static INT8U pcnt = 0;
    if (++pcnt >= 100) {
        pcnt = 0;
        printf_com("<**** recv buf:%d  ****>\r\n",YX_CAN_UsedOfRecvbuf(0));    
    }
    #endif
    // UDS流控响应超时计数
    YX_CAN_UDS_FlowidResponHdl();
    
     for (i = 0; i < CAN_COM_MAX; i++) {
        num = YX_CAN_UsedOfRecvbuf(i);
        
        if (num > 60) {
            num = 60;
        }
        if (num > 30) {
            num_temp = 30;
        } else {
            num_temp = num;
        }
        
        if (num_temp > 0) {
            wstrm = YX_STREAM_GetBufferStream();
            YX_WriteHWORD_Strm(wstrm, YX_MMI_GetSendSeq());                    /* 流水号 */
            YX_WriteBYTE_Strm(wstrm, i + 1);                                   /* 通道号 */
            YX_WriteBYTE_Strm(wstrm, num_temp);                                /* 数据个数 */

            for (; num_temp > 0; num_temp--) {
                if (YX_CAN_ReadData(i, &candata)) {
                    YX_WriteLONG_Strm(wstrm, candata.id);                      /* 帧ID */
                    if (candata.idtype == CAN_ID_TYPE_STD) {                   /* 帧ID类型 */
                        YX_WriteBYTE_Strm(wstrm, 0x01);
                    } else {
                        YX_WriteBYTE_Strm(wstrm, 0x02);
                    }
                    
                    if (candata.datatype == CAN_RTR_TYPE_DATA) {               /* 数据类型 */
                        YX_WriteBYTE_Strm(wstrm, 0x01);
                    } else {
                        YX_WriteBYTE_Strm(wstrm, 0x02);
                    }
                    
                    YX_WriteHWORD_Strm(wstrm, candata.dlc);                    /* 数据长度(串口协议定义为2字节) */
                    YX_WriteDATA_Strm(wstrm, candata.data, candata.dlc);       /* 数据 */
                }
            }
            YX_MMI_DirSend(UP_PE_CMD_CAN_DATA_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));

            #if EN_DEBUG > 1
            printf_com("<**** 上报can数据到mpu ****>\r\n");
            printf_hex(YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            #endif
        }
        if (num - num_temp > 0) {
            num_temp = num - num_temp;
            if (num_temp > 0) {
                wstrm = YX_STREAM_GetBufferStream();
                YX_WriteHWORD_Strm(wstrm, YX_MMI_GetSendSeq());                    /* 流水号 */
                YX_WriteBYTE_Strm(wstrm, i + 1);                                   /* 通道号 */
                YX_WriteBYTE_Strm(wstrm, num_temp);                                /* 数据个数 */

                for (; num_temp > 0; num_temp--) {
                    if (YX_CAN_ReadData(i, &candata)) {
                        YX_WriteLONG_Strm(wstrm, candata.id);                      /* 帧ID */
                        if (candata.idtype == CAN_ID_TYPE_STD) {                   /* 帧ID类型 */
                            YX_WriteBYTE_Strm(wstrm, 0x01);
                        } else {
                            YX_WriteBYTE_Strm(wstrm, 0x02);
                        }
                        
                        if (candata.datatype == CAN_RTR_TYPE_DATA) {               /* 数据类型 */
                            YX_WriteBYTE_Strm(wstrm, 0x01);
                        } else {
                            YX_WriteBYTE_Strm(wstrm, 0x02);
                        }
                        
                        YX_WriteHWORD_Strm(wstrm, candata.dlc);                    /* 数据长度(串口协议定义为2字节) */
                        YX_WriteDATA_Strm(wstrm, candata.data, candata.dlc);       /* 数据 */
                    }
                }
                YX_MMI_DirSend(UP_PE_CMD_CAN_DATA_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));

                #if EN_DEBUG > 1
                printf_com("<**** 上报can数据到mpu ****>\r\n");
                printf_hex(YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
                #endif
            }
        }
    }
    
    /* 查询CAN总线状态,并上报 */
    if (++s_count >= 50) {
        s_count = 0;
        for (i = 0; i < CAN_COM_MAX; i++) {
            if (HAL_CAN_GetStatus(i, &canstatus)) {
                if (YX_ACmpString(CASESENSITIVE, (INT8U *)&canstatus, (INT8U *)&s_canstatus[i], sizeof(canstatus), sizeof(canstatus)) != STR_EQUAL) {
                    YX_MEMCPY((INT8U *)&s_canstatus[i], sizeof(canstatus), (INT8U *)&canstatus, sizeof(canstatus));
                    wstrm = YX_STREAM_GetBufferStream();
                    YX_WriteBYTE_Strm(wstrm, i + 1);                           /* 通道号 */
                    YX_WriteBYTE_Strm(wstrm, canstatus.status);
                    YX_WriteBYTE_Strm(wstrm, canstatus.lec);
                    YX_WriteBYTE_Strm(wstrm, canstatus.errorstep);
                    YX_WriteBYTE_Strm(wstrm, canstatus.tec);
                    YX_WriteBYTE_Strm(wstrm, canstatus.rec);
                    YX_MMI_DirSend(UP_PE_CMD_CAN_BUS_STATUS_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
                }
            }
        }
    }
#endif
}

/*******************************************************************

** 函数名:     YX_MMI_InitCan
** 函数描述:   初始化模块
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitCan(void)
{
    INT8U i;

    for (i = 0; i < s_funnum; i++) {
        YX_MMI_Register(s_functionentry[i].cmd, s_functionentry[i].entryproc);
    }    
    s_scantmr  = OS_CreateTmr(TSK_ID_APP, (void *)0, ScanTmrProc);
    OS_StartTmr(s_scantmr,  PERIOD_SCAN);
}

/*****************************************************************************
**  函数名:  YX_MMI_CAN_ReportData
**  函数描述: 上报数据
**  参数:    [in] data :
**           [in] len  :
**  返回:    FALSE:执行失败 TRUE:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_CAN_ReportData(INT8U* data, INT16U len)
{
    #if EN_DEBUG > 0
    printf_com("<**** 上报can数据到mpu ****>\r\n");
    printf_hex(data, len);
    #endif
    
    return YX_MMI_DirSend(UP_PE_CMD_CAN_DATA_REPORT, data, len);
}

/*****************************************************************************
**  函数名:  YX_MMI_CAN_ReportMulFrameData
**  函数描述: 上报多帧数据到主机
**  参数:    [in] com  :
**           [in] id   :
**           [in] data :
**           [in] len  :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_CAN_ReportMulFrameData(INT8U com, INT32U id, INT8U* data, INT16U len)
{
    STREAM_T *wstrm; 

    if ((len + 12) > 1024) return FALSE;
    
    wstrm = YX_STREAM_GetBufferStream();
    
    YX_WriteHWORD_Strm(wstrm, YX_MMI_GetSendSeq());                    /* 流水号 */
    YX_WriteBYTE_Strm(wstrm, com + 1);                                 /* 通道号 */
    YX_WriteBYTE_Strm(wstrm, 1);                                       /* 数据个数 */
    YX_WriteLONG_Strm(wstrm, id);                                      /* 帧ID */
    if (id <= 0x7FF) {
        YX_WriteBYTE_Strm(wstrm, CAN_ID_TYPE_STD + 1);
    } else {
        YX_WriteBYTE_Strm(wstrm, CAN_ID_TYPE_EXT + 1);
    }
    
    YX_WriteBYTE_Strm(wstrm, CAN_RTR_TYPE_DATA + 1);
    YX_WriteHWORD_Strm(wstrm, len + 2);                                /* 数据长度 */
    YX_WriteHWORD_Strm(wstrm, len);                          /* 有效数据长度 */
    YX_WriteDATA_Strm(wstrm, data, len);                               /* 数据 */

    return YX_MMI_CAN_ReportData(YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

#endif

