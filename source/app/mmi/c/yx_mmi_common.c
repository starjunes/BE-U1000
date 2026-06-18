/********************************************************************************
**
** 文件名:     yx_mmi_common.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现基础业务功能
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
#include "dal_gpio_cfg.h"
#include "dal_pulse_drv.h"
#include "yx_debug.h"

#if EN_DAL_EXT_RTC > 0
#include "dal_ext_rtc_drv.h"
#endif

#if EN_MMI > 0
#include "yx_mmi_drv.h"
#include "yx_dtc_drv.h"
#include "yx_dtc_snapshot.h"
#include "yx_ecall.h"
/*
********************************************************************************
* 定义模块配置参数
********************************************************************************
*/
typedef enum {
    STEP_POWEROFF = 0,
    STEP_LOW,
    STEP_HIGH,
    STEP_MAX
} STEP_E;

#define PERIOD_DELAY          _SECOND, 2
#define PERIOD_LOW            _MILTICK, 3

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef enum {
    GPIO_CTL_TYPE_1,
    GPIO_CTL_TYPE_2,  
    GPIO_CTL_TYPE_3,
    GPIO_CTL_TYPE_4, 
    GPIO_CTL_TYPE_5,
    GPIO_CTL_TYPE_6,  
    GPIO_CTL_TYPE_7,
    GPIO_CTL_TYPE_8,  
    GPIO_CTL_TYPE_9,
    GPIO_CTL_TYPE_A, 
    GPIO_CTL_TYPE_B,
    GPIO_CTL_TYPE_C, 
    GPIO_CTL_TYPE_D,
	GPIO_CTL_TYPE_E,
	GPIO_CTL_TYPE_F,	
    GPIO_CTL_TYPE_10,    
    GPIO_CTL_TYPE_11,
    MAX_GPIO_CTL_TYPE, 
} GPIO_CTL_TYPE_PARA;

typedef struct {
    void (*gpio_high)(void);
    void (*gpio_low)(void);
} GPIO_CTL_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/

static void mute_high(void)       {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_MUTE_ON,     TRUE);}
static void mute_low(void)        {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_MUTE_ON,     FALSE);}
static void bl_high(void)           {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_BTN_BL,     TRUE);}
static void bl_low(void)            {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_BTN_BL,      FALSE);}
static void led_red_high(void)    {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_LED_RED,     TRUE);}
static void led_red_low(void)     {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_LED_RED,     FALSE);}
static void led_green_high(void) {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_LED_GREEN,   TRUE);}
static void led_green_low(void)  {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_LED_GREEN,   FALSE);}

static void pa_mute_high(void) {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_PA_MUTE,   TRUE);}
static void pa_mute_low(void)  {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_PA_MUTE,   FALSE);}

static void pa_standby_high(void) {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_PA_STB,   TRUE);}
static void pa_standby_low(void)  {YX_ECALL_IO_CTRL(TRUE, ECALL_IO_PA_STB,   FALSE);}

static const GPIO_CTL_T s_gpio_ctl[MAX_GPIO_CTL_TYPE] = {
    {NULL,                           NULL                         },    /* 手机模块电源控制           */
    {NULL,                           NULL                         },    /* 手机模块开关机控制         */    
    {NULL,                           NULL                         },    /* DB9检定控制1               */
    {NULL,                           NULL                         },    /* DB9检定控制2               */
    {NULL,                           NULL                         },    /* 外围电路省电控制           */

    {mute_high,                      mute_low                     },    /* 外部控制1(静音)            */
    {NULL,                           NULL                         },    /* 外部控制2(12V输出)         */
    {bl_high,                        bl_low                       },    /* 外部控制3(BTN_BL,背光)     */
    {led_red_high,                   led_red_low                  },    /* 外部控制4(LED_RED)         */
    {led_green_high,                 led_green_low                },    /* 外部控制5(LED_GREEN)       */

    {NULL,                           NULL                         },    /* 手机模块2电源控制          */
    {NULL,                           NULL                         },    /* 手机模块2开关机控制        */
    {NULL,                           NULL                         },    /* 新国标终端状态自检信号控制 */
	{pa_mute_high,					 pa_mute_low				  },	/* MUTE+输出   */
	{NULL,							 NULL						  },	/* ECU_WAKE控制 */
	{NULL,					         NULL				          },	/* 报警输出控制（一汽）*/
	{pa_standby_high,				 pa_standby_low				  },	/* 控制功放standby */
};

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
** 函数名:     HdlMsg_DN_PE_CMD_CTL_GPIO
** 函数描述:   控制GPIO输出
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_CTL_GPIO(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U i, num, ctl, type;
    STREAM_T rstrm;
    
    if (cmd != DN_PE_CMD_CTL_GPIO) {
        return;
    }
    
    #if DEBUG_MMI > 0
    printf_com("<收到GPIO控制请求命令:");
    printf_hex(data, datalen);
    printf_com(">\r\n");
    #endif
    
    YX_InitStrm(&rstrm, data, datalen);
    
    num = YX_ReadBYTE_Strm(&rstrm);
    for (i = 0; i < num; i++) {
        type = YX_ReadBYTE_Strm(&rstrm);
        ctl  = YX_ReadBYTE_Strm(&rstrm);

        if ((type == 0) || ((type - 1) >= MAX_GPIO_CTL_TYPE)) {
            SendAck(UP_PE_ACK_CTL_GPIO, PE_NAK_MMI);
            return;
        }

        if (ctl == 0x01) {
            if (s_gpio_ctl[type - 1].gpio_high != NULL) {
                s_gpio_ctl[type - 1].gpio_high();
            }
            
        } else {
            if (s_gpio_ctl[type - 1].gpio_low != NULL) {
                s_gpio_ctl[type - 1].gpio_low();
            }
        }
    }
        
    SendAck(UP_PE_ACK_CTL_GPIO, PE_ACK_MMI);
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_SET_REALCLOCK
** 函数描述:   主机设置实时时钟
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_SET_REALCLOCK(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U result, weekday;
    STREAM_T rstrm;
    SYSTIME_T systime;
    
    if (cmd != DN_PE_CMD_SET_REALCLOCK) {
        return;
    }

    result = FALSE;
    
    #if DEBUG_MMI > 0
    printf_com("<主机设置实时时钟:");
    printf_hex(data, datalen);
    printf_com(">\r\n");
    #endif
    
    YX_InitStrm(&rstrm, data, datalen);
    
    systime.date.year   = YX_ReadBYTE_Strm(&rstrm);
    systime.date.month  = YX_ReadBYTE_Strm(&rstrm);
    systime.date.day    = YX_ReadBYTE_Strm(&rstrm);
    
    systime.time.hour   = YX_ReadBYTE_Strm(&rstrm);
    systime.time.minute = YX_ReadBYTE_Strm(&rstrm);
    systime.time.second = YX_ReadBYTE_Strm(&rstrm);
    
    weekday = YX_ReadBYTE_Strm(&rstrm);
    if (weekday < 1 || weekday > 7) {
        weekday = 1;
    }

    #if EN_EXT_RTC > 0
    result = HAL_RTC_OpenRtcFunction(RTC_CLOCK_LSE);
    if (result) {
        result = HAL_RTC_SetSystime(&systime.date, &systime.time, weekday);
    }
    #endif

    #if EN_DAL_EXT_RTC > 0
    if (DAL_EXTRTC_SetDate(&systime, weekday)) {
        result = TRUE;
    }
    #endif
    
    if (result) {
        SendAck(UP_PE_ACK_SET_REALCLOCK, PE_ACK_MMI);
    } else {
        SendAck(UP_PE_ACK_SET_REALCLOCK, PE_NAK_MMI);
    }
}

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_ACK_REPORT_REALCLOCK
** 函数描述:   上报实时时钟应答
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_ACK_REPORT_REALCLOCK(INT16U cmd, INT8U *data, INT16U datalen)
{
    if (cmd != DN_PE_ACK_REPORT_REALCLOCK) {
        return;
    }

    #if DEBUG_MMI > 0
    printf_com("<上报实时时钟应答>\r\n");
    #endif
    
    YX_MMI_ListAck(UP_PE_CMD_REPORT_REALCLOCK, _SUCCESS);
}

extern void YX_APP_UpdateRTC(INT32U newTime);

/*******************************************************************
** 函数名:     HdlMsg_DN_PE_CMD_READ_REALCLOCK
** 函数描述:   主机读取实时时钟
** 参数:       [in] cmd:    命令编码
**             [in] data:   数据指针
**             [in] datalen:数据长度
** 返回:       无
********************************************************************/
static void HdlMsg_DN_PE_CMD_READ_REALCLOCK(INT16U cmd, INT8U *data, INT16U datalen)
{
    INT8U result, weekday;
    INT32U subsecond;
    STREAM_T *wstrm;
    SYSTIME_T systime;
    rtc_timedate_t time;
    
    if (cmd != DN_PE_CMD_READ_REALCLOCK) {
        return;
    }

    #if DEBUG_MMI > 0
    printf_com("<主机读取实时时钟>\r\n");
    #endif
    
    #if EN_EXT_RTC > 0
    result = HAL_RTC_GetSystime(&systime.date, &systime.time, &weekday, &subsecond);
    if (result) {
        wstrm = YX_STREAM_GetBufferStream();
        YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
        
        YX_WriteBYTE_Strm(wstrm, systime.date.year);
        YX_WriteBYTE_Strm(wstrm, systime.date.month);
        YX_WriteBYTE_Strm(wstrm, systime.date.day);
        
        YX_WriteBYTE_Strm(wstrm, systime.time.hour);
        YX_WriteBYTE_Strm(wstrm, systime.time.minute);
        YX_WriteBYTE_Strm(wstrm, systime.time.second);
        
        YX_WriteBYTE_Strm(wstrm, weekday);
        if (HAL_RTC_BattleIsNormal()) {                                     /* RTC电池是否正常 */
            YX_WriteBYTE_Strm(wstrm, 0x01);
        } else {
            YX_WriteBYTE_Strm(wstrm, 0x02);
        }
        
        YX_MMI_DirSend(UP_PE_ACK_READ_REALCLOCK, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
    } else {
        SendAck(UP_PE_ACK_READ_REALCLOCK, PE_NAK_MMI);
    }
    #endif

    #if EN_DAL_EXT_RTC > 0
    subsecond = subsecond;
    result = DAL_EXTRTC_GetDate(&systime, &weekday);
    if (result) {
        time.year    = systime.date.year + 2000;
        time.month   = systime.date.month;
        time.day     = systime.date.day;
        time.hour    = systime.time.hour;
        time.minutes = systime.time.minute;
        time.seconds = systime.time.second;
        
        subsecond = 0;
        DAL_EXTRTC_ConvertTimeDateToSeconds(&time, &subsecond);
        if (subsecond >= 28800) {
            subsecond -= 28800;    // 北京时间比格林威治时间大8小时
        }           
        YX_DTC_SNAPSHOT_UpdateSysTimeData(subsecond);
        
        YX_APP_UpdateRTC(subsecond);
        wstrm = YX_STREAM_GetBufferStream();
        YX_WriteBYTE_Strm(wstrm, PE_ACK_MMI);
        
        YX_WriteBYTE_Strm(wstrm, systime.date.year);
        YX_WriteBYTE_Strm(wstrm, systime.date.month);
        YX_WriteBYTE_Strm(wstrm, systime.date.day);
        
        YX_WriteBYTE_Strm(wstrm, systime.time.hour);
        YX_WriteBYTE_Strm(wstrm, systime.time.minute);
        YX_WriteBYTE_Strm(wstrm, systime.time.second);
        
        YX_WriteBYTE_Strm(wstrm, weekday);
        if (DAL_EXTRTC_IsInit()) {                                     /* RTC电池是否正常 */
            YX_WriteBYTE_Strm(wstrm, 0x01);
        } else {
            YX_WriteBYTE_Strm(wstrm, 0x02);
        }
        
        YX_MMI_DirSend(UP_PE_ACK_READ_REALCLOCK, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
    } else {
        SendAck(UP_PE_ACK_READ_REALCLOCK, PE_NAK_MMI);
    }
    #endif 
}
static FUNCENTRY_MMI_T s_functionentry[] = {
                      {DN_PE_CMD_CTL_GPIO,                 HdlMsg_DN_PE_CMD_CTL_GPIO},          /* 主机控制GPIO输出 */
                      {DN_PE_CMD_SET_REALCLOCK,            HdlMsg_DN_PE_CMD_SET_REALCLOCK},     /* 主机设置实时时钟 */
                      {DN_PE_ACK_REPORT_REALCLOCK,         HdlMsg_DN_PE_ACK_REPORT_REALCLOCK},  /* 上报实时时钟应答 */
                      {DN_PE_CMD_READ_REALCLOCK,           HdlMsg_DN_PE_CMD_READ_REALCLOCK},    /* 主机读取实时时钟 */
};
                                         
static INT8U s_funnum = sizeof(s_functionentry)/sizeof(s_functionentry[0]);



/*******************************************************************
** 函数名:     YX_MMI_InitCommon
** 函数描述:   功能初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitCommon(void)
{
    INT8U i;

    for (i = 0; i < s_funnum; i++) {
        YX_MMI_Register(s_functionentry[i].cmd, s_functionentry[i].entryproc);
    }
}

#if EN_EXT_RTC > 0
/***************************************************************
** 函数名:    YX_MMI_SendRealClock
** 功能描述:  上报实时时钟
** 参数:  	  无
** 返回值:    成功返回TRUE,失败返回FALSE
***************************************************************/
BOOLEAN YX_MMI_SendRealClock(void)
{
    INT8U result, weekday;
    INT32U subsecond;
    STREAM_T *wstrm;
    SYSTIME_T systime;
    
    if (!YX_MMI_IsON()) {
        return false;
    }
    
    result = HAL_RTC_GetSystime(&systime.date, &systime.time, &weekday, &subsecond);
    if (result) {
        wstrm = YX_STREAM_GetBufferStream();
        
        YX_WriteBYTE_Strm(wstrm, systime.date.year);
        YX_WriteBYTE_Strm(wstrm, systime.date.month);
        YX_WriteBYTE_Strm(wstrm, systime.date.day);
    
        YX_WriteBYTE_Strm(wstrm, systime.time.hour);
        YX_WriteBYTE_Strm(wstrm, systime.time.minute);
        YX_WriteBYTE_Strm(wstrm, systime.time.second);
    
        YX_WriteBYTE_Strm(wstrm, weekday);
        if (HAL_RTC_BattleIsNormal()) {                                     /* RTC电池是否正常 */
            YX_WriteBYTE_Strm(wstrm, 0x01);
        } else {
            YX_WriteBYTE_Strm(wstrm, 0x02);
        }
        
        YX_MMI_ListAck(UP_PE_CMD_REPORT_REALCLOCK, _SUCCESS);
        result = YX_MMI_DirSend(UP_PE_CMD_REPORT_REALCLOCK, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));
    }
    return result;
}
#endif

#if EN_DAL_EXT_RTC > 0
/***************************************************************
** 函数名:    YX_MMI_SendRealClock
** 功能描述:  上报实时时钟
** 参数:  	  无
** 返回值:    成功返回TRUE,失败返回FALSE
***************************************************************/
BOOLEAN YX_MMI_SendRealClock(void)
{
    INT8U result, weekday;
    INT32U subsecond;
    STREAM_T *wstrm;
    SYSTIME_T systime;
    rtc_timedate_t time;
    
    if (!YX_MMI_IsON()) {
        return false;
    }
    
    subsecond = subsecond;
    result = DAL_EXTRTC_GetDate(&systime, &weekday);

    if (result) {
        wstrm = YX_STREAM_GetBufferStream();
        
        YX_WriteBYTE_Strm(wstrm, systime.date.year);
        YX_WriteBYTE_Strm(wstrm, systime.date.month);
        YX_WriteBYTE_Strm(wstrm, systime.date.day);
    
        YX_WriteBYTE_Strm(wstrm, systime.time.hour);
        YX_WriteBYTE_Strm(wstrm, systime.time.minute);
        YX_WriteBYTE_Strm(wstrm, systime.time.second);
    
        YX_WriteBYTE_Strm(wstrm, weekday);
        if (DAL_EXTRTC_IsInit()) {                                     /* RTC电池是否正常 */
            YX_WriteBYTE_Strm(wstrm, 0x01);
        } else {
            YX_WriteBYTE_Strm(wstrm, 0x02);
        }
        
        YX_MMI_ListAck(UP_PE_CMD_REPORT_REALCLOCK, _SUCCESS);
        result = YX_MMI_DirSend(UP_PE_CMD_REPORT_REALCLOCK, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm));

        // 更新快照时间
        time.year    = systime.date.year + 2000;
        time.month   = systime.date.month;
        time.day     = systime.date.day;
        time.hour    = systime.time.hour;
        time.minutes = systime.time.minute;
        time.seconds = systime.time.second;
        subsecond = 0;
        DAL_EXTRTC_ConvertTimeDateToSeconds(&time, &subsecond);
        if (subsecond >= 28800) {
            subsecond -= 28800;    // 北京时间比格林威治时间大8小时
        }        
        YX_DTC_SNAPSHOT_UpdateSysTimeData(subsecond);
        YX_APP_UpdateRTC(subsecond);
    }

    if (result == TRUE) {
        return 0x01; 
    }
    return 0x02;
}
#endif

/***************************************************************
** 函数名:    YX_MMI_QueryCommonPara
** 功能描述:  发送查询通用参数
** 参数:  	  [in] type: 参数类型, 见 PARA_E
**        	  [in] fp:   查询结果回调函数
** 返回值:    成功返回TRUE,失败返回FALSE
***************************************************************/
BOOLEAN YX_MMI_QueryCommonPara(INT8U type, void(*fp)(INT8U result))
{
    STREAM_T *wstrm;
    
    if (!YX_MMI_IsON()) {
        return false;
    }
        
    wstrm = YX_STREAM_GetBufferStream();
    YX_WriteBYTE_Strm(wstrm, 0x01);                                        /* 参数个数 */
    YX_WriteBYTE_Strm(wstrm, type);
    return YX_MMI_ListSend(UP_PE_CMD_SLAVE_GET_PARA, YX_GetStrmStartPtr(wstrm), YX_GetStrmLen(wstrm), 3, 3, fp);
}

#endif


