/******************************************************************************
**
** 文件名   : yx_power_man.c
** 版权所有 : (c) 2005-2022 厦门雅迅网络股份有限公司
** 文件描述 : 整机电源管理
** 创建人   : cym  ,  2022年2月6日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2022 /2/6  | cym     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"
#include "yx_power_man.h"
#include "yx_bat_man.h"
#include "yx_mmi_power.h"
#include "dal_gpio_cfg.h"
#include "dal_input_drv.h"
#include "yx_mmi_com.h"
#include "yx_mmi_drv.h"
#include "hal_can_drv.h"
#include "ac_exti_drv.h"
#include "hal_lowpower_drv.h"
#include "yx_bat_man.h"
#include "yx_mmi_drv.h"
#include "yx_ecall.h"
#include "yx_bluetooth.h"
#include "yx_can_drv.h"
#include "ac_uart_drv.h"
#include "yx_nm_man.h"
#include "port_nm.h"
#include "hal_wdg_drv.h"
#include "dal_ext_rtc_drv.h"
#include "dal_gsen_drv.h"
#include "yx_bluetooth.h"
#include "dal_pulse_drv.h"
#include "ac_i2c_drv.h"
#include "dal_pp_drv.h"
#include "hal_hit_drv.h"
/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/

/* 满足待机条件后，延时1分钟进入待机 */
#define PRE_STANBY_DELAY        60
#define WORK_DELAY              60//10
#define WAIT_GSM_STANBY_TIMEOUT 120

/* 唤醒后，判断唤醒源维持一段时间，
   该时间内没有收到有效唤醒源，则重新进入休眠 
*/
#define MAX_WAKEUP_DELAY        300               // 3秒

/* can唤醒通道 */
#define CAN_WAKEUP_CH           CAN_COM_0
#define DEBUG_POWER 0

/* 唤醒脚 */
#define PIN_KL15                GPIO_PIN_D16                
#define PIN_GSMWK               GPIO_PIN_A17
#define PIN_GSENSER             GPIO_PIN_D2
#define PIN_BLE                 GPIO_PIN_C2
#define PIN_CAN0WK              GPIO_PIN_E13
#define PIN_CAN1WK              GPIO_PIN_A11
#define PIN_CAN2WK              GPIO_PIN_A11
#define PIN_CAN3WK              GPIO_PIN_A11
#define PIN_CAN1_2_3WK          GPIO_PIN_A11
#define PIN_RTCWK               GPIO_PIN_E8
#define PIN_USB_DET             GPIO_PIN_B3

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/

/* MCU工作状态机 */
typedef enum {
    PWRMAN_STEP_INIT,             // 初始化
    PWRMAN_STEP_WAKEUP,           // 唤醒    
    PWRMAN_STEP_WORK,             // 工作
    PWRMAN_STEP_PRESTANDBY,       // 预待机    
    PWRMAN_STEP_STANDBY,          // 待机
    PWRMAN_STEP_SLEEP,            // 休眠
    PWRMAN_STEP_LOWPWR,           // 低功耗模式
    PWRMAN_STEP_LOWPWR_1,         // 低功耗阶段1，六轴低功耗设置
    PWRMAN_STEP_LOWPWR_2,         // 低功耗阶段2，RTC闹钟设置
    PWRMAN_STEP_LOWPWR_3,         // 低功耗阶段3，关闭外设，MCU进入低功耗
    PWRMAN_STEP_MAX
} PWRMAN_STEP_E;

/* 电源管理结构 */
typedef struct {
    PWRMAN_STEP_E step;             // 见PWRMAN_STEP_E
    MCU_MODE_E    mcu_mode;         // mcu模式,见MCU_MODE_E
    GSM_MODE_E    gsm_mode;         // gsm模式,见GSM_MODE_E
    WAKE_EVENT_E  wakeup_src;       // 见WAKEUP_EVENT_E
    INT16U        work_delay;       // 延时
    INT16U        work_delay2;      // 延时2
    INT16U        pre_stanby_delay; // 预备待机延迟
    INT16U        wait_gsm_timeout; // 等待gsm待机模式超时
} POWER_MAN_T;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_mp_tmr, s_mp2_tmr;
static POWER_MAN_T s_pwrman;
static INT16U s_wakeup_delay;
/* 从哪种模式唤醒，TRUE:表示从休眠模式唤醒、FALSE:表示从待机模式唤醒 */
static BOOLEAN s_wakeup_from_mode;
/* 从低功耗唤醒在终端中不关闭中断 */
static BOOLEAN s_can0_wake_from_low_pwr = FALSE;
static BOOLEAN s_is_fast_enter_standby = FALSE;
WAKEUP_MPU_T s_wakeup_mpu;
extern BOOLEAN debug_printf_2_mpu(const char * fmt, ...);

/*
********************************************************************************
* 定义本地接口
********************************************************************************
*/
/*****************************************************************************
**  函数名   : WakeupSrcKl15
**  函数描述 : 中断回调
**  参数     : 无
**  返回     : 无
*****************************************************************************/    
extern INT8U acc_wkup;
__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcKl15(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVENT_KL15;  
    acc_wkup = true;    
}
__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcGsmwk(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVENT_GSM;        
	acc_wkup = true;    
}

__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcBle(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVENT_BLE;          
    acc_wkup = true;     
}
__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcCan0Wake(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVENT_CAN;   	
    acc_wkup = true;    
    if (!s_can0_wake_from_low_pwr) {
        //改DAL_GPIO_PullupCanStb();
        AC_EXTI_CloseExtiFunction(PIN_CAN0WK);
        #if EN_CAN_LISTEN == 0
        YX_CAN_ReBaud_Set(CAN_COM_0);
        #else
        YX_CAN_ReBaud_Set_InListenMode(CAN_COM_0);
        #endif
    }
}
__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcUSB(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVEN_USB;    
    acc_wkup = true; 
}

#if EN_RTC_WAKE > 0
__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcRTC(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVENT_RTC; 
    acc_wkup = true; 
}
#endif

__attribute__ ((section ("IRQ_HANDLE"))) static void WakeupSrcGsen(void)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= WAKE_EVENT_GSENSOR; 
    acc_wkup = true; 
}

/*****************************************************************************
**  函数名  :  SetRtcAlarm
**  函数描述: 设置RTC闹钟唤醒
**  参数:     [in] onoff : TRUE:打开闹钟 FALSE:关闭闹钟 
**           [in] add_sec : 闹钟时间(单位秒)
**  返回:    无
*****************************************************************************/
static void SetRtcAlarm()
{
    #if EN_RTC_WAKE > 0
    #if EN_DAL_EXT_RTC > 0
    INT8U weekday;
    INT32U subsecond;
    SYSTIME_T systime,alarmtime;
    WAKEUP_MPU_T wakeup_mpu;

    if (!DAL_EXTRTC_GetDate(&systime, &weekday)){
        #if DEBUG_POWER > 0
        printf_com("<读取时间失败>\r\n");
            #endif
        return;
    }else{
        #if DEBUG_POWER > 0
        printf_com("<(%d-%d-%d, %d:%d:%d)>\r\n",2000+systime.date.year, systime.date.month, systime.date.day, systime.time.hour, systime.time.minute, systime.time.second);
            #endif
    }
    DAL_PP_ReadParaByID(PP_ID_WAKEUP_MPU, (INT8U *)&wakeup_mpu, sizeof(wakeup_mpu));
    alarmtime = systime;
    YX_SysTimeAddSeconds(&alarmtime, s_wakeup_mpu.time);
        
    debug_printf_2_mpu("<set rtc wake time:%ds stamp:%ds\r\n",alarmtime, wakeup_mpu.time);

    if(DAL_EXTRTC_SetAlarmIrq(TRUE,alarmtime)){
        #if DEBUG_POWER > 0
        printf_com("<设置闹钟成功>\r\n");
        printf_com("<(%d-%d-%d, %d:%d:%d)>\r\n",2000+alarmtime.date.year, alarmtime.date.month, alarmtime.date.day, alarmtime.time.hour, alarmtime.time.minute, alarmtime.time.second);
        #endif
    }else{
        #if DEBUG_POWER > 0
        printf_com("<设置闹钟失败>\r\n");
        #endif
    }
    #endif
    #endif
}

/*****************************************************************************
**  函数名   : WakeUpSrcConfig
**  函数描述 : 唤醒源设置 
**  参数     : [in] sw : TRUE:打开唤醒功能 FALSE:关闭唤醒功能
**  返回     : 无
*****************************************************************************/
static void WakeUpSrcConfig(BOOLEAN sw)
{
    if (sw) {
        AC_EXTI_OpenExtiFunction(PIN_KL15,    EXTI_TRIG_FALL, WakeupSrcKl15);
        if (!s_is_fast_enter_standby) {
            AC_EXTI_OpenExtiFunction(PIN_CAN0WK,  EXTI_TRIG_FALL, WakeupSrcCan0Wake);
        }
        AC_EXTI_OpenExtiFunction(PIN_GSMWK,   EXTI_TRIG_FALL, WakeupSrcGsmwk);//EXTI_TRIG_RAIS
        AC_EXTI_OpenExtiFunction(PIN_BLE,     EXTI_TRIG_RAIS, WakeupSrcBle);
        if (s_pwrman.mcu_mode != MCU_MODE_SLEEP) {
            // 休眠模式不被usb唤醒
            AC_EXTI_OpenExtiFunction(PIN_USB_DET, EXTI_TRIG_FALL, WakeupSrcUSB);
            #if EN_RTC_WAKE > 0
            AC_EXTI_OpenExtiFunction(PIN_RTCWK,   EXTI_TRIG_FALL, WakeupSrcRTC);
            #endif
        }
        AC_EXTI_OpenExtiFunction(PIN_GSENSER, EXTI_TRIG_FALL, WakeupSrcGsen);
    } else {
        AC_EXTI_CloseExtiFunction(PIN_KL15);
        AC_EXTI_CloseExtiFunction(PIN_CAN0WK);
        AC_EXTI_CloseExtiFunction(PIN_GSMWK);
        AC_EXTI_CloseExtiFunction(PIN_BLE);
        AC_EXTI_CloseExtiFunction(PIN_USB_DET);
        #if EN_RTC_WAKE > 0
        AC_EXTI_CloseExtiFunction(PIN_RTCWK);
        #endif
        AC_EXTI_CloseExtiFunction(PIN_GSENSER);
    }
}

/*****************************************************************************
**  函数名   : EnterLowPwrHdl
**  函数描述 : 进入休眠、待机模式外设设置
**  参数     : 无
**  返回     : 无
*****************************************************************************/
static void EnterLowPwrHdl(void)
{        
    #if EN_RTC_WAKE > 1
    static BOOLEAN isSetDate = FALSE; 
    #endif

    YX_BT_MMI_Sleep();
    YX_BT_LinCtrl(FALSE);
    #if 1
    #if 1//EN_GSENSOR_LOWPWR > 0
    /* 设置六轴低功耗 */
    HAL_HIT_LowPowerEn(TRUE);
    #endif
    #endif

    /* 关闭硬件看门狗 */
    //DAL_GPIO_WcdDisable();
    //设置定时唤醒
    SetRtcAlarm();
    OS_DelayMs(100); 
    /* 关闭通讯链路 */
    YX_MMI_Sleep();
    /* 关闭can */
    YX_CAN_Close(CAN_COM_0);
    YX_CAN_Close(CAN_COM_1);
    YX_CAN_Close(CAN_COM_2);
    /* 关闭串口 */
    AC_UART_Pause(UART_COM_0, 0, 0);
    AC_UART_Pause(UART_COM_1, 0, 0);
    AC_UART_Pause(UART_COM_2, 0, 0);

    //AC_I2C_CloseCom(I2C_COM_2);

    if (s_pwrman.mcu_mode == MCU_MODE_SLEEP) {
        /* 休眠模式需要关闭GSM电源 */
        YX_MMI_PullDown();
        s_wakeup_from_mode = TRUE;
    } else {       
        s_wakeup_from_mode = FALSE;
        #if EN_RTC_WAKE > 1
        #if 0    // 测试用
        SYSTIME_T tm;
        if (!isSetDate) {
            isSetDate = TRUE;
            
            tm.date.year = 22;
            tm.date.month = 10;
            tm.date.day = 6;
            tm.time.hour   = 17;
            tm.time.minute = 13;
            tm.time.second = 50;
            DAL_EXTRTC_SetDate(&tm, 1); 
        }
        #endif
        // 打开RTC唤醒(7天唤醒)
        #endif
    }

    /* 备用电池相关休眠设置 */
    //YX_BAT_SleepCtrl(TRUE);
    /* 关闭ECALL相关功能 */
    //YX_ECALL_EnterSleepOrWork(FALSE);

    /* GPIO */
    if (s_pwrman.mcu_mode == MCU_MODE_SLEEP) {
    	DAL_GPIO_LowerPowerSleep(TRUE, TRUE);
    } else {
    	DAL_GPIO_LowerPowerSleep(TRUE, FALSE);
    }    
    
    /* ADC */
    AC_ADC_Close();
    
    /* 清除唤醒源 */
    s_pwrman.wakeup_src = WAKE_EVENT_NONE;
    /* 打开中断，作为唤醒源 */
    WakeUpSrcConfig(TRUE);    
    /* 复位网管报文接收状态 */
    YX_NM_ResetRxPacketStatus();
    /* 关闭软件看门狗 */
    //HAL_WDG_Disable();

    s_can0_wake_from_low_pwr = TRUE;
}
static void GDelay(INT16U dl)
{
    volatile INT16U delay_cnt, delay;
    for (delay_cnt = 0; delay_cnt < dl; delay_cnt++) {
        for (delay = 0; delay < 0x01; delay++);
    }
}
static void GDelay_Ms(INT16U dl)
{
	INT16U i;
	for (i = 0; i < 1000; i++) {
		GDelay(dl);
	}
}
/*****************************************************************************
**  函数名:  ExitLowPwrHdl
**  函数描述: 退出休眠设置
**  参数:    无
**  返回:    无
*****************************************************************************/
static void ExitLowPwrHdl(void)
{
    /* 使能软件看门狗 */
    //HAL_WDG_Enable();   

    /* GPIO */
	DAL_GPIO_LowerPowerSleep(FALSE, FALSE);

    /* 唤醒后关闭中断 */
    WakeUpSrcConfig(FALSE);
    /* 打开can */
    YX_CAN_ReBaud_Set(CAN_COM_0);
    /* 打开串口 */
    AC_UART_Restart(UART_COM_0); 
    AC_UART_Restart(UART_COM_1);
    AC_UART_Restart(UART_COM_2);    
    /* 使能硬件看门狗 */
    //DAL_GPIO_WcdEnable();

    //GDelay_Ms(300);
    
    #if 1//EN_GSENSOR_LOWPWR > 0
    /* 六轴退出低功耗 */
    HAL_HIT_LowPowerEn(FALSE);
    #endif
    
    ADC_StartConvert();
    DAL_PULSE_InitDrv(); 
    
    YX_BT_MMI_Wakeup();
    YX_BT_LinCtrl(TRUE);
}

/*****************************************************************************
**  函数名:  WakeupExtDeviceHdl
**  函数描述: 进入休眠、待机模式外设设置
**  参数:    [in] mode : TRUE:从休眠模式唤醒; FALSE:从待机模式唤醒
**  返回:    无
*****************************************************************************/
static void WakeupExtDeviceHdl(BOOLEAN mode)
{
    /* 备电低功耗设置 */
    //YX_BAT_SleepCtrl(FALSE);
    
    if (mode) {
        YX_MMI_PullUp();
    } else {
        YX_MMI_Wake();
    }
    /* 打开通讯链路 */
    YX_MMI_Wakeup();
}

/*****************************************************************************
**  函数名:  ExtDevPwrInit
**  函数描述: 外设电源初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
static void ExtDevPwrInit(void)
{
    DAL_GPIO_Pullup3V3_EXT();
    DAL_GPIO_PullupCtr5411();
    DAL_GPIO_PullupMICPower();
    DAL_GPIO_PullupMutePA_Ctrl();
    DAL_GPIO_PulldownPA_Stb();
    DAL_GPIO_PulldownSPK_Ctrl();
    /* 打开GSM模块 */
    YX_MMI_PullUp();
    /* 打开链路请求 */
    YX_MMI_Wakeup();
}

/*****************************************************************************
**  函数名   : IsCanBusSleep
**  函数描述 : can总线是否休眠
**  参数     : [in] com : can通道
**  返回     : FALSE:can总线未休眠 TRUE:can总线休眠
*****************************************************************************/
static BOOLEAN IsCanBusSleep(INT8U com)
{
    return YX_NM_SleepStatus();
}

/*****************************************************************************
**  函数名   : IsRecvCanOsekPack
**  函数描述 : 是否收到Osek网络管理报文
**  参数     : [in] com : can通道
**  返回     : FALSE:未收到 TRUE:收到
*****************************************************************************/
static BOOLEAN IsRecvCanOsekPack(INT8U com)
{
    return YX_NM_IsRxNmPacket();
}

/*****************************************************************************
**  函数名   : IsStanbyOrSleepCondition
**  函数描述 : 是否满足待机/休眠条件(ACC、can休眠、快充/慢充)
**  参数     : 无
**  返回     : TRUE:满足待机条件 FALSE:不满足待机条件
*****************************************************************************/
static BOOLEAN IsStanbyOrSleepCondition(void)
{
    if (DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
        return FALSE;
    }
    
    if (DAL_INPUT_ReadInstantStatus(IPT_USBDET)) {
        return FALSE;
    }

    if (DAL_INPUT_ReadInstantStatus(IPT_BTWAKE)) {
        //return FALSE;
    }
    
    if (!IsCanBusSleep(CAN_WAKEUP_CH)) {
        return FALSE;
    }
    
    #if EN_QC_MC > 0
    if (DAL_INPUT_ReadFilterStatus(IPT_SCW)) {
        return FALSE;
    }
    if (DAL_INPUT_ReadFilterStatus(IPT_QCW)) {
        return FALSE;
    }    
    #endif
    return TRUE;
}

/*****************************************************************************
**  函数名   : PmGetWakeupCondition
**  函数描述 : 获取待机条件
**  参数     : 无
**  返回     : 待机条件
*****************************************************************************/
static INT8U PmWakeupCondition(void)
{
    INT8U condition = 0x00;

    if (DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
        condition |= 0x01;
    }
    
    if (DAL_INPUT_ReadInstantStatus(IPT_USBDET)) {
        condition |= 0x02;
    }
    
    if (!IsCanBusSleep(CAN_WAKEUP_CH)) {
        condition |= 0x04;
    }

    if (!YX_BT_IsDelaySleep()) {
        condition |= 0x08;
    }

    if (DAL_INPUT_ReadInstantStatus(IPT_BTWAKE)) {
        //condition |= 0x10;
    }

    #if EN_QC_MC > 0
    if (DAL_INPUT_ReadFilterStatus(IPT_SCW)) {
        condition |= 0x20;
    }
    if (DAL_INPUT_ReadFilterStatus(IPT_QCW)) {
        condition |= 0x40;
    }    
    #endif
    return condition;
}

/*****************************************************************************
**  函数名   : GetGsmMode
**  函数描述 : 获取GSM模式
**  参数     : 无
**  返回     : 见GSM_MODE_E
*****************************************************************************/
static GSM_MODE_E GetGsmMode(void)
{
    return s_pwrman.gsm_mode;
}

/*****************************************************************************
**  函数名   : GetGsmLinkStatus
**  函数描述 : 获取GSM连接状态
**  参数     : 无
**  返回     : TRUE:已连接 FALSE:未连接
*****************************************************************************/
static BOOLEAN GetGsmLinkStatus(void)
{
    return YX_MMI_IsON();
}

/*****************************************************************************
**  函数名:  GetNoCanWakeSrcStatus
**  函数描述: 获取非can唤醒源状态
**  参数:    无
**  返回:    FALSE:未获取到唤醒源 TRUE:获取到唤醒源
*****************************************************************************/
static BOOLEAN GetNoCanWakeSrcStatus(void)
{
    if ((s_pwrman.wakeup_src & (WAKE_EVENT_KL15 | WAKE_EVENT_GSM | WAKE_EVENT_BLE | WAKE_EVENT_GSENSOR | WAKE_EVENT_RTC | WAKE_EVENT_QC | WAKE_EVENT_MC | WAKE_EVEN_USB)) ||
        DAL_INPUT_ReadFilterStatus(IPT_ACC)){
        return TRUE;
    }
    return FALSE;
}


/*****************************************************************************
**  函数名:  IsWakeNm
**  函数描述: 是否需要唤醒网络管理功能
**  参数:    无
**  返回:    FALSE:不需要唤醒网络管理功能  TRUE:需要唤醒网络管理
*****************************************************************************/
static BOOLEAN IsWakeNm(void)
{

    if (((s_pwrman.wakeup_src & WAKE_EVENT_CAN) && (IsRecvCanOsekPack(CAN_WAKEUP_CH))) ||
         (s_pwrman.wakeup_src & (WAKE_EVENT_KL15 /* | WAKE_EVENT_BLE */ | WAKE_EVENT_GSENSOR | WAKE_EVENT_QC | WAKE_EVENT_MC | WAKE_EVEN_USB)) ||
         (DAL_INPUT_ReadFilterStatus(IPT_ACC))) {
        return TRUE;
    }
    
    return FALSE;
}


/*****************************************************************************
**  函数名   : McuEnterLowpwr
**  函数描述 : MCU进入低功耗
**  参数     : 无
**  返回     : 无
*****************************************************************************/
static void McuEnterLowpwr(void)
{
    HAL_LowPower_Hdl(LOWPOWER_TYPE_STANDBY);
}

/*****************************************************************************
**  函数名   : EnterWork
**  函数描述 : 进入状态机设置
**  参数     : 无
**  返回     : 无
*****************************************************************************/
static void EnterWork(void)
{
    s_pwrman.step = PWRMAN_STEP_WORK;
    s_pwrman.work_delay = 0;
    s_pwrman.work_delay2 = 0;
    OS_StartTmr(s_mp_tmr, _TICK, 1);
}

static void EnterStanby(void)
{
    s_pwrman.step = PWRMAN_STEP_STANDBY;
    s_pwrman.wait_gsm_timeout = 0;
    OS_StartTmr(s_mp_tmr, _TICK, 1);
}

static void EnterSleep(void)
{
    s_pwrman.step = PWRMAN_STEP_SLEEP;
    OS_StartTmr(s_mp_tmr, _TICK, 1);
}

#if 0
static void EnterPreStanby(void)
{
    s_pwrman.step = PWRMAN_STEP_PRESTANDBY;
    s_pwrman.pre_stanby_delay = 0;
    OS_StartTmr(s_mp_tmr, _TICK, 1);
}
#endif

static void EnterLowPwr(void)
{
    s_pwrman.step = PWRMAN_STEP_LOWPWR;
    OS_StartTmr(s_mp_tmr, _SECOND, 1);
}

static void EnterLowPwr_1(void)
{
    s_pwrman.step = PWRMAN_STEP_LOWPWR_1;
    OS_StartTmr(s_mp_tmr, _TICK, 1);
}

static void EnterLowPwr_2(void)
{
    s_pwrman.step = PWRMAN_STEP_LOWPWR_2;
    OS_StartTmr(s_mp_tmr, _TICK, 5);
}

static void EnterLowPwr_3(void)
{
    s_pwrman.step = PWRMAN_STEP_LOWPWR_3;
    OS_StartTmr(s_mp_tmr, _TICK, 5);
}

static void EnterWakeUp(void)
{
    s_wakeup_delay = 0;
    s_pwrman.step = PWRMAN_STEP_WAKEUP;
    OS_StartTmr(s_mp_tmr, _TICK, 1);
} 

/*****************************************************************************
**  函数名:  UpdateMcuStatus
**  函数描述: 更新状态，并上报MCU状态给主机
**  参数:    [in] new_mode :
**  返回:    无
*****************************************************************************/
static void UpdateMcuStatus(MCU_MODE_E new_mode)
{
    static MCU_MODE_E pre_mode = MCU_MODE_NONE;
    s_pwrman.mcu_mode = new_mode;
    if (pre_mode != new_mode) {
        pre_mode = new_mode;
        /* 状态变化，上报给主机 */
        YX_MMI_ExtProtocol_SendMcuStatus(0x01, new_mode);
    }
}

/*****************************************************************************
**  函数名:  PmStepInit
**  函数描述: 初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
static void PmStepInit(void)
{
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepInit ****>\r\n");
    #endif

    ExtDevPwrInit();
    
    //默认GSM无效
    s_pwrman.gsm_mode = GSM_MODE_NONE;

    //进入工作模式
    EnterWork();
}

static void PmStepWakeup(void)
{
    BOOLEAN is_wake = FALSE;
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepWakeup(0x%x) ****>\r\n",s_pwrman.wakeup_src);
    #endif

    OS_StartTmr(s_mp_tmr, _TICK, 1);
    
    if (GetNoCanWakeSrcStatus()) {
        #if DEBUG_PWR > 0
        printf_com("<**** PmStepWakeup(非can唤醒) ****>\r\n");
        #endif             
        is_wake = TRUE;
    } else if (s_pwrman.wakeup_src & WAKE_EVENT_CAN) {
        if (IsRecvCanOsekPack(CAN_WAKEUP_CH)) {
            #if DEBUG_PWR > 0
            printf_com("<**** PmStepWakeup(网管唤醒) ****>\r\n");
            #endif            
            is_wake = TRUE;
        }
    } 

    if (is_wake) {
        /* 根据唤醒源判断是否唤醒网络管理 */
        if (IsWakeNm()) {
            #if DEBUG_PWR > 0
            printf_com("<**** PmStepWakeup(主动唤醒nm) ****>\r\n");
            #endif         
            PORT_Nm_RequesNetwork();
        }        
        if (s_wakeup_from_mode) {
            WakeupExtDeviceHdl(TRUE);
        } else {
            WakeupExtDeviceHdl(FALSE);
        }

        /* 打开ECALL相关功能 */
        //YX_ECALL_EnterSleepOrWork(TRUE);        
        /* 进入工作模式 */
        EnterWork();
        //默认GSM无效
        s_pwrman.gsm_mode = GSM_MODE_NONE;
        return;
    }

    /* 超过3秒未收到唤醒信号,重新进入休眠 */
    if (++s_wakeup_delay >= MAX_WAKEUP_DELAY) {
        s_wakeup_delay = 0;
        EnterLowPwr();
    }
}

static void PmStepPreStanby(void)
{
    #if 0
    GSM_MODE_E gsm_mode;
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepPreStanby ****>\r\n");
    #endif  

    UpdateMcuStatus(MCU_MODE_PRESTANBY);
    
    if (DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
        EnterWork();
    } else {
        OS_StartTmr(s_mp_tmr, _SECOND, 1);
        /* 判断是否满足待机条件 */
        if ((!IsStanbyOrSleepCondition()) || (!YX_BT_IsDelaySleep())) {
            s_pwrman.pre_stanby_delay = 0;
        } else {
            /* 满足待机条件维持1分钟 */ 
            if (++s_pwrman.pre_stanby_delay >= PRE_STANBY_DELAY) {
                s_pwrman.pre_stanby_delay = 0;
                /* 判断与GSM是否通讯上 */
                if (GetGsmLinkStatus()) {
                    gsm_mode = GetGsmMode();
                    if (gsm_mode == GSM_MODE_PRESTANBY) {
                        EnterStanby();
                    } else if (gsm_mode == GSM_MODE_SLEEP){
                        EnterSleep();
                    } else {
                        EnterStanby();
                    }
                } else {
                    EnterSleep();
                }
            }
        }
    }
    #endif
}

static void PmStepWork(void)
{
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepWork ****>\r\n");
    #endif  
    
    UpdateMcuStatus(MCU_MODE_WORK);

    OS_StartTmr(s_mp_tmr, _SECOND, 1);
    
    /* 判断是否满足待机条件 */
    if ((!IsStanbyOrSleepCondition()) || (!YX_BT_IsDelaySleep())) {
        s_pwrman.work_delay = 0;
        s_pwrman.work_delay2 = 0;
    } else {
        if (GetGsmLinkStatus()) {
            s_pwrman.work_delay = 0;
            if (s_pwrman.work_delay2++ >= 5) {
                s_pwrman.work_delay2 = 0;
                // 进入standby模式
                EnterStanby();
            }
        } else {
            s_pwrman.work_delay2 = 0;
            if (s_pwrman.work_delay++ >= WORK_DELAY) {
                s_pwrman.work_delay = 0;
                // 进入sleep模式
                EnterSleep();
            }
        }
    }     
}

static void PmStepStanby(void)
{
    GSM_MODE_E gsm_mode;

    #if DEBUG_PWR > 0
    printf_com("<**** PmStepStanby, GsmMode(%d) ****>\r\n",GetGsmMode());
    #endif  

    OS_StartTmr(s_mp_tmr, _SECOND, 1);
    
    UpdateMcuStatus(MCU_MODE_STANBY);

    // 获取GSM工作模式
    gsm_mode = GetGsmMode();
    
    // 是否满足待机条件
    if ((!IsStanbyOrSleepCondition()) || (!YX_BT_IsDelaySleep())) {
        // 进入work模式
        EnterWork();
    } else {
        if (GetGsmLinkStatus()) {
            if (gsm_mode == GSM_MODE_WORK) {
                // 等待
                ;
            } else if (gsm_mode == GSM_MODE_SLEEP) {
                // 进入sleep模式
                EnterSleep();
            } else if (gsm_mode == GSM_MODE_STANBY) {
                // 进入低功耗
                EnterLowPwr();
            }
        } else {
            // 进入sleep模式
            EnterSleep();
        }
    }    
}

static void PmStepSleep(void)
{
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepSleep ****>\r\n");
    #endif  

    UpdateMcuStatus(MCU_MODE_SLEEP);
    EnterLowPwr();
}

static void PmStepLowpwr(void)
{
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepLowpwr(0x%x) ****>\r\n",s_pwrman.mcu_mode);
    #endif  

    OS_StopTmr(s_mp_tmr);

    if (!IsStanbyOrSleepCondition()) {
        //EnterWork();
        EnterWakeUp();
        s_wakeup_from_mode = FALSE;        
        s_is_fast_enter_standby = FALSE;
        return;
    } 
    
    #if DEBUG_PWR > 0
    printf_com("<**** EnternLowpwr1 ****>\r\n");
    #endif  

    EnterLowPwr_1();
}

static void PmStepLowpwr1(void)
{
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepLowpwr1(0x%x) ****>\r\n",s_pwrman.mcu_mode);
    #endif  
    
    #if EN_GSENSOR_LOWPWR > 0
    /* 设置六轴低功耗 */
    DAL_HIT_EnterLowpower(TRUE);
    #endif

    EnterLowPwr_2();
}

static void PmStepLowpwr2(void)
{
    #if EN_RTC_WAKE_TEST > 0    // 测试用
    static BOOLEAN isSetDate = FALSE; 
    #endif

    #if DEBUG_PWR > 0
    printf_com("<**** PmStepLowpwr2(0x%x) ****>\r\n",s_pwrman.mcu_mode);
    #endif  

    if (s_pwrman.mcu_mode == MCU_MODE_SLEEP) {
        #if EN_RTC_WAKE > 0
        // SetRtcAlarm(FALSE, 0);                  // 关闭RTC唤醒
        #endif
    } else {       
        #if EN_RTC_WAKE > 0
        #if EN_RTC_WAKE_TEST > 0
        SYSTIME_T tm;
        if (!isSetDate) {
            isSetDate = TRUE;
            
            tm.date.year = 22;
            tm.date.month = 10;
            tm.date.day = 6;
            tm.time.hour   = 17;
            tm.time.minute = 13;
            tm.time.second = 50;
            DAL_EXTRTC_SetDate(&tm, 1); 
        }
        SetRtcAlarm(TRUE, 600);   // 10分钟唤醒(测试用)   
        #else
        // 打开RTC唤醒(7天唤醒)
        // SetRtcAlarm(YX_MMI_ExtProtocol_IsAlarmSet(), YX_MMI_ExtProtocol_GetAlarmPeriod());
        #endif
        #endif
    }
    
    EnterLowPwr_3();
}

static void PmStepLowpwr3(void)
{
    #if DEBUG_PWR > 0
    printf_com("<**** PmStepLowpwr3(0x%x) ****>\r\n",s_pwrman.mcu_mode);
    #endif  
    OS_StopTmr(s_mp_tmr);
    
    /* 进入低功耗设置 */
    EnterLowPwrHdl();

    /**** 进入低功耗 ****/
    McuEnterLowpwr();

    /* 退出低功耗设置 */
    ExitLowPwrHdl();

    /* 唤醒后先进入唤醒状态机 */
    EnterWakeUp();
    
    s_is_fast_enter_standby = FALSE;
}

/*****************************************************************************
**  函数名   : PowerManTmr
**  函数描述 : 电源处理定时器
**  参数     : [in] index :
**  返回     : 无
*****************************************************************************/
static void PowerManTmr(void* index)
{
    switch (s_pwrman.step) {
        case PWRMAN_STEP_INIT:          // 初始化
            PmStepInit();
            break;
        case PWRMAN_STEP_WAKEUP:        // 唤醒    
            PmStepWakeup();
            break;
        case PWRMAN_STEP_WORK:          // 工作
            PmStepWork();
            break;
        case PWRMAN_STEP_PRESTANDBY:    // 预待机
            PmStepPreStanby();
            break;            
        case PWRMAN_STEP_STANDBY:       // 待机
            PmStepStanby();
            break;
        case PWRMAN_STEP_SLEEP:        // 休眠
            PmStepSleep();
            break;
        case PWRMAN_STEP_LOWPWR:       // 低功耗模式
            PmStepLowpwr();
            break;
        case PWRMAN_STEP_LOWPWR_1:       // 低功耗模式
            PmStepLowpwr1();
            break;
        case PWRMAN_STEP_LOWPWR_2:       // 低功耗模式
            PmStepLowpwr2();
            break;
        case PWRMAN_STEP_LOWPWR_3:       // 低功耗模式
            PmStepLowpwr3();
            break;
        default:
            break;
    }

}

/*****************************************************************************
**  函数名:  PwrGetWakeupReason
**  函数描述: 上报唤醒源转化
**  参数:    [in] src :
**  返回:    唤醒原因
*****************************************************************************/
static INT8U PwrGetWakeupReason(WAKE_EVENT_E src)
{
    INT8U reason = 0x00;

    if (src & WAKE_EVENT_KL15) {
        reason |= 0x01;
    } else if (src & WAKE_EVENT_CAN) {
        reason |= 0x02;
    } else if (src & WAKE_EVENT_GSM) {
        reason |= 0x04;
    } else if (src & WAKE_EVENT_GSENSOR) {
        reason |= 0x08;
    } else if (src & WAKE_EVENT_BLE) {
        reason |= 0x10;
    } else if (src & WAKE_EVENT_RTC) {
        reason |= 0x20;
    } else if (src & WAKE_EVEN_USB) {
        reason |= 0x40;
    }   

    return reason;
}

/*****************************************************************************
**  函数名:  PmReportLog
**  函数描述: 报告pm日志
**  参数:    无
**  返回:    无
*****************************************************************************/
static void PmReportLog(void)
{
    INT32U len, index;
    INT8U s_log_buf[64];
    
    len = 0;
    index = 0; 
    len = sprintf((char *)&s_log_buf[index], "[Power Log]:(0x%x, 0x%x, 0x%x, 0x%x)\r\n",PmWakeupCondition(), s_pwrman.mcu_mode, s_pwrman.step, GetGsmMode());
    index += len;
    
    if (index > sizeof(s_log_buf)) {
        index = sizeof(s_log_buf);
    }    
    YX_MMI_ReportMcuLog(0x01, s_log_buf, index);
}

/*****************************************************************************
**  函数名   : PowerManTmr2
**  函数描述 : 电源处理定时器
**  参数     : [in] index :
**  返回     : 无
*****************************************************************************/
static void PowerManTmr2(void* index)
{
    INT8U can_sta;
    static INT8U report_mcu_sta = 0;
    static INT8U report_wakeup_reason = 0;
    static WAKE_EVENT_E preIntSta = 0; 

    // 上报唤醒原因
    if (preIntSta != s_pwrman.wakeup_src) {
        preIntSta = s_pwrman.wakeup_src;   
        YX_MMI_ExtProtocol_SendMcuStatus(0x03, PwrGetWakeupReason(preIntSta));
    }

    if (++report_wakeup_reason >= 10) {
        report_wakeup_reason = 0;
        YX_MMI_ExtProtocol_SendMcuStatus(0x03, PwrGetWakeupReason(preIntSta));
        #if DEBUG_PWR > 0
        printf_com("<**** 上报唤醒源(0x%x) ****>\r\n",PwrGetWakeupReason(preIntSta));
        #endif
    }
    
    /* 5秒上报一次状态 */
    if (++report_mcu_sta >= 5) {
        report_mcu_sta = 0;
        YX_MMI_ExtProtocol_SendMcuStatus(0x01, s_pwrman.mcu_mode);
        can_sta = 0xFF;
        if (!IsCanBusSleep(CAN_WAKEUP_CH)) {
            can_sta &= 0xFE;
        }
        YX_MMI_ExtProtocol_SendMcuStatus(0x02, can_sta);
    }

    if (DAL_INPUT_ReadFilterStatus(IPT_USBDET)) {
        //检测到USB接入，打开USB电源
        DAL_GPIO_PullupUSBPower();
    } else {
        DAL_GPIO_PulldownUSBPower();
    }

    // ACC OFF上报电源日志
    if (!DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
        PmReportLog();
    }
}

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/
/*****************************************************************************
**  函数名:  YX_POWER_MAN_SetGsmMode
**  函数描述: 设置GSM模式
**  参数:    [in] mode : 见GSM_MODE_E
**  返回:    无
*****************************************************************************/
void YX_POWER_MAN_SetGsmMode(GSM_MODE_E mode)
{
    #if DEBUG_PWR > 0
    printf_com("<**** 获取主机状态(%d) ****>\r\n", mode);
    #endif
    s_pwrman.gsm_mode = mode;
}

/*****************************************************************************
**  函数名:  YX_POWER_MAN_SetEvent
**  函数描述: 设置唤醒事件
**  参数:    [in] event : 见WAKE_EVENT_E
**  返回:    无
*****************************************************************************/
void YX_POWER_MAN_SetEvent(WAKE_EVENT_E event)
{
    if (!s_pwrman.wakeup_src) s_pwrman.wakeup_src |= event;   
}

/*****************************************************************************
**  函数名:  YX_POWER_MAN_OpenCan0Irq
**  函数描述: 打开can0唤醒中断
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_POWER_MAN_OpenCan0Irq(void)
{
    s_can0_wake_from_low_pwr = FALSE;
    if (!s_is_fast_enter_standby) {
        AC_EXTI_OpenExtiFunction(PIN_CAN0WK,  EXTI_TRIG_FALL, WakeupSrcCan0Wake);    
    }
}

/*****************************************************************************
**  函数名:  YX_POWER_MAN_CloseCan0Irq
**  函数描述: 关闭can0唤醒中断
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_POWER_MAN_CloseCan0Irq(void)
{
    AC_EXTI_CloseExtiFunction(PIN_CAN0WK);    
}

/*****************************************************************************
**  函数名:  YX_POWER_MAN_FastEnterStandby
**  函数描述: 开始进入standby模式
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_POWER_MAN_FastEnterStandby(void)
{
    s_is_fast_enter_standby = TRUE;
}

/*****************************************************************************
**  函数名:  YX_POWER_MAN_Init
**  函数描述: 电源管理初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_POWER_MAN_Init(void)
{
    s_wakeup_mpu.time = 86400;
    YX_MEMSET(&s_pwrman, 0, sizeof(POWER_MAN_T));
    s_pwrman.step = PWRMAN_STEP_INIT;
    s_pwrman.mcu_mode = MCU_MODE_NONE;
    s_wakeup_delay = 0;
    s_wakeup_from_mode = FALSE;
    /* 使能看门狗 */
    //DAL_GPIO_WcdEnable();
    DAL_GPIO_InitUSBPower();
    
    /* 外设相关电源 */
    DAL_GPIO_Init3V3_EXT();
    DAL_GPIO_InitCtr5411();
    DAL_GPIO_InitMICPower();
    DAL_GPIO_InitSPK_Ctrl();
    
    /* 备用电池 */
    YX_BAT_MAN_Init();
    
    /* GSM */
    YX_MMI_InitPower();

    /* ECALL */
    //YX_ECALL_Init();
    
    /* 蓝牙 */
    YX_BLUETOOTH_Init();   

    /* 定时器 */
    s_mp_tmr = OS_CreateTmr(TSK_ID_APP, 0, PowerManTmr);
    OS_StartTmr(s_mp_tmr, _TICK, 1);   
    
    s_mp2_tmr = OS_CreateTmr(TSK_ID_APP, 0, PowerManTmr2);
    OS_StartTmr(s_mp2_tmr, _SECOND, 1);    
}

