/********************************************************************************
**
** 文件名:     yx_mmi_sensor.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现外设传感器采集管理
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
#include "ac_adc_drv.h"
#include "dal_input_drv.h"
#include "dal_pulse_drv.h"
#include "dal_gsen_drv.h"
#include "dal_gpio_cfg.h"
#include "yx_debug.h"
#include "yx_ecall.h"
#include "yx_power_man.h"
#include "dal_gsen_drv.h"
#include "yx_mmi_extprotocol.h"
#if EN_MMI > 0
#include "yx_mmi_drv.h"

/*
********************************************************************************
* 定义模块配置参数
********************************************************************************
*/

#define PERIOD_SCAN           _MILTICK, 1

#define TRAILER_SUB(a, b)     ((a) > (b) ? ((a) - (b)) : ((b) - (a)))
#define TRAILER_ABS(a)        ((a) >= 0 ? (a) : (0 - (a)))
#define MAX_G_TH              2048    // 500mg
#define MAX_ANG_TH            15      // 3轴偏移超过15度
#define MAX_CHECK_TIMES       7       // 30秒内判断超过阈值7次
#define MAX_CHECK_PERIOD      30      // 30秒

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/

typedef struct {
    INT32U sensor;                /* 传感器状态 */
    INT16U ct_gpio;
    INT8U  gpio_onoff;            /* 主动上报开关 */
    INT16U gpio_period;           /* 主动上报时间间隔 */
    
    INT16U ct_rtc;                /* RTC上报计数器 */
    
    INT8U  pulse_onoff;           /* 里程脉冲开关 */
    INT16U pulse_period;          /* 里程脉冲采集周期 */
    INT8U  pulse_pkt;             /* 里程脉冲打包个数*/
    
    INT8U  ct_ad[ADC_CHN_MAX];
    INT8U  ad_onoff[ADC_CHN_MAX];
    INT16U ad_period[ADC_CHN_MAX];
    INT8U  ad_pkt[ADC_CHN_MAX];
    
    INT8U  acceleration;          /* 加速度 */
    INT16U sensitivity;           /* 碰撞灵敏度，ms */
    INT8U  hit_onoff;             /* 开关 */
    INT8U  hit_period;            /* 上报周期，秒 */
    INT8U  angle;                 /* 侧翻角度 */
    INT8U  ct_lockrob;            /* 锁住抢劫报警信号时间 */
    
    INT8U  key_time[4];           /* 按键起始时间 */
} TCB_T;

typedef struct {
    BOOLEAN sw;                   /* 上报开关:0x01打开上报功能、0x02:关闭上报功能。(默认开启) */         
    INT16U  timecnt;              /* 上报计时(单位100ms) */
    INT16U  period;               /* 上报计时(单位100ms) */
} GSEN_REPORT_T;


typedef struct {        
    INT16S x;                
    INT16S y;                
    INT16S z;                
} GSEN_GDATA_T;

typedef struct {        
    INT16S Ax;                
    INT16S Ay;                
    INT16S Az;                
} GSEN_ANGLE_T;

// 防盗提醒结构
typedef struct {
    BOOLEAN sw;                           /* TRUE:打开反倒提醒功能 */ 
    BOOLEAN isVaild;                      /* 是否标定过 */
    GSEN_GDATA_T          gThreshold;     /* 加速度静态标定阈值 */
    GSEN_ANGLE_T          aThreshold;     /* 角度静态标定阈值 */
    INT16U                timeout;        /* 30秒 */
    INT8U                 overCount;      /* 30秒内超过阈值7次 */
    INT8U                 maxCount;       /* 次数上限(默认7次) */
    INT16S                maxGdata;       /* 加速度相对加速度标定值的差值阈值 */
    INT16S                maxAdata;       /* 角度相对角度标定值的差值阈值 */
} GSEN_ARMING_T;

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
static INT8U s_scantmr;
static TCB_T s_tcb;

// 默认使能，1秒上报一次
static GSEN_REPORT_T s_gsen_report = {0x01, 0, 1};

static GSEN_ARMING_T s_gsen_arming;
/*****************************************************************************
**  函数名:  GsenserArmingCheckTmr
**  函数描述: 防盗功能处理定时器(100ms)
**  参数:    无
**  返回:    无
*****************************************************************************/
static void GsenserArmingCheckTmr(void)
{
    INT8U curAcc;
    static INT8U preAcc = 0xFF;
    const INT8U* pval;
    INT16S x1, y1, z1;
    INT32S x, y, z;
    static INT8U gsenSec = 0;

    curAcc = DAL_INPUT_ReadFilterStatus(IPT_ACC);

    if (curAcc != preAcc) {
        preAcc = curAcc;
        if (!curAcc) {
            s_gsen_arming.timeout = 0;
            s_gsen_arming.overCount = 0;
            s_gsen_arming.isVaild = FALSE;
        }
    }

    if ((s_gsen_arming.sw) && (!curAcc) && (DAL_HIT_IsInit()) && DAL_HIT_IsInitDelayFinish()) {

        if (!s_gsen_arming.isVaild) {
            // 获取加速度基准
            pval = DAL_HIT_GetSrcValue();
            x1 = (INT16S)((pval[0] << 8) | pval[1]);
            y1 = (INT16S)((pval[2] << 8) | pval[3]);
            z1 = (INT16S)((pval[4] << 8) | pval[5]);
            s_gsen_arming.gThreshold.x = x1;
            s_gsen_arming.gThreshold.y = y1;
            s_gsen_arming.gThreshold.z = z1;

            // 获取角度基准
            x = DAL_HIT_GetAngle(x1, y1, z1);
            y = DAL_HIT_GetAngle(y1, x1, z1);
            z = DAL_HIT_GetAngle(z1, x1, y1);
            s_gsen_arming.aThreshold.Ax = x;
            s_gsen_arming.aThreshold.Ay = y;
            s_gsen_arming.aThreshold.Az = z;
            s_gsen_arming.isVaild = TRUE;
            
            #if EN_DEBUG > 1
            printf_com("获取加速度静态基准值:");
            printf_com("x1(%d), y1(%d), z1(%d)\r\n",x1, y1, z1);
            printf_com("获取角度静态基准值(单位度):");
            printf_com("x(%d), y(%d), z(%d)\r\n",(INT32S)x, (INT32S)y, (INT32S)z);   
            #endif 
            return;
        } 

        if (++gsenSec >= 10) {    // 1秒周期
            gsenSec = 0;
            // 基准值有效
            if (s_gsen_arming.isVaild) {
                // 30秒计时
                if (s_gsen_arming.timeout < MAX_CHECK_PERIOD) {
                    s_gsen_arming.timeout++;
                    pval = DAL_HIT_GetSrcValue();
                    x1 = (INT16S)((pval[0] << 8) | pval[1]);
                    y1 = (INT16S)((pval[2] << 8) | pval[3]);
                    z1 = (INT16S)((pval[4] << 8) | pval[5]);
            
                    /* 判断加速度是否超过阈值 */
                    if (TRAILER_SUB(x1, s_gsen_arming.gThreshold.x) > s_gsen_arming.maxGdata) {        /* X轴方向 */
                        s_gsen_arming.overCount++;
                    }
                    
                    if (TRAILER_SUB(y1, s_gsen_arming.gThreshold.y) > s_gsen_arming.maxGdata) {        /* Y轴方向 */
                        s_gsen_arming.overCount++;
                    }
                    
                    if (TRAILER_SUB(z1, s_gsen_arming.gThreshold.z) > s_gsen_arming.maxGdata) {        /* Z轴方向 */
                        s_gsen_arming.overCount++;
                    }
            
                    if (s_gsen_arming.overCount > s_gsen_arming.maxCount) {
                        s_gsen_arming.overCount = 0;
                        s_gsen_arming.timeout   = 0;    // 重新计时
                        // 获取角度
                        x = DAL_HIT_GetAngle(x1, y1, z1);
                        y = DAL_HIT_GetAngle(y1, x1, z1);
                        z = DAL_HIT_GetAngle(z1, x1, y1);
                        
                        /* 判断角度是否超过阈值 */
                        if (TRAILER_SUB(x, s_gsen_arming.aThreshold.Ax) > s_gsen_arming.maxAdata) {        /* X轴方向 */
                            #if EN_DEBUG > 1
                            printf_com("<**** x轴角度超过阈值 ****>\r\n");
                            #endif
                            YX_MMI_SendGsensorInfo(GSENSOR_EVENT_TRAILER);
                            return;
                        }
                        
                        if (TRAILER_SUB(y, s_gsen_arming.aThreshold.Ay) > s_gsen_arming.maxAdata) {        /* Y轴方向 */
                            #if EN_DEBUG > 1
                            printf_com("<**** y轴角度超过阈值 ****>\r\n");
                            #endif                        
                            YX_MMI_SendGsensorInfo(GSENSOR_EVENT_TRAILER);
                            return;
                        }
                        
                        if (TRAILER_SUB(z, s_gsen_arming.aThreshold.Az) > s_gsen_arming.maxAdata) {        /* Z轴方向 */
                            #if EN_DEBUG > 1
                            printf_com("<**** z轴角度超过阈值 ****>\r\n");
                            #endif                       
                            YX_MMI_SendGsensorInfo(GSENSOR_EVENT_TRAILER);
                            return;                        
                        }
                    }
                    
                } else {
                    s_gsen_arming.timeout = 0;
                    s_gsen_arming.overCount = 0;
                }
            }
        }
    } 
    else {
        s_gsen_arming.timeout = 0;
        s_gsen_arming.overCount = 0;
        s_gsen_arming.isVaild = FALSE;
    }
}

/*******************************************************************
** 函数名:     GetSensorStatus
** 函数描述:   获取传感器状态
** 参数:       无
** 返回:       无
********************************************************************/
static INT32U GetSensorStatus(void)
{
    LONGWORD_UNION senstatus;

    senstatus.ulong = 0;
    
    /* 第1字节 */
    
    /* 第2字节 */
    if (DAL_INPUT_ReadInstantStatus(IPT_ACC))        senstatus.bytes.byte2 |= 0x80;   /* acc */
    if (DAL_INPUT_ReadInstantStatus(IPT_USBDET))     senstatus.bytes.byte2 |= 0x04;   /* USB_DET */
    if (DAL_INPUT_ReadInstantStatus(IPT_ECALL))      senstatus.bytes.byte2 |= 0x02;   /* ecall */
    
    
    /* 第3字节 */
    if (!DAL_INPUT_ReadFilterStatus(IPT_POWDECT2))   senstatus.bytes.byte3 |= 0x20;   /* 断电检测 */

    /* 第4字节 */
    if (DAL_INPUT_ReadInstantStatus(IPT_QCW))        senstatus.bytes.byte4 |= 0x08;   /* 新能源快充 */
    if (DAL_INPUT_ReadInstantStatus(IPT_SCW))        senstatus.bytes.byte4 |= 0x04;   /* 新能源慢充*/
    
    return senstatus.ulong;
}

/*******************************************************************
** 函数名:     SendAck
** 函数描述:   发送应答
** 参数:       [in]cmd:    命令编码
**             [in]type:   应答类型
** 返回:       无
********************************************************************/
static void SendAck(INT16U cmd, INT8U type)
{
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, type);
    YX_MMI_ListSend(cmd, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_REPORT_SENSOR_STATUS
** 函数描述:   主动上报GPIO传感器状态应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_REPORT_SENSOR_STATUS(INT16U cmd, INT8U *data, INT16U datalen)
{
    YX_MMI_ListAck(UP_PE_CMD_REPORT_SENSOR_STATUS, _SUCCESS);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_SET_SENSOR_FILTER
** 函数描述:   设置GPIO滤波参数
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_SET_SENSOR_FILTER(INT16U cmd, INT8U *data, INT16U datalen)
{
    SendAck(UP_PE_ACK_SET_SENSOR_FILTER, PE_ACK_MMI);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_SET_SENSOR_PARA
** 函数描述:   设置GPIO传感器参数
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_SET_SENSOR_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    if ((cmd != DN_PE_CMD_SET_SENSOR_PARA) ||(data == 0) || (datalen == 0)) {
        return;
    }
    
    s_tcb.gpio_onoff   = data[0];
    s_tcb.gpio_period  = (data[1] << 8) + data[2];
    
    #if DEBUG_MMI > 0
    printf_com("<设置GPIO传感器参数, 开关(0x%x), 周期(%d)>\r\n", s_tcb.gpio_onoff, s_tcb.gpio_period);
    #endif
    
    SendAck(UP_PE_ACK_SET_SENSOR_PARA, PE_ACK_MMI);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_REPORT_ODOPULSE
** 函数描述:   主动上报里程脉冲应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_REPORT_ODOPULSE(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (data[0] == PE_ACK_MMI) {
        YX_MMI_ListAck(UP_PE_CMD_REPORT_ODOPULSE, _SUCCESS);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_SET_ODOPULSE_PARA
** 函数描述:   设置里程脉冲参数
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_SET_ODOPULSE_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_CMD_SET_ODOPULSE_PARA) {
        return;
    }
    
    s_tcb.pulse_onoff   = data[0];
    s_tcb.pulse_period  = (data[1] << 8) + data[2];
    s_tcb.pulse_pkt     = data[3];
    
    #if DEBUG_MMI > 0
    printf_com("<设置里程脉冲参数, 开关(0x%x), 周期(%d), 打包数(%d)>\r\n", s_tcb.pulse_onoff, s_tcb.pulse_period, s_tcb.pulse_pkt);
    #endif
    
    SendAck(UP_PE_ACK_SET_ODOPULSE_PARA, PE_ACK_MMI);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_SET_AD_PARA
** 函数描述:   设置AD采集参数
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_SET_AD_PARA(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i, num, ch, ad_onoff, ad_pkt;
    INT16U ad_period;
    STREAM_T rstrm;
    
    if (cmd != DN_PE_CMD_SET_AD_PARA) {
        return;
    }
    
    YX_InitStrm(&rstrm, data, datalen);
    num = YX_ReadBYTE_Strm(&rstrm);
    
    #if DEBUG_MMI > 0
    printf_com("<设置AD采集参数, 通道数(%d):\r\n", num);
    #endif
    
    for (i = 0; i < num; i++) {
        ch         = YX_ReadBYTE_Strm(&rstrm);                                 /* 通道号 */
        ad_onoff   = YX_ReadBYTE_Strm(&rstrm);                                 /* 开关 */
        ad_period  = YX_ReadHWORD_Strm(&rstrm);                                /* 采集周期 */
        ad_pkt     = YX_ReadBYTE_Strm(&rstrm);                                 /* 打包数 */
        
        if (ch <= ADC_CHN_MAX) {
            s_tcb.ad_onoff[ch - 1]   = ad_onoff;
            s_tcb.ad_period[ch - 1]  = ad_period;
            s_tcb.ad_pkt[ch - 1]     = ad_pkt;
        }
        
        #if DEBUG_MMI > 0
        printf_com("(%d)(%d)(%d)(%d)\r\n", ch, ad_onoff, ad_period, ad_pkt);
        #endif
    }
    
    SendAck(UP_PE_ACK_SET_AD_PARA, PE_ACK_MMI);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_GET_AD
** 函数描述:   获取AD值
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_GET_AD(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i, num, channel;
    INT16U advalue;
    STREAM_T *wstrm;
    
    wstrm = YX_STREAM_GetBufferStream();
    
    num = data[0];
    
    #if DEBUG_MMI > 0
    printf_com("<获取AD值请求, 通道数(%d)>\r\n", num);
    #endif
    
    YX_WriteBYTE_Strm(wstrm, num);
    for (i = 0; i < num; i++) {
        channel = data[i + 1];
        YX_WriteBYTE_Strm(wstrm, channel);
        YX_WriteBYTE_Strm(wstrm, 0x01);
        if((channel - 1) < AD_POWER_MAX) {
            advalue = DAL_GPIO_ReadAD_Power(channel - 1);
        } else {
            advalue = AC_ADC_GetValue_Send(channel - 1);
        }
        YX_WriteHWORD_Strm(wstrm, advalue);
    }
    
    YX_MMI_ListSend(UP_PE_ACK_GET_AD, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_REPORT_AD
** 函数描述:   主动上报AD值应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_REPORT_AD(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (data[0] == PE_ACK_MMI) {
        YX_MMI_ListAck(UP_PE_CMD_REPORT_AD, _SUCCESS);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_REPORT_KEY
** 函数描述:   主动上报按键值应答
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_REPORT_KEY(INT16U cmd, INT8U *data, INT16U datalen)
{
    #if DEBUG_MMI > 0
    printf_com("<按键信号上报应答>\r\n");
    #endif
    //if (data[0] == PE_ACK_MMI) {
        YX_MMI_ListAck(UP_PE_CMD_REPORT_KEY, _SUCCESS);
    //}
}

#if EN_GSENSOR > 0
/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_HITCK_DMC_START
** 函数描述:   启动碰撞检测标定请求
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_HITCK_DMC_START(INT16U cmd, INT8U *data, INT16U datalen)
{
    #if DEBUG_MMI > 0
    printf_com("<启动碰撞侧翻标定, ctl(%d)>\r\n", data[0]);
    #endif
    
    if (DAL_HIT_StartCalibration()) {
        SendAck(UP_PE_ACK_HITCK_DMC_START, PE_ACK_MMI);
    } else {
        SendAck(UP_PE_ACK_HITCK_DMC_START, PE_NAK_MMI);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_HITCK_DMC_STOP
** 函数描述:   停止碰撞检测标定请求
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_HITCK_DMC_STOP(INT16U cmd, INT8U *data, INT16U datalen)
{
    #if DEBUG_MMI > 0
    printf_com("<停止碰撞侧翻标定, ctl(%d)>\r\n", data[0]);
    #endif
    
    if (DAL_HIT_StopCalibration()) {
        SendAck(UP_PE_ACK_HITCK_DMC_STOP, PE_ACK_MMI);
    } else {
        SendAck(UP_PE_ACK_HITCK_DMC_STOP, PE_NAK_MMI);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_HITCK_PARA_SET
** 函数描述:   碰撞检测参数设置请求
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_HITCK_PARA_SET(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_CMD_HITCK_PARA_SET) {
        return;
    }
    
    s_tcb.acceleration = data[0];                                              /* 加速度 */
    s_tcb.sensitivity  = (data[1] << 8) + data[2];                             /* 碰撞灵敏度 */
    s_tcb.hit_onoff    = data[3];                                              /* 开关 */
    s_tcb.hit_period   = data[4];                                              /* 上报周期，秒 */
    s_tcb.angle        = data[5];                                              /* 侧翻角度 */
    
    #if DEBUG_MMI > 0
    printf_com("<碰撞检测参数设置请求(%d)(%d)(%d)(%d)(%d)>\r\n", s_tcb.acceleration, s_tcb.sensitivity, s_tcb.hit_onoff, s_tcb.hit_period, s_tcb.angle);
    #endif
    
    if (DAL_HIT_SetGsensorPara(s_tcb.acceleration, s_tcb.sensitivity, s_tcb.angle, s_tcb.hit_onoff, s_tcb.hit_period)) {
        SendAck(UP_PE_ACK_HITCK_PARA_SET, PE_ACK_MMI);
    } else {
        SendAck(UP_PE_ACK_HITCK_PARA_SET, PE_NAK_MMI);
    }
    YX_MMI_SendGsensorInfo(DAL_HIT_GetGsensorStatus());
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_HITCK_REPORT
** 函数描述:   碰撞检测信号上报
** 参数:       [in]cmd:    命令编码
**             [in]data:   数据指针
**             [in]datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_HITCK_REPORT(INT16U cmd, INT8U *data, INT16U datalen)
{
    #if DEBUG_MMI > 0
    printf_com("<碰撞检测信号上报应答(%d)>\r\n", data[0]);
    #endif
    
    YX_MMI_ListAck(UP_PE_CMD_HITCK_REPORT, _SUCCESS);
}
#endif

static FUNCENTRY_MMI_T s_functionentry[] = {
     DN_PE_ACK_REPORT_SENSOR_STATUS,        HdlMsg_DN_PE_ACK_REPORT_SENSOR_STATUS     // GPIO传感器信号上报
    ,DN_PE_CMD_SET_SENSOR_FILTER,           HdlMsg_DN_PE_CMD_SET_SENSOR_FILTER        // GPIO滤波设置
    ,DN_PE_CMD_SET_SENSOR_PARA,             HdlMsg_DN_PE_CMD_SET_SENSOR_PARA          // GPIO参数设置
       
    ,DN_PE_ACK_REPORT_ODOPULSE,             HdlMsg_DN_PE_ACK_REPORT_ODOPULSE          // 里程脉冲数上报
    ,DN_PE_CMD_SET_ODOPULSE_PARA,           HdlMsg_DN_PE_CMD_SET_ODOPULSE_PARA        // 里程脉冲参数设置
       
    ,DN_PE_CMD_SET_AD_PARA,                 HdlMsg_DN_PE_CMD_SET_AD_PARA              // 设置AD采集参数
    ,DN_PE_CMD_GET_AD,                      HdlMsg_DN_PE_CMD_GET_AD                   // 获取AD
    ,DN_PE_ACK_REPORT_AD,                   HdlMsg_DN_PE_ACK_REPORT_AD                // AD转换结果上报请求
       
    ,DN_PE_ACK_REPORT_KEY,                  HdlMsg_DN_PE_ACK_REPORT_KEY               // 按键上报应答
#if EN_GSENSOR > 0
    ,DN_PE_CMD_HITCK_DMC_START,             HdlMsg_DN_PE_CMD_HITCK_DMC_START          // 启动碰撞检测标定请求
    ,DN_PE_CMD_HITCK_DMC_STOP,              HdlMsg_DN_PE_CMD_HITCK_DMC_STOP           // 停止碰撞检测标定请求
    ,DN_PE_CMD_HITCK_PARA_SET,              HdlMsg_DN_PE_CMD_HITCK_PARA_SET           // 碰撞检测参数设置
    ,DN_PE_ACK_HITCK_REPORT,                HdlMsg_DN_PE_ACK_HITCK_REPORT             // 碰撞检测信号上报
#endif
};

static INT8U s_funnum = sizeof(s_functionentry) / sizeof(s_functionentry[0]);                                             



/*******************************************************************
** 函数名:     ScanTmrProc
** 函数描述:   链路探寻定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void ScanTmrProc(void *pdata)
{
    INT8U i, sendadc;
    INT32U sensor; 
    const INT8U *gsendata;
    
    OS_StartTmr(s_scantmr, PERIOD_SCAN);

    // 防盗功能处理
    GsenserArmingCheckTmr();
    
    if (YX_MMI_IsON()) {        
        sensor = GetSensorStatus();
        if (sensor != s_tcb.sensor) {                                          /* 传感器边沿变化上报 */
            s_tcb.sensor = sensor;
            YX_MMI_SendSensorStatus();
        }
        
        if (s_tcb.gpio_onoff == 0x01 && s_tcb.gpio_period != 0) {              /* 间隔上报传感器状态 */
            if (++s_tcb.ct_gpio >= ((s_tcb.gpio_period + 99) / 100)) {
                s_tcb.ct_gpio = 0;
                YX_MMI_SendSensorStatus();
            }
        }
        
        sendadc = 0;
        for (i = 0; i < ADC_CHN_MAX; i++) {                                     /* 间隔上报AD采样值 */
            if (s_tcb.ad_onoff[i] == 0x01 && s_tcb.ad_period[i] != 0 && s_tcb.ad_pkt[i] != 0) {
                if (++s_tcb.ct_ad[i] >= ((s_tcb.ad_period[i] + 99) / 100)) {
                    s_tcb.ct_ad[i] = 0;
                    sendadc = true;
                    break;
                }
            }
        }
        
        if (sendadc) {
            YX_MEMSET(s_tcb.ct_ad, 0, sizeof(s_tcb.ct_ad));
            YX_MMI_SendAdcValue();
        }

        #if EN_EXT_RTC > 0
        if (++s_tcb.ct_rtc >= 600) {
            s_tcb.ct_rtc = 0;
            YX_MMI_SendRealClock();
        }
        #endif
        
        #if EN_DAL_EXT_RTC > 0
        if (++s_tcb.ct_rtc >= 600) {
            s_tcb.ct_rtc = 0;
            YX_MMI_SendRealClock();
        }
        #endif

        if (s_gsen_report.sw) {
            if (s_gsen_report.period) {
                if (++s_gsen_report.timecnt >= s_gsen_report.period) {
                    s_gsen_report.timecnt = 0;
                    if (DAL_HIT_IsInit() && DAL_HIT_IsInitDelayFinish()) {
                        gsendata = DAL_HIT_GetSrcValue();
                        YX_MMI_ExtProtocol_ReportGsenData(gsendata, 14);
                    }
                }
            }
        } else {
            s_gsen_report.timecnt = 0;
        }
    }
}

#if (EN_GSENSOR > 0) || (EN_6X_SENSOR > 0)
/*******************************************************************
** 函数名:     Callback_Gsensor
** 函数描述:   加速度传感器事件通知处理
** 参数:       [in] event: 事件类型,见 GSENSYX_STREAM_GetStreamBufPtrOR_EVENT_E
** 返回:       无
********************************************************************/
static void Callback_Gsensor(INT8U event)
{
    YX_MMI_SendGsensorInfo(event);
}
#endif

/*****************************************************************************
**  函数名:  YX_MMI_SetGsenReportPara
**  函数描述: 设置六轴上报数据
**  参数:    [in] sw     :
**           [in] period :
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_SetGsenReportPara(BOOLEAN sw, INT16U period)
{
    s_gsen_report.sw     = sw;
    s_gsen_report.period = period;
    return TRUE;
}

/*****************************************************************************
**  函数名:  YX_MMI_SetGsenTrailerCheckPara
**  函数描述: 设置加速度传感器拖车检测参数
**  参数:    [in] sw     : 开关:TRUE开启  FALSE:关闭
**           [in] maxcnt : 最大检测次数
**           [in] maxg   : 最大加速度相对于基准值差值的阈值
**           [in] maxang : 最大角度相对于基准值差值的阈值
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_MMI_SetGsenTrailerCheckPara(BOOLEAN sw, INT8U maxcnt, INT16U maxg, INT16U maxang)
{
    if ((!maxcnt) || (!maxg) || (!maxang)) {
        return FALSE;
    }

    if (sw) {
        s_gsen_arming.sw       = TRUE;
        s_gsen_arming.maxCount = maxcnt;
        s_gsen_arming.maxGdata = maxg;
        s_gsen_arming.maxAdata = maxang;
    } else {
        s_gsen_arming.sw       = FALSE;
    }
    return TRUE;
}

/*******************************************************************
** 函数名:     YX_MMI_InitSensor
** 函数描述:   MMI驱动模块初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitSensor(void)
{
    INT8U i;
    
    YX_MEMSET(&s_tcb, 0, sizeof(s_tcb));
    YX_MEMSET(&s_tcb.key_time, 0xFF, sizeof(s_tcb.key_time));
    YX_MEMSET(&s_gsen_arming, 0x00, sizeof(s_gsen_arming));
    s_gsen_arming.maxCount = MAX_CHECK_TIMES;
    s_gsen_arming.maxGdata = MAX_G_TH;
    s_gsen_arming.maxAdata = MAX_ANG_TH;
    s_gsen_arming.sw       = TRUE;
    
    s_tcb.gpio_onoff  = 0x01;            /* 主动上报开关 */
    s_tcb.gpio_period = 1000;            /* 主动上报时间间隔 */
    
    s_tcb.pulse_onoff  = 0x01;           /* 里程脉冲上报开关 */
    s_tcb.pulse_period = 200;            /* 里程脉冲采集周期 */
    s_tcb.pulse_pkt    = 1;              /* 里程脉冲打包个数 */
    
    
    for (i = 0; i < s_funnum; i++) {
        YX_MMI_Register(s_functionentry[i].cmd, s_functionentry[i].entryproc);
    }
    
    s_scantmr  = OS_CreateTmr(TSK_ID_APP, (void *)0, ScanTmrProc);
    OS_StartTmr(s_scantmr,  PERIOD_SCAN);
    
    #if EN_GSENSOR > 0
    DAL_HIT_RegistEventHandler(Callback_Gsensor);
    #endif

    #if EN_6X_SENSOR > 0
    DAL_HIT_RegistEventHandler(Callback_Gsensor);
    #endif
}

/*******************************************************************
** 函数名:     YX_MMI_SendSensorStatus
** 函数描述:   发送传感器状态
** 参数:       无
** 返回:       成功返回TRUE, 失败返回FALSE
********************************************************************/
BOOLEAN YX_MMI_SendSensorStatus(void)
{
    static BOOLEAN first = FALSE; 
    STREAM_T *wstrm;
    LONGWORD_UNION senstatus;
    
    if (!YX_MMI_IsON()) {
        return false;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    if (first == FALSE) {
        first = TRUE;
        senstatus.ulong = GetSensorStatus();
        senstatus.bytes.byte2 &= 0x7F; 
        YX_WriteLONG_Strm(wstrm, senstatus.ulong);
    } else {
        YX_WriteLONG_Strm(wstrm, GetSensorStatus());
    }
    
    YX_WriteLONG_Strm(wstrm, 0x00);
    YX_WriteLONG_Strm(wstrm, 0x00);
    return YX_MMI_DirSend(UP_PE_CMD_REPORT_SENSOR_STATUS, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
}

/*******************************************************************
** 函数名:     YX_MMI_SendAdcValue
** 函数描述:   发送AD采样值
** 参数:       无
** 返回:       成功返回TRUE, 失败返回FALSE
********************************************************************/
BOOLEAN YX_MMI_SendAdcValue(void)
{
    INT8U i, num;
    INT8U *ptr;
    INT16U advalue;
    STREAM_T *wstrm;
    
    if (!YX_MMI_IsON()) {
        return false;
    }
    
    wstrm = YX_STREAM_GetBufferStream();
    
    ptr = YX_GetStrmPtr(wstrm);
    YX_WriteBYTE_Strm(wstrm, 0);                                               /* 预填通道个数 */
    num = 0;
    for (i = 0; i < ADC_CHN_MAX; i++) {
        if (s_tcb.ad_onoff[i] == 0x01 && s_tcb.ad_period[i] != 0 && s_tcb.ad_pkt[i] != 0) {/* AD开关 */
            num++;
            YX_WriteBYTE_Strm(wstrm, i + 1);                                   /* 通道号 */
            YX_WriteBYTE_Strm(wstrm, 1);                                       /* AD值个数 */
            if(i <= AD_POWER_MAX) {
                advalue = DAL_GPIO_ReadAD_Power(i);
            } else {
                advalue = AC_ADC_GetValue_Send(i);
            }
            YX_WriteHWORD_Strm(wstrm, advalue);                     /* AD值 */
        }
    }
    
    if (num > 0) {
        *ptr = num;
        YX_MMI_DirSend(UP_PE_CMD_REPORT_AD, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
        //YX_MMI_ListSend(UP_PE_CMD_REPORT_AD, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 0, 0, 0);
    }
    return true;
}

/*******************************************************************
** 函数名:     YX_MMI_SendEBcall
** 函数描述:   发送ecall状态
** 参数:       无
** 返回:       成功返回TRUE, 失败返回FALSE
********************************************************************/
BOOLEAN YX_MMI_SendEBcall(INT8U *data, INT32U dataLen)
{
	STREAM_T *wstrm;
	
	if (!YX_MMI_IsON()) {
		return false;
	}
	wstrm = YX_STREAM_GetBufferStream();

	YX_WriteDATA_Strm(wstrm, data, dataLen);
	return YX_MMI_ListSend(UP_PE_CMD_EBCALL_KEY, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 3, 3, 0);
}

/*******************************************************************
** 函数名:     YX_MMI_SendEBcall
** 函数描述:   发送ecall状态
** 参数:       无
** 返回:       成功返回TRUE, 失败返回FALSE
********************************************************************/
BOOLEAN YX_MMI_SendAirbagSta(INT8U *data, INT32U dataLen, BOOLEAN isack)
{
	STREAM_T *wstrm;
	
	if (!YX_MMI_IsON()) {
		return false;
	}
	wstrm = YX_STREAM_GetBufferStream();

	YX_WriteDATA_Strm(wstrm, data, dataLen);
	if (isack) {
		return YX_MMI_ListSend(UP_PE_CMD_AIRBAG_STA_UP, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 3, 3, 0);
	} else {
		return YX_MMI_DirSend(UP_PE_CMD_AIRBAG_STA_UP, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
	}
}

/*******************************************************************
** 函数名:     YX_MMI_SendBeepCtrl
** 函数描述:   蜂鸣器控制请求
** 参数:       无
** 返回:       成功返回TRUE, 失败返回FALSE
********************************************************************/
BOOLEAN YX_MMI_SendBeepCtrl(INT8U *data, INT32U dataLen, BOOLEAN isack)
{
	STREAM_T *wstrm;
	
	if (!YX_MMI_IsON()) {
		return false;
	}
	wstrm = YX_STREAM_GetBufferStream();

	YX_WriteDATA_Strm(wstrm, data, dataLen);
	if (isack) {
		return YX_MMI_ListSend(UP_PE_CMD_BEEP_SOUND, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 3, 3, 0);
	} else {
		return YX_MMI_DirSend(UP_PE_CMD_BEEP_SOUND, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
	}
}

/*******************************************************************
** 函数名:     YX_MMI_SendGsensorInfo
** 函数描述:   发送加速度传感器报警信息
** 参数:       [in] event : 六轴事件，见GSENSOR_EVENT_E
** 返回:       成功返回TRUE, 失败返回FALSE
********************************************************************/
BOOLEAN YX_MMI_SendGsensorInfo(INT8U event)
{
    INT8U result, status;
    STREAM_T *wstrm;

    result = FALSE;
    switch (event) {
        case GSENSOR_EVENT_VALID:        /* 重力加速度传感器正常 */
        case GSENSOR_EVENT_COLLISION:    /* 碰撞报警 */
        case GSENSOR_EVENT_ROLLOVER:     /* 侧翻报警 */
            #if EN_DEBUG > 1
            printf_com("<**** 检测到(0x%x) ****>\r\n",event);
            #endif            
            if (!YX_MMI_IsON()) {
                return false;
            }
            
            wstrm = YX_STREAM_GetBufferStream();
            YX_WriteBYTE_Strm(wstrm, event);
            result = YX_MMI_DirSend(UP_PE_CMD_HITCK_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            if (!result) {
                result = YX_MMI_DirSend(UP_PE_CMD_HITCK_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            }
            break;
            
        case GSENSOR_EVENT_REPORT:       /* 周期上报事件 */
            if (!YX_MMI_IsON()) {
                return false;
            }

            status = DAL_HIT_GetGsensorStatus() & (GSENSOR_EVENT_VALID | GSENSOR_EVENT_COLLISION | GSENSOR_EVENT_ROLLOVER);            
            wstrm = YX_STREAM_GetBufferStream();
            YX_WriteBYTE_Strm(wstrm, status);
            result = YX_MMI_DirSend(UP_PE_CMD_HITCK_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            if (!result) {
                result = YX_MMI_DirSend(UP_PE_CMD_HITCK_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            }            
            break;
            
        case GSENSOR_EVENT_IRQ:         /* 中断脚事件(新增) */
            YX_POWER_MAN_SetEvent(WAKE_EVENT_GSENSOR);
            #if EN_DEBUG > 1
            printf_com("<**** 检测到震动 ****>\r\n");
            #endif
            result = TRUE;
            break;
            
        case GSENSOR_EVENT_TRAILER:      /* 拖车事件 */
            if (!YX_MMI_IsON()) {
                return false;
            }         
            wstrm = YX_STREAM_GetBufferStream();
            YX_WriteBYTE_Strm(wstrm, event);
            result = YX_MMI_DirSend(UP_PE_CMD_HITCK_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            if (!result) {
                result = YX_MMI_DirSend(UP_PE_CMD_HITCK_REPORT, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
            }   
            break;
        default:
            break;
    }
    
    return result;
}

#endif /* end of EN_MMI */

