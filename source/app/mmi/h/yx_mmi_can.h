/********************************************************************************
**
** 文件名:     yx_mmi_can.h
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
#ifndef H_YX_MMI_CAN
#define H_YX_MMI_CAN           1


#if EN_MMI > 0

/*
********************************************************************************
* 宏定义
********************************************************************************
*/

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/


typedef enum {
    CAN_EXTDATA_ID_FUN_ON_OFF       = 0x01,
    CAN_EXTDATA_ID_ISO15765_SET     = 0x02,
    CAN_EXTDATA_ID_NOTICE_RECEIVE   = 0x03,
    CAN_EXTDATA_ID_SEND             = 0x04,
    CAN_EXTDATA_ID_NOTICE_RESULT    = 0x05,
    CAN_EXTDATA_ID_EXT_CAN_DATA     = 0x06,
    CAN_EXTDATA_ID_PERIOD_SEND      = 0x10,
    CAN_EXTDATA_ID_MAX
} CAN_EXTDATA_ID_E;

/* can协议类型 */
typedef enum {
    CAN_PROTOCOL_TYPE_NORMAL    = 0x00,
    CAN_PROTOCOL_TYPE_J1939     = 0x01,
    CAN_PROTOCOL_TYPE_ISO15765  = 0x02,
    
    CAN_PROTOCOL_TYPE_USER0     = 0x18,
    CAN_PROTOCOL_TYPE_USER1     = 0x19,
    CAN_PROTOCOL_TYPE_USER2     = 0x1A,
    CAN_PROTOCOL_TYPE_USER3     = 0x1B,

    CAN_PROTOCOL_TYPE_MAX
} CAN_PROTOCOL_TYPE_E;


typedef enum {
    CAN_PACKET_RESULT_OK            = 0x01,
    CAN_PACKET_RESULT_OVERTIME      = 0x02,
    CAN_PACKET_RESULT_OTHER         = 0x0f,
    CAN_PACKET_RESULT_MAX
} CAN_PACKET_RESULT_E;


/*******************************************************************
** 函数名:     YX_MMI_InitCan
** 函数描述:   初始化模块
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitCan(void);

/*****************************************************************************
**  函数名:  YX_MMI_CAN_ReportData
**  函数描述: 上报数据
**  参数:    [in] data :
**           [in] len  :
**  返回:    FALSE:执行失败 TRUE:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_CAN_ReportData(INT8U* data, INT16U len);

/*****************************************************************************
**  函数名:  YX_MMI_CAN_ReportMulFrameData
**  函数描述: 上报多帧数据到主机
**  参数:    [in] com  :
**           [in] id   :
**           [in] data :
**           [in] len  :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_CAN_ReportMulFrameData(INT8U com, INT32U id, INT8U* data, INT16U len);

#endif
#endif
