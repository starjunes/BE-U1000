/******************************************************************************
**
** 文件名   : yx_mmi_extprotocol.c
** 版权所有 : (c) 2005-2022 厦门雅迅网络股份有限公司
** 文件描述 : 扩展业务
** 创建人   : cym  ,  2022年2月11日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2022 /2/11 | cym     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"
#include "yx_mmi_drv.h"
#include "yx_mmi_extprotocol.h"
#include "dal_pp_drv.h"
#include "yx_power_man.h"
#include "yx_nm_man.h"
#include "hal_can_drv.h"
#include "yx_car_control_type.h"
#include "yx_uds_did.h"
#include "yx_bluetooth.h"
#include "yx_mmi_gztest.h"
#include "yx_car_control.h"
#include "dal_gsen_drv.h"
#include "yx_ecall.h"

/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/
/* RTC唤醒时间 */
#define RTC_WAKE_PERIOD         604800UL         // (单位秒)等于7天


/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef struct {
    BOOLEAN isWakeEn;      /* 是否唤醒 */
    INT32U  wakePeriod;    /* 唤醒周期(单位秒) */
} RTC_ALARM_T;


/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_an_status = 0x00;
static INT8U s_gps_status_last = 0x00;
static RTC_ALARM_T s_alarm = {TRUE, RTC_WAKE_PERIOD};

/*
********************************************************************************
* 定义本地函数
********************************************************************************
*/
extern INT16U g_gz_reced;
static GPS_STATUS_T s_gps_statsu = {0, 0, 0, 0, 0, 0};
static GPS_VAL_T    s_gps_val = {0, 0, 0, 0, 0};
GPS_STATUS_T* YX_MMI_ExtProtocol_GetGpsStatus(void)
{
    return &s_gps_statsu;
}

GPS_VAL_T* YX_MMI_ExtProtocol_GetGpsVal(void)
{
    return &s_gps_val;
}
/*****************************************************************************
**  函数名  : HdlMsg_DN_PE_CMD_REAL_TIME_STATUS
**  函数描述: 主机实时状态下发
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void HdlMsg_DN_PE_CMD_REAL_TIME_STATUS(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i, paranum;
    INT8U status, stalen, stacon;
    STREAM_T rstrm;
    INT8U *tmp;
    INT8U  tmp1Byte;
    INT16U tmp2Byte;
    INT32U tmp4Byte;

    if (cmd != DN_PE_CMD_REAL_TIME_STATUS) return;

    YX_InitStrm(&rstrm, data, datalen);
    paranum = YX_ReadBYTE_Strm(&rstrm); 
    for (i = 0; i < paranum; i++) {
        status = YX_ReadBYTE_Strm(&rstrm); 
        stalen = YX_ReadBYTE_Strm(&rstrm);
        if (stalen == 1) {
            stacon = YX_ReadBYTE_Strm(&rstrm);
        } else if (status == 0x09){
            
            tmp = YX_GetStrmPtr(&rstrm);
            //
            Chartolong(&tmp4Byte, &tmp[5]);
            s_gps_statsu.TBOX_GPS_Longitude = tmp4Byte;
            // ????
            tmp1Byte = tmp[0] & 0x04;
            s_gps_statsu.TBOX_GPS_LongitudeType = (tmp1Byte)?1:0;
            
            // ??
            Chartolong(&tmp4Byte, &tmp[1]);
            s_gps_val.TBOX_GPS_Latitude = tmp4Byte;
            // ????
            tmp1Byte = tmp[0] & 0x08;
            s_gps_val.TBOX_GPS_LatitudeType= (tmp1Byte)?1:0;

            // ?????
            Chartoshort(&tmp2Byte, &tmp[13]);
            s_gps_statsu.TBOX_GPS_Speed = tmp2Byte / 10;
            Chartoshort(&tmp2Byte, &tmp[15]);
            s_gps_statsu.TBOX_GPS_Direction = tmp2Byte * 10;
            
            // ????
            tmp1Byte = tmp[0] & 0x30;
            if (tmp1Byte == 0) {
                s_gps_statsu.TBOX_GPS_Location = 0;
            } else if (tmp1Byte == 0x10) {
                s_gps_statsu.TBOX_GPS_Location = 0x01;
            } else if (tmp1Byte == 0x20) {
                s_gps_statsu.TBOX_GPS_Location = 0x02;
            } else {
                s_gps_statsu.TBOX_GPS_Location = 0x03;
            }

            // ??????0x01
            if (tmp[17] == 0x01) {
                s_gps_statsu.TBOX_GPS_StarsNumber = tmp[18];
                s_gps_val.TBOX_GPS_PDOP = tmp[19];
                s_gps_val.TBOX_GPS_HDOP = tmp[20];
                s_gps_val.TBOX_GPS_VDOP = tmp[21];                
            }
            YX_MovStrmPtr(&rstrm, stalen);
        } else {
            return;
        }
        //if (stalen != 1) return;
        
        if (status == 0x01) {           //电源模式
            YX_POWER_MAN_SetGsmMode(stacon);
        } else if (status == 0x02) {    //can使用状态
            if (stacon == 0x00) {
                g_gz_reced = 0;
                YX_NM_SetSleepflag(FALSE);
            } else {
                YX_NM_SetSleepflag(TRUE);
            }
        } else if (status == 0x04) {    // OTA状态(tbox通过FOTA升级其他)
            if (stacon == 0x00) {
                YX_CAR_CTRL_UpdateFotaStatus(0x00);    // 正常模式
            } else if (stacon == 0x01) {
                YX_CAR_CTRL_UpdateFotaStatus(0x01);    // OTA模式
            }
        } else if (status == 0x05) {    // 天线状态
            s_an_status = stacon;    
        } else if (status == 0x09) {    //GPS状态
            s_ecall_status = stacon;

        } else if (status == 0x24) {	//ecall通话状态
			YX_SetCallingSta(stacon);
		} else if (status == 0x25) {	//ecall状态
			YX_SetEcallSta(stacon);
		} else if (status == 0x28) {	//ecall模式
			YX_SetEcallMode(stacon);
		}else if (status == 0x21) {
			YX_SetMICSta(stacon);
		}else if (status == 0x22) {
			YX_SetSpkSta(stacon);
		} else {
            //return;	//下一个状态继续读
        }
    }
    
}

/*****************************************************************************
**  函数名  : HdlMsg_DN_PE_CMD_DTC_CODE_REG
**  函数描述: DTC故障码注册
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void HdlMsg_DN_PE_CMD_DTC_CODE_REG(INT16U cmd, INT8U *data, INT16U datalen)
{

}

/*****************************************************************************
**  函数名  : HdlMsg_DN_PE_CMD_DTC_CODE_STATUS
**  函数描述: DTC故障码状态
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void HdlMsg_DN_PE_CMD_DTC_CODE_STATUS(INT16U cmd, INT8U *data, INT16U datalen)
{

}

#if 1
extern WAKEUP_MPU_T s_wakeup_mpu;
extern BOOLEAN debug_printf_2_mpu(const char * fmt, ...);
/*****************************************************************************
**  函数名:  PeriodWakeConfig
**  函数描述: 周期唤醒设置
**  参数:    [in] data :
**           [in] len  :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
static BOOLEAN PeriodWakeConfig(INT8U* data, INT8U len)
{
    //WAKEUP_MPU_T wakeupmpu;
    STREAM_T rstrm;

    if (len !=5) {
        return false;
    }

    YX_InitStrm(&rstrm, data, len);
    s_wakeup_mpu.isValid  = YX_ReadBYTE_Strm(&rstrm);   /* 定时唤醒开关 */
    s_wakeup_mpu.time     = YX_ReadLONG_Strm(&rstrm);   /* (深度)休眠唤醒周期(秒) */
    
    debug_printf_2_mpu("<set rtc wake data:%02x %02x %02x %02x %02x\r\n", data[0], data[1], data[2], data[3], data[4]);

    //if (YX_MEMCMP(DAL_PP_GetParaPtr(PP_ID_WAKEUP_MPU), (INT8U *)&wakeupmpu, sizeof(wakeupmpu)) != 0) {
        //DAL_PP_StoreParaByID(PP_ID_WAKEUP_MPU, (INT8U *)&wakeupmpu, sizeof(wakeupmpu));
    //} 

    #if EN_DEBUG > 0
    printf_com("设置定时唤醒MPU\r\n");
    #endif
    return true;
}

/*******************************************************************
** 函数名:     PaserCommonData
** 函数描述:   解析通用参数
** 参数:       [in] wstrm:   数据流组帧
**             [in] sptr:    数据指针
**             [in] slen:    数据长度
** 返回:       成功返回TRUE；失败返回FALSE
********************************************************************/
static void PaserCommonData(STREAM_T *wstrm, INT8U *sptr, INT32U slen)
{
    INT8U i, paranum, paratype, paralen, result, btPos;
    STREAM_T rstrm;

    YX_InitStrm(&rstrm, sptr, slen);
    paranum = YX_ReadBYTE_Strm(&rstrm);                                        /* 参数个数 */
    YX_WriteBYTE_Strm(wstrm, paranum);
    for (i = 0; i < paranum; i++) {
        paratype = YX_ReadBYTE_Strm(&rstrm);                                   /* 参数类型 */
        paralen  = YX_ReadBYTE_Strm(&rstrm);                                   /* 参数长度 */
        YX_WriteBYTE_Strm(wstrm, paratype);
        if (paralen > YX_GetStrmLeftLen(&rstrm)) {
            YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
            break;
        }
        result = FALSE;
        switch (paratype)
        {
        case PARA_MYTEL:                                                       /* 本机号码 */
            
            break;
        case PARA_SMSC:                                                        /* 短信服务中心号码 */
            
            break;
        case PARA_ALARMTEL:                                                    /* 报警号码 */
            
            break;
        case PARA_SERVER1_MAIN:                                                /* 第一服务器通信参数（主） */
            
            break;
        case PARA_SERVER1_BACK:                                                /* 第一服务器通信参数（副） */

            break;
        case PARA_SERVER1_ATTRIB:                                              /* 第一服务器通信属性 */

            break;
        case PARA_SERVER1_AUTHCODE:                                            /* 第一服务器鉴权码 */

            break;
        case PARA_SERVER1_LINK:                                                /* 第一服务器链路维护参数 */

            break;
        case PARA_SERVER2_MAIN:                                                /* 第二服务器通信参数（主） */

            break;
        case PARA_SERVER2_BACK:                                                /* 第二服务器通信参数（副） */

            break;
        case PARA_SERVER2_ATTRIB:                                              /* 第二服务器通信属性 */

            break;
        case PARA_SERVER2_AUTHCODE:                                            /* 第二服务器鉴权码 */

            break;
        case PARA_SERVER2_LINK:                                                /* 第二服务器链路维护参数 */

            break;
        case PARA_VEHICHE_PROVINCE:                                            /* 车辆归属地 */

            break;
        case PARA_VEHICHE_CODE:                                                /* 车牌号 */

            break;
        case PARA_VEHICHE_COLOUR:                                              /* 车辆颜色 */

            break;
        case PARA_VEHICHE_BRAND:                                               /* 车辆分类 */
            result = true;
            break;
        case PARA_VEHICHE_VIN:                                                 /* 车辆VIN */

            break;
        case PARA_DEVICEINFO:                                                  /* 设备信息 */

            break;
        case PARA_SLEEP:                                                       /* 省电参数 */
            
            break;
        case PARA_AUTOREPT:                                                    /* 主动上报参数 */

            break;
        case PARA_DEVICEID:                                                    /* 设备ID */

            break;
        case PARA_SMSPSW:                                                      /* 短信命令密码 */

            break;
        case PARA_SLEEP_WAKEUP:

            break;
        case PARA_ALARM_STA:                                                   /* 紧急报警状态 */

            break;
        case PARA_DATA_GPS:                                                    /* GPS数据 */

            break;
        case PARA_DATA_TAX_STATE:

            break;
        case PARA_DATA_FT_SELF:

            break;

        case PARA_DEV_TUHAO:
            
            break;

        case PARA_WAKE_TIME:                                                   /* 定时唤醒(定位秒)(RW) */
            result = PeriodWakeConfig((INT8U*)YX_GetStrmPtr(&rstrm), paralen);
            break;
            
        case PARA_PART_DEVID:                                                 /* 配件ID(SN码)(RW) */
            btPos = YX_ReadBYTE_Strm(&rstrm);    // 类型
            paralen -= 1;
            result = YX_BT_SetBtPara(0x01, btPos, (INT8U*)YX_GetStrmPtr(&rstrm), paralen);
            break;
            
        case PARA_PART_DRAW_NUM:                                              /* 配件图号(零件号)(RW) */
            btPos = YX_ReadBYTE_Strm(&rstrm);    // 类型
            paralen -= 1;
            result = YX_BT_SetBtPara(0x02, btPos, (INT8U*)YX_GetStrmPtr(&rstrm), paralen);
            break;
            
        case PARA_PART_SKEY:                                                  /* 配件密钥(RW) */        
            btPos = YX_ReadBYTE_Strm(&rstrm);    // 类型
            paralen -= 1;
            result = YX_BT_SetBtPara(0x03, btPos, (INT8U*)YX_GetStrmPtr(&rstrm), paralen);
            break;
        
        default:
            result = false;
            break;
        }
        
        YX_MovStrmPtr(&rstrm, paralen);
        if (result) {
            YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
        } else {
            YX_WriteBYTE_Strm(wstrm, PE_NAK_MMI);
        }
    }
}


/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_SLAVE_GET_PARA
** 函数描述:   从机查询通用参数请求应答
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_SLAVE_GET_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    PaserCommonData(wstrm, data, datalen);
    YX_MMI_ListAck(UP_PE_CMD_SLAVE_GET_PARA, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_HOST_SET_PARA
** 函数描述:   主机设置通用参数
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_HOST_SET_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    PaserCommonData(wstrm, data, datalen);
    YX_MMI_ListSend(UP_PE_ACK_HOST_SET_PARA, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_HOST_GET_PARA
** 函数描述:   主机查询通用参数
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_HOST_GET_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i, paranum, paratype, len, pos, getParaNum;
    STREAM_T rstrm;
    INT8U *wstrm;
    INT16U wstrmIdx;
    INT16U wstrmSize;
    char* pver;
    
    wstrm = YX_STREAM_GetStreamBufPtr();
    wstrmSize = YX_STREAM_GetStreamBufSize();
    wstrmIdx = 1;
    getParaNum = 0;
    
    YX_InitStrm(&rstrm, data, datalen);
    paranum = YX_ReadBYTE_Strm(&rstrm);                                        /* 参数个数 */
    
    for (i = 0; i < paranum; i++) {
        paratype = YX_ReadBYTE_Strm(&rstrm);                                   /* 参数类型 */
        
        switch (paratype) 
        {
        case PARA_DEVICEID:                                                    /* 设备ID */
            
            break;
        case PARA_WAKEUP_EVENT:
            
            break;
        case PARA_DEV_TUHAO:

            break;

        case PARA_WAKE_TIME:                                                  /* 定时唤醒(定位秒)(RW) */
            PeriodWakeConfig((INT8U*)YX_GetStrmPtr(&rstrm), YX_GetStrmLeftLen(&rstrm));
            break;

        case PARA_GET_MCU_VER:
            pver = YX_GetVersion();                                                    /* 版本号 */        
            len = YX_STRLEN(pver) + 1;
            if ((len + wstrmIdx) < wstrmSize) {
                wstrm[wstrmIdx++] = paratype;                    // 参数类型
                wstrm[wstrmIdx++] = len;                         // 参数长度
                // 参数内容
                YX_MEMCPY(&wstrm[wstrmIdx], YX_STRLEN(pver), (INT8U*)pver, YX_STRLEN(pver));    
                wstrmIdx += YX_STRLEN(pver);
                wstrm[wstrmIdx] = 0;
                wstrmIdx += 1;  
                getParaNum++;
            }  

            break;
            
        case PARA_PART_DEVID:                                                 /* 配件ID(SN码)(RW) */
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x01, pos);
            break;
            
        case PARA_PART_DRAW_NUM:                                              /* 配件图号(零件号)(RW) */
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x02, pos);
            break;
            
        case PARA_PART_SKEY:                                                  /* 配件密钥(RW) */        
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x03, pos);
            break;
            
        case PARA_PART_SOFT_VER:                                              /* 配件软件版本(R) */
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x04, pos);
            break;
            
        case PARA_PART_HARD_VER:                                              /* 配件硬件版本(R) */   
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x05, pos);
            break;

        case PARA_PART_BT_MAC:                                                /* 蓝牙MAC地址 */
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x06, pos);
            break;
            
        case PARA_PART_BT_IN_VER:                                                /* 蓝牙MAC地址 */
            pos  = YX_ReadBYTE_Strm(&rstrm); 
            YX_BT_GetBtPara(0x07, pos);
            break;            
        default:
            
            break;
        }
    }
    if (getParaNum) {
        wstrm[0] = getParaNum;
        YX_MMI_ListSend(UP_PE_ACK_HOST_GET_PARA, wstrm, wstrmIdx, 0, 0, 0);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CTL_FUNCTION
** 函数描述:   功能控制
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CTL_FUNCTION(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i, num, control, onoff;
    STREAM_T rstrm;
    STREAM_T *wstrm;
    
    YX_InitStrm(&rstrm, data, datalen);
    wstrm = YX_STREAM_GetBufferStream();
    num = YX_ReadBYTE_Strm(&rstrm);                                            /* 控制个数 */
    for (i = 0; i < num; i++) {
        control = YX_ReadBYTE_Strm(&rstrm);                                    /* 控制类型 */
        onoff   = YX_ReadBYTE_Strm(&rstrm);                                    /* 控制开关 */
        (void)onoff;
        switch (control)
        {
        case 0x01:                                                             /* DB9时钟脉冲(1HZ) E3H模式*/
        case 0x02:                                                             /* DB9输出捕获脉冲  E2H模式*/
        case 0x03:                                                             /* DB9输入里程脉冲  E1H模式*/

        case 0x06:                                                              /* 主机请求恢复出厂设置 */
            PP_DelAllPara(0x55);        
            OS_RESET(RESET_EVENT_INITIATE);
            break;

        case 0x07:    // 快速待机
            YX_POWER_MAN_FastEnterStandby();
            break;
        case 0x08:    // 快速睡眠

            break;
        case 0x09:    // 重新连接
            if (onoff == 0x01) {
                YX_MMI_Sleep();
                YX_MMI_Wakeup();
            }
            break;
        case 0x0A:
            
            break;
        default:
            break;
        }
    }
    YX_WriteBYTE_Strm(wstrm, 0x01);
    YX_MMI_ListSend(UP_PE_ACK_CTL_FUNCTION, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_GSEN_SWITCH
** 函数描述:   六轴数据上报开关
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_GSEN_SWITCH(INT16U cmd, INT8U *data, INT16U datalen)
{
    BOOLEAN sw;
    INT16U  period;
    STREAM_T rstrm;
    BOOLEAN result = 0x02;;

    if ((data == NULL) || (datalen == 0)) {
        return;
    }

    YX_InitStrm(&rstrm, data, datalen);
    sw     = YX_ReadBYTE_Strm(&rstrm);
    period = YX_ReadHWORD_Strm(&rstrm);
    if (YX_MMI_SetGsenReportPara(sw,period )) {
        result = 0x01;
    }
    YX_MMI_DirSend(UP_PE_ACK_GSEN_SWITCH, &result, 1);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_GSEN_REPOR
** 函数描述:   数据上报应答
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_GSEN_REPOR(INT16U cmd, INT8U *data, INT16U datalen)
{

}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAR_CTRL_REQ
** 函数描述:   车控请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAR_CTRL_REQ(INT16U cmd, INT8U *data, INT16U datalen)
{
    STREAM_T rstrm;
    INT16U seq;
    INT8U com, num, ctltype, len, result;
    INT8U para[32], ack[4];

    if (cmd != DN_PE_CMD_CAR_CTRL_REQ) return;
    
    if ((data == NULL) || (datalen == 0)) {
        return;
    }

    YX_InitStrm(&rstrm, data, datalen);    

    seq = YX_ReadHWORD_Strm(&rstrm);
    com = YX_ReadBYTE_Strm(&rstrm);
    num = YX_ReadBYTE_Strm(&rstrm);

    if (com >= CAN_COM_MAX) {
        return;
    }

    // 目前只支持1个指令控制
    if (num != 1) {
        return;
    }

    ctltype = YX_ReadBYTE_Strm(&rstrm);
    if ((ctltype < (CMD_TYPE_SEARCH_CAR + 1)) || (ctltype > MAX_CAR_CMD_TYPE)) {
        return;
    }
    len = YX_ReadBYTE_Strm(&rstrm);
    if (len > sizeof(para)) return;

    YX_ReadDATA_Strm(&rstrm, para, len);
    if ((ctltype - 1) == CMD_TYPE_CTRL_CHARGE) {    // 充电控制特殊处理
        result = YX_CAN_CTRL_TYPE_ChargeCtrl(para, len);
        ack[0] = seq >> 8;
        ack[1] = seq;
        ack[2] = result;
        YX_MMI_DirSend(UP_PE_ACK_CAR_CTRL_REQ, ack, 3);
    } else if ((ctltype -1) == CMD_TYPE_CTRL_GO){
        result = YX_CAN_CTRL_TYPE_GoCtrl(para, len, seq);
        ack[0] = seq >> 8;
        ack[1] = seq;
        ack[2] = result;
        YX_MMI_DirSend(UP_PE_ACK_CAR_CTRL_REQ, ack, 3);
    }
    else {
        result = YX_CAR_CTRL_TYPE_SetComand(com - 1, seq, CMD_SRC_MPU, ctltype - 1, para, len); 
        #if DEBUG_CCT > 0
        printf_com("<**** 收到车控指令:(%d),(%d),(cmd:0x%x),len(%d) ****>\r\n",com-1, seq, ctltype, len);
        printf_hex(para, len);
        #endif
        ack[0] = seq >> 8;
        ack[1] = seq;
        ack[2] = result;
        YX_MMI_DirSend(UP_PE_ACK_CAR_CTRL_REQ, ack, 3);
    }

}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_CAR_CTRL_RESULT
** 函数描述:   车控结果上报
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CAR_CTRL_RESULT(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_ACK_CAR_CTRL_RESULT) return;
    
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_COM_GZ_REQ
** 函数描述:   工装检测请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_COM_GZ_REQ(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_CMD_GZ_REQ) return;
    #if EN_GZ_TEST > 0
    YX_MMI_GzTestReqHdl(cmd, data, datalen);
    #endif
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_BT_CTRL_REQ
** 函数描述:   蓝牙操作请求
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_BT_CTRL_REQ(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U type, ctrl;
    
    if (cmd != DN_PE_CMD_BT_CTRL_REQ) return;

    #if DEBUG_BT > 0
    printf_com("\r\n<**** cmd(0x%x), len(%d) ****>\r\n",cmd, datalen);
    if (datalen > 32) {
        printf_hex(data, 32);
    } else {
        printf_hex(data, datalen);
    }
    #endif
    
    type = data[0];
    if ((!type) || (type > 0x04)) {
        return;
    }

    ctrl = data[1];
    if (ctrl == 0x01) {
        YX_BT_CtrlReq(type);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_BT_CTRL_REQ
** 函数描述:   蓝牙数据透传下行(MPU-> MCU-> BT)
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_BT_DATA_DOWN(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U type;
    BOOLEAN rt;
    INT8U ack[2];
    
    if (cmd != DN_PE_CMD_BT_DATA_DOWN) return;
    type = data[0];
    
    #if DEBUG_BT > 0
    printf_com("\r\n<**** cmd(0x%x), len(%d) ****>\r\n",cmd, datalen);
    if (datalen > 32) {
        printf_hex(data, 32);
    } else {
        printf_hex(data, datalen);
    }
    #endif
    
    if (((!type) || (type > 0x04)) && (datalen <= 1)) {
        return;
    }

    rt = YX_BT_UpdateDataUpload(type, &data[1], datalen - 1);

    if (type == 0x01) {
        ack[0] = type;
        if (!rt) {
            ack[1] = 0x02;
        } else {
            ack[1] = 0x01;
        }
        
        YX_MMI_DirSend(UP_PE_ACK_BT_DATA_DOWN, ack, 2);
    } else {
        if (data[1] != 0x08) {
            ack[0] = type;
            if (!rt) {
                ack[1] = 0x02;
            } else {
                ack[1] = 0x01;
            }
            
            YX_MMI_DirSend(UP_PE_ACK_BT_DATA_DOWN, ack, 2);
        } 
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_BT_DATA_UP
** 函数描述:   蓝牙数据透传上行(BT-> MCU-> MPU)
** 参数:       [in] cmd:     命令编码
**             [in] data:    数据指针
**             [in] datalen: 数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_BT_DATA_UP(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_ACK_BT_DATA_UP) return;

    #if DEBUG_BT > 0
    printf_com("\r\n<**** cmd(0x%x), len(%d) ****>\r\n",cmd, datalen);
    if (datalen > 32) {
        printf_hex(data, 32);
    } else {
        printf_hex(data, datalen);
    }
    #endif

    if (data[1] == 0x01) {
        YX_MMI_ListAck(DN_PE_ACK_BT_DATA_UP, _SUCCESS);
    }
}

#endif

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_EBCALL_KEY
** 函数描述:   ecall状态相关功能上报应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_EBCALL_KEY(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_ACK_EBCALL_KEY) return;
	
    #if DEBUG_MMI > 0
    printf_com("<   ecall状态相关功能上报应答>\r\n");
    #endif
	
    YX_MMI_ListAck(UP_PE_CMD_EBCALL_KEY, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_BEEP_SOUND
** 函数描述:   蜂鸣器控制应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_BEEP_SOUND(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_ACK_BEEP_SOUND) return;
	
    #if DEBUG_MMI > 0
    printf_com("<蜂鸣器控制应答>\r\n");
    #endif
	
    YX_MMI_ListAck(UP_PE_CMD_BEEP_SOUND, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_EBCALL_KEY
** 函数描述:   ecall状态相关功能上报应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_AIRBAG_STA(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_ACK_AIRBAG_STA_UP) return;
	
    #if DEBUG_MMI > 0
    printf_com("<气囊状态上报应答>\r\n");
    #endif
	
    YX_MMI_ListAck(DN_PE_ACK_AIRBAG_STA_UP, _SUCCESS);
}

static FUNCENTRY_MMI_T s_functionentry_sub[] = {
    {DN_PE_CMD_REAL_TIME_STATUS,    HdlMsg_DN_PE_CMD_REAL_TIME_STATUS},
    {DN_PE_CMD_DTC_CODE_REG,        HdlMsg_DN_PE_CMD_DTC_CODE_REG    },
    {DN_PE_CMD_DTC_CODE_STATUS,     HdlMsg_DN_PE_CMD_DTC_CODE_STATUS },
    {DN_PE_ACK_SLAVE_GET_PARA,      HdlMsg_DN_PE_ACK_SLAVE_GET_PARA  },           
    {DN_PE_CMD_HOST_SET_PARA,       HdlMsg_DN_PE_CMD_HOST_SET_PARA   },            
    {DN_PE_CMD_HOST_GET_PARA,       HdlMsg_DN_PE_CMD_HOST_GET_PARA   },            
    {DN_PE_CMD_CTL_FUNCTION,        HdlMsg_DN_PE_CMD_CTL_FUNCTION    },    
    // 陀螺仪
    {DN_PE_CMD_GSEN_SWITCH,         HdlMsg_DN_PE_CMD_GSEN_SWITCH     },
    {DN_PE_ACK_GSEN_REPORT,         HdlMsg_DN_PE_ACK_GSEN_REPOR      },

    // 车控协议
    {DN_PE_CMD_CAR_CTRL_REQ,        HdlMsg_DN_PE_CMD_CAR_CTRL_REQ    },
    {DN_PE_ACK_CAR_CTRL_RESULT,     HdlMsg_DN_PE_CMD_CAR_CTRL_RESULT },

    // 工装检测请求
    {DN_PE_CMD_GZ_REQ,              HdlMsg_DN_PE_ACK_COM_GZ_REQ      },

    // 蓝牙升级
    {DN_PE_CMD_BT_CTRL_REQ,         HdlMsg_DN_PE_CMD_BT_CTRL_REQ     },
    {DN_PE_CMD_BT_DATA_DOWN,        HdlMsg_DN_PE_CMD_BT_DATA_DOWN    },
    {DN_PE_ACK_BT_DATA_UP,          HdlMsg_DN_PE_ACK_BT_DATA_UP      },
    // ecall
    {DN_PE_ACK_EBCALL_KEY,          HdlMsg_DN_PE_ACK_EBCALL_KEY      },	// 按键功能上报应答
	{DN_PE_ACK_AIRBAG_STA_UP,		HdlMsg_DN_PE_ACK_AIRBAG_STA 	 }, // 气囊状态上报应答
	{DN_PE_ACK_BEEP_SOUND,		    HdlMsg_DN_PE_ACK_BEEP_SOUND 	 }, // 蜂鸣器控制应答
	
};

/*****************************************************************************
**  函数名:  HdlMsg_DN_PE_CMD_COM_TRANSPARANT
**  函数描述: 通讯透传协议
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void HdlMsg_DN_PE_CMD_COM_TRANSPARANT(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i;
    INT16U sub_cmd;

    if (cmd != DN_PE_CMD_COM_TRANSPARANT) {
        return;
    }

    #if DEBUG_MMI > 0
    printf_com("<接收到0xFFF0透传下发数据>\r\n");
    printf_hex(data, datalen);
    #endif
    
    for (i = 0; i < sizeof(s_functionentry_sub) / sizeof(s_functionentry_sub[0]); i++) {
        sub_cmd = data[0];
        sub_cmd <<= 8;
        sub_cmd |= data[1];
        if (s_functionentry_sub[i].cmd == sub_cmd) {
            s_functionentry_sub[i].entryproc(sub_cmd, &data[2], datalen - 2);
            break;
        }
    }
}



/*****************************************************************************
**  函数名:  HdlMsg_DN_PE_CMD_COM_TRANSPARANT
**  函数描述: 客户特特殊扩展上行
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void HdlMsg_DN_PE_ACK_CLIENT_EXT_UP(INT16U cmd, INT8U *data, INT16U datalen)
{

}

/*****************************************************************************
**  函数名:  HdlMsg_DN_PE_ACK_CLIENT_EXT_DOWN
**  函数描述: 客户特特殊扩展下行
**  参数:    [in] cmd     :
**           [in] data    :
**           [in] datalen :
**  返回:    无
*****************************************************************************/
static void HdlMsg_DN_PE_ACK_CLIENT_EXT_DOWN(INT16U cmd, INT8U *data, INT16U datalen)
{

}


/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_1f01
** 函数描述:   压测协议处理
********************************************************************/
static void HdlMsg_DN_PE_CMD_1f01(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT16U len;
    STREAM_T rstrm;
    INT32U cur_tick = 0;

    (void)cmd;
    YX_InitStrm(&rstrm, data, datalen);
    (void)YX_ReadLONG_Strm(&rstrm);   /* pak_num, 丢包检测在上位机做 */
    len = YX_ReadHWORD_Strm(&rstrm);

    /* Bounds check */
    if (len > (INT16U)(datalen - 6)) { len = (INT16U)(datalen - 6); }

    temp_1f01_cnt++;

    OS_GetSysTick(&cur_tick);
    if ((cur_tick - temp_1f01_print_tick) >= 5000) {
        INT32U delta_cnt = temp_1f01_cnt - temp_1f01_last_cnt;
        INT32U delta_time = cur_tick - temp_1f01_print_tick;
        INT32U pps = (delta_time > 0) ? (delta_cnt * 1000 / delta_time) : 0;
        INT32U bytes_per_pkt = datalen + 9;
        INT32U kbps = (delta_time > 0) ? (INT32U)((INT64U)pps * bytes_per_pkt * 8 / 1000) : 0;
        printf("<STRESS> cnt=%u +%u/%ums pps=%u %u.%uk\r\n",
               (unsigned int)temp_1f01_cnt, (unsigned int)delta_cnt, (unsigned int)delta_time,
               (unsigned int)pps, (unsigned int)(kbps / 10), (unsigned int)(kbps % 10));
        temp_1f01_last_cnt = temp_1f01_cnt;
        temp_1f01_print_tick = cur_tick;
    }

    /* 快速响应：静态缓冲区 + 直接 UART 写，绕过 YX_DYM_Alloc */
    {
        /* 帧格式: 55 EA [校验] [类型] [版本] [cmd_h] [cmd_l] [len_h] [len_l] [data...] */
        /* 数据=counter(4) + 0x01(1) = 5 字节，总长=2+1+1+1+2+2+5=14 */
        static INT8U rsp[14];
        rsp[0] = 0x55; rsp[1] = 0xEA;
        rsp[3] = 0x0E;               /* PE_TYPE_YXMMI */
        rsp[4] = 0x03;               /* COM_VER_MMI */
        rsp[5] = 0x1F; rsp[6] = 0x01;  /* 0x1F01 */
        rsp[7] = 0; rsp[8] = 5;         /* 数据长 5 */
        rsp[9]  = (INT8U)(temp_1f01_cnt >> 24);
        rsp[10] = (INT8U)(temp_1f01_cnt >> 16);
        rsp[11] = (INT8U)(temp_1f01_cnt >> 8);
        rsp[12] = (INT8U)temp_1f01_cnt;
        rsp[13] = 0x01;
        rsp[2]  = YX_ChkSum_XOR(&rsp[5], 9);  /* XOR(cmd+datalen+counter+0x01) */
        BE_UART_WriteBlock(UART_COM_1, rsp, 14);
    }

    /* 0x1F02 回显数据响应 - 长包时上位机解析困难，按需启用 */
#if 0
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteLONG_Strm(wstrm, temp_1f01_cnt);
    YX_WriteHWORD_Strm(wstrm, len);
    YX_ReadDATA_Strm(&rstrm, YX_GetStrmPtr(wstrm), len);
    YX_MMI_DirSend(0x1f02, YX_GetStrmStartPtr(wstrm), len + 6);
#endif
}
static void HdlMsg_DN_PE_CMD_1f02(INT16U cmd, INT8U *data, INT16U datalen) { (void)cmd; (void)data; (void)datalen; }
static void HdlMsg_DN_PE_CMD_1f03(INT16U cmd, INT8U *data, INT16U datalen)
{
    STREAM_T rstrm;
    STREAM_T *wstrm;
    INT8U cmd_type;

    (void)cmd;
    if (datalen < 1) return;

    YX_InitStrm(&rstrm, data, datalen);
    cmd_type = YX_ReadBYTE_Strm(&rstrm);

    if (cmd_type == 0x01) {
        /* 重置计数器 */
        printf_com("<STRESS TEST> RESET: was %u, now 0\r\n", (unsigned int)temp_1f01_cnt);
        temp_1f01_cnt = 0;
        temp_1f01_last_cnt = 0;
        temp_1f01_print_tick = 0;
        temp_1f01_lost = 0;
    } else {
        /* 查询计数器 */
        printf_com("<STRESS TEST> QUERY: Total=%u\r\n", (unsigned int)temp_1f01_cnt);
    }

    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteLONG_Strm(wstrm, temp_1f01_cnt);
    YX_MMI_DirSend(0x1f03, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

static FUNCENTRY_MMI_T s_functionentry[] = {
    {DN_PE_CMD_COM_TRANSPARANT,         HdlMsg_DN_PE_CMD_COM_TRANSPARANT},
    {DN_PE_ACK_CLIENT_EXT_UP,           HdlMsg_DN_PE_ACK_CLIENT_EXT_UP},
    {DN_PE_CMD_CLIENT_EXT_DOWN,         HdlMsg_DN_PE_ACK_CLIENT_EXT_DOWN},
    {0x1f01,                            HdlMsg_DN_PE_CMD_1f01},
    {0x1f02,                            HdlMsg_DN_PE_CMD_1f02},
    {0x1f03,                            HdlMsg_DN_PE_CMD_1f03},
};

static INT8U s_funnum = sizeof(s_functionentry) / sizeof(s_functionentry[0]);

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_SendMcuStatus
**  函数描述: mcu上报状态
**  参数:    [in] type   : 0x01:MCU状态 0x02:can网络状态
**           [in] status : 状态只
**  返回:    FALSE:执行失败 TRUE:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_ExtProtocol_SendMcuStatus(INT8U type, INT8U status)
{
    STREAM_T *wstrm;
    
    if (!YX_MMI_IsON()) {
        return FALSE;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    // 状态个数
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 状态类型
    YX_WriteBYTE_Strm(wstrm, type);
    // 状态长度
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 状态内容
    YX_WriteBYTE_Strm(wstrm, status);
    return YX_MMI_DirSend(UP_PE_CMD_REAL_TIME_STATUS, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_SendMcuStatus2
**  函数描述: mcu上报状态
**  参数:    [in] type   : 0x01:MCU状态 0x02:can网络状态 0x03:唤醒原因 0x04:蓝牙状态
**           [in] status : 状态只
**  返回:    FALSE:执行失败 TRUE:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_ExtProtocol_SendMcuStatus2(INT8U type, INT8U* dala, INT8U len)
{
    STREAM_T *wstrm;
    
    if (!YX_MMI_IsON()) {
        return FALSE;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    // 状态个数
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 状态类型
    YX_WriteBYTE_Strm(wstrm, type);
    // 状态长度
    YX_WriteBYTE_Strm(wstrm, len);
    // 状态内容
    YX_WriteDATA_Strm(wstrm, dala, len);
    return YX_MMI_DirSend(UP_PE_CMD_REAL_TIME_STATUS, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_ReportGsenData
**  函数描述: 六轴数据上报
**  参数:    [in] type   : 数据类型
**           [in] status : 状态只
**  返回:    FALSE:执行失败 TRUE:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_ExtProtocol_ReportGsenData(const INT8U* datapack, INT8U len)
{
    INT8U i, typenum;
    STREAM_T *wstrm;

    if ((datapack == NULL) || (len != 14)) {
        return FALSE;
    }
    
    if (!YX_MMI_IsON()) {
        return FALSE;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    // 类型个数
    typenum = 0x08;
    YX_WriteBYTE_Strm(wstrm, typenum);
    // 总长度
    //YX_WriteBYTE_Strm(wstrm, 14); 

    for (i = 0; i < (typenum - 1); i++) {
        // 类型(X轴加速度)
        YX_WriteBYTE_Strm(wstrm, 0x06 + i);
        // 类型长度
        YX_WriteBYTE_Strm(wstrm, 0x02);
        // 类型内容
        YX_WriteBYTE_Strm(wstrm, datapack[i << 1]);
        YX_WriteBYTE_Strm(wstrm, datapack[(i << 1) + 1]);
    }
    // 六轴类型
    YX_WriteBYTE_Strm(wstrm, 0x0D);
    // 类型长度
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 类型内容
    YX_WriteBYTE_Strm(wstrm, 0x04);
    // return true;//
    return YX_MMI_DirSend(UP_PE_CMD_GSEN_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_ReportCarCtrlResul
**  函数描述: 上报车控制结果
**  参数:    [in] cmd     : 车控指令
**           [in] req_seq : 车控指令流水号
**           [in] cmdPara : 车控参数
**           [in] result  : 车控结果
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_ExtProtocol_ReportCarCtrlResul(INT8U cmd, INT16U req_seq, INT8U cmdPara, INT8U result)
{
    STREAM_T *wstrm;
    
    if (!YX_MMI_IsON()) {
        return FALSE;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    // 流水号
    YX_WriteHWORD_Strm(wstrm, YX_MMI_GetSendSeq());
    // 请求流水号
    YX_WriteHWORD_Strm(wstrm, req_seq);
    // 控制个数
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 控制类型
    YX_WriteBYTE_Strm(wstrm, cmd);
    // 控制结果长度
    YX_WriteBYTE_Strm(wstrm, 0x01);
    // 控制结果
    YX_WriteBYTE_Strm(wstrm, result);    

    #if DEBUG_CCT > 0
    printf_com("<**** (%d)上报车控结果:(cmd:%d), (result:0x%x) ****>\r\n",req_seq, cmd, result);
    #endif
    return YX_MMI_DirSend(UP_PE_CMD_CAR_CTRL_RESULT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  YX_MMI_ReportMcuLog
**  函数描述: 上报mcu日志
**  参数:    [in] type : 0x01:普通日志 0x02:警告日志 0x03:异常日志
**           [in] data : 车控指令流水号
**           [in] len  : 车控参数
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_ReportMcuLog(INT8U type, INT8U* data, INT16U len)
{
    STREAM_T *wstrm;
    
    if (!YX_MMI_IsON()) {
        return FALSE;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    // 流水号
    YX_WriteHWORD_Strm(wstrm, YX_MMI_GetSendSeq());
    // 日志类型
    YX_WriteBYTE_Strm(wstrm, type);
    // 控制结果长度
    YX_WriteHWORD_Strm(wstrm, len);
    // 控制结果
    YX_WriteDATA_Strm(wstrm, data, len);    

    #if EN_DEBUG > 1
    printf_com("<**** 上报日志(type:0x%x) ****>\r\n",type);
    #endif
    return YX_MMI_DirSend(UP_PE_CMD_MCU_LOG, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_GetPara
**  函数描述: 获取参数
**  参数:    [in] type :
**           [in] pos  : 蓝牙位置: 1:主蓝牙 2~4:从蓝牙
**           [in] data :
**           [in] len  :
**  返回:    无
*****************************************************************************/
void YX_MMI_ExtProtocol_GetPara(INT8U type, INT8U pos, INT8U* data, INT8U len)
{
    STREAM_T *wstrm;
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, 1);            // 参数个数
    YX_WriteBYTE_Strm(wstrm, type);         // 类型
    YX_WriteBYTE_Strm(wstrm, len + 1);      // 参数长度
    YX_WriteBYTE_Strm(wstrm, pos);          // 参数长度
    YX_WriteDATA_Strm(wstrm, data, len);    // 参数内容
    YX_MMI_ListSend(UP_PE_ACK_HOST_GET_PARA,  YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocl_GetBtCtrlReqResult
**  函数描述: 上报蓝牙操作请求结果
**  参数:    [in] btType :
**           [in] reuslt : 0x01成功 0x02失败
**  返回:    无
*****************************************************************************/
void YX_MMI_ExtProtocl_GetBtCtrlReqResult(INT8U btType, INT8U reuslt)
{
    INT8U ack[4];
    if ((!btType) || (btType > 0x04)) {
        return;
    }
    ack[0] = btType;
    ack[1] = 0x01;
    ack[2] = 0x01;
    ack[3] = reuslt;
    
    #if DEBUG_BT > 0
    printf_com("\r\n<**** cmd(0x%x), type:%d, result(%d) ****>\r\n",UP_PE_ACK_BT_CTRL_REQ, btType, reuslt);
    #endif

    YX_MMI_DirSend(UP_PE_ACK_BT_CTRL_REQ, ack, 4);
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_BtDataUpload
**  函数描述: 蓝牙数据透传上行
**  参数:    [in] btType : 蓝牙类型: 0x01:主蓝牙 0x02:左从蓝牙 0x03:右从蓝牙 0x04:后蓝牙
**           [in] data   :
**           [in] len    :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_ExtProtocol_BtDataUpload(INT8U btType, INT8U*data, INT16U len)
{
    STREAM_T *wstrm;

    if ((!btType) || (btType > 0x04)) {
        return FALSE;
    }
    #if DEBUG_BT > 0
    printf_com("\r\n<**** bt up, cmd(0x%x), type:%d ****>\r\n",UP_PE_CMD_BT_DATA_UP, btType);
    if (len >= 32) {
        printf_hex(data, 32);
    } else {
        printf_hex(data, len);
    }
    #endif    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, btType);       // 蓝牙类型
    YX_WriteDATA_Strm(wstrm, data, len);    // 数据内容
    return YX_MMI_DirSend(UP_PE_CMD_BT_DATA_UP,  YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
    //return YX_MMI_ListSend(UP_PE_CMD_BT_DATA_UP,  YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 3, 1, 0);
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_AckBTDownload
**  函数描述: 应答cong蓝牙升级数据
**  参数:    [in] pos    :
**           [in] result :
**  返回:    无
*****************************************************************************/
void YX_MMI_ExtProtocol_AckBTDownload(INT8U pos, INT8U result)
{
    INT8U ack[2];
    ack[0] = pos;
    ack[1] = result;
    YX_MMI_DirSend(UP_PE_ACK_BT_DATA_DOWN, ack, 2);
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_GetAntStatus
**  函数描述: 获取天线状态
**  参数:    无
**  返回:    bit0~1:4G主天线; bit2~3:4G副天线 bit4~5:定位天线
             0b00:正常; 0b01:对地短路 0b10:开路 0b11:预留
*****************************************************************************/
INT8U YX_MMI_ExtProtocol_GetAntStatus(void)
{
    return s_an_status;
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_IsAlarmSet
**  函数描述: 闹钟是否设置
**  参数:    无
**  返回:    TRUE:设置了定时唤醒
*****************************************************************************/
BOOLEAN YX_MMI_ExtProtocol_IsAlarmSet(void)
{
    return s_alarm.isWakeEn;
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_GetAlarmPeriod
**  函数描述: 定时唤醒周期(单位秒)
**  参数:    无
**  返回:    INT32U
*****************************************************************************/
INT32U YX_MMI_ExtProtocol_GetAlarmPeriod(void)
{
    return s_alarm.wakePeriod;
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_SlaverBtRemapDown
**  函数描述: 将从蓝牙位置转化成节点编号
**  参数:    [in] pos : 位置 2~4
**  返回:    节点 0~2
*****************************************************************************/
INT8U YX_MMI_ExtProtocol_SlaverBtRemapDown(INT8U pos)
{
    if (pos == 2) {           // 左
        return 1;
    } else if (pos == 3) {    // 右
        return 2;
    } else if (pos == 4) {    // 后
        return 0;
    }

    return 0;
}

/*****************************************************************************
**  函数名:  YX_MMI_ExtProtocol_SlaverBtRemapUp
**  函数描述: 将从蓝牙节点转化成位置
**  参数:    [in] node : 从节点0~2
**  返回:    位置
*****************************************************************************/
INT8U YX_MMI_ExtProtocol_SlaverBtRemapUp(INT8U node)
{
    if (node == 0) {           // 后
        return 4;
    } else if (node == 1) {    // 左
        return 2;
    } else if (node == 2) {    // 右
        return 3;
    }

    return 0;
}

/*****************************************************************************
**  函数名:  YX_MMI_InitExtProtocol
**  函数描述: 扩展协议初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_MMI_InitExtProtocol(void)
{
    INT8U i;
    for (i = 0; i < s_funnum; i++) {
        YX_MMI_Register(s_functionentry[i].cmd, s_functionentry[i].entryproc);
    }
}

