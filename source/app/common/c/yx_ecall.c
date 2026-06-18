/******************************************************************************
**
** 文件名   : yx_ecall.c
** 版权所有 : (c) 2005-2022 厦门雅迅网络股份有限公司
** 文件描述 : ecall功能
** 创建人   : cym  ,  2022年2月14日 
**
 ******************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者    |  修改记录
**===============================================================================
**| 2022 /2/14 | cym     |  创建该文件
**
*********************************************************************************/
#include "yx_include.h"    
#include "yx_ecall.h"
#include "dal_gpio_cfg.h"
#include "dal_output_drv.h"
#include "dal_input_drv.h"
#include "yx_dtc_drv.h"
#include "yx_mmi_gztest.h"
#include "yx_mmi_drv.h"
#include "yx_debug.h"
#include "dal_pulse_drv.h"
#include "yx_uds_drv.h"
#include "hal_can_drv.h"
#include "yx_can_drv.h"
#include "yx_bat_man.h"
//#ifdef debug_printf_2_mpu
//#undef debug_printf_2_mpu
//#endif
BOOLEAN debug_printf_2_mpu(const char * fmt, ...)
{
    va_list ap;
    INT16U len;
    char debug_buf[256];

    memset(debug_buf,0,sizeof(debug_buf));

    va_start(ap, fmt);
    len = vsnprintf((char*)&debug_buf[0], 256, fmt, ap);
    va_end(ap);

    #if EN_DEBUG > 0
    debug_printf("send to mpu debug_buf=%s\r\n",(debug_buf));
    #endif

    YX_MMI_ReportMcuLog(0x02, (INT8U *)debug_buf, len);
    return true;
}/*
********************************************************************************
* 定义配置参数
********************************************************************************
*/
#define  KB_REHITDLY                200//20      // 短按 -> 长按 间隔   200*0.01 + (1 * LONG_LCDCOUNT) * 0.01   长按判断 大于2秒
#define  LONG_LCDCOUNT              10       // 长按键  连续触发长按所需时间间隔    (1 * LONG_LCDCOUNT) * 0.01  长按间隔触发 0.1秒
#define  STUCK_COUNT                3       //  案件卡住判断  2秒 + 20 * 0.1  长按间隔触发 4秒


#define PERIOD_2S                200    /*  */
#define PERIOD_5S                500    /*  */
#define PERIOD_8S                800    /*  */
#define PERIOD_10S               1000    /*  */
#define PERIOD_15S               1500    /*  */
#define PERIOD_20S               2000    /*  */

/***************************** ADC 采样定标值定义 *************************************/
#define KEY_ADC_GND_LOW                  0         // 对地短路
#define KEY_ADC_GND_HIGH                 80      // 对地短路
	
#define KEY_ADC_PRESS_LOW                0      // 按键按下
#define KEY_ADC_PRESS_HIGH               488//380//200     // 按键按下
	
	//#define KEY_ADC_RELEASE_LOW			   2402   //单按键连接正常，未按下
#define KEY_ADC_RELEASE_LOW              498//2478//2618    // 双按键连接正常，未按下
#define KEY_ADC_RELEASE_HIGH             4096//3718//3018    // 按键连接正常，未按下
	
#define KEY_ADC_DISCONNECT_LOW           3238    // 按键断开
#define KEY_ADC_DISCONNECT_HIGH          3638    // 按键断开
	
#define KEY_ADC_VCC_LOW                  4050    // 对12V短路
#define KEY_ADC_VCC_HIGH                 4095    // 对12V短路
	
#define KEY_STATE_CONFIRM                5       /* 50ms 按键状态确认*/
#define KEY_CANCEL_ECALL                 100    /* 1s 重按1s取消ecall */
#define WAIT_CANCEL_ECALL                500    /* 5s 内可以取消ecall */
#define KEY_LONG_PRESS                   200    /* 2s 按键状态长按  */
#define KEY_STUCK_PRESS                  3800  /* 38s 按键状态卡键 */
#define KEY_SHORTPRESS_PERIOD            1000  /* 10s 短按5次周期 */

#define FAULT_NONE                  0x00000000
#define FAULT_MAINPOWER             0x00000001 /* 主电掉电 */
#define FAULT_BAKPOWER              0x00000002 /* 备用电池故障(备用电池健康检测，内阻小于阈值) */
#define FAULT_BAKLOW                0x00000004 /* 备用电池电量过低(电量电压低于3.2V) */
#define FAULT_AIRBAG                0x00000008 /* 气囊故障 */
#define FAULT_GPS                   0x00000080 /* GPS */
#define FAULT_SIM                   0x00000100 /* SIM */
#define FAULT_LINK                  0x00000200 /* MPU */
#define FAULT_SPEAKER               0x00000400 /* 扬声器 */
#define FAULT_MIC                   0x00000800 /* 麦克风 */
#define FAULT_KEY                   0x00001000 /* 按键 */
#define FAULT_GSEN                  0x00004000 /* 六轴传感器 */
#define FAULT_PAMPPER               0x00008000 /* 功放 */
#define FAULT_BAKDISCONN            0x00010000 /* 电池没连接断开*/

/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef enum {
	KEY_STATUS_DISCONNECT,	// 按键断开
	KEY_STATUS_VCC, 		// 对12V短路
	KEY_STATUS_GND, 		// 对地短路
	KEY_STATUS_PRESS,		// 按键按下
	KEY_STATUS_PRESS_2S,	// 按键长按2-8s(弹起触发ecall)
	KEY_STATUS_PRESS_5S,	// 按键长按2-8s(弹起触发ecall)
	KEY_STATUS_PRESS_10S,	// 按键长按10s
	KEY_STATUS_PRESS_15S,	// 按键长按15s
	KEY_STATUS_PRESS_20S,	// 按键长按20s
	KEY_STATUS_STUCKPRESS,	// 按键卡键
	KEY_STATUS_RELEASE, 	// 按键连接正常，未按下
	KEY_STATUS_MAX,
} KEY_STATUS_E;
typedef enum{
	STEP_IDEL,
	STEP_TRIGGER,
	STEP_CANCEL
}ECALL_STEP;

typedef struct{
	INT32U current_ad;

	KEY_STATUS_E key_state; 	 //按键状态
	BOOLEAN is_key_repress;
	KEY_STATUS_E key_prestate;	 //按键前一个状态
	INT16U keystate_period; 	 //按键防抖周期
	INT16U keylongpress_period;  //按键长按周期
	INT16U keystuckpress_period; //按键卡键周期

	ECALL_STEP ecall_step;	
	INT16U	   ecall_starttimes;
	
	INT32U threshold2gnd_high;	  
	INT32U threshold2gnd_low;
	INT16U threshold2gnd_cnt;
	
	INT32U keypress_high;
	INT32U keypress_low;
	INT16U keypress_cnt;

	INT32U keyrelese_high;
	INT32U keyrelese_low;
	INT16U keyrelese_cnt;

	INT32U disconnect_high;
	INT32U disconnect_low;
	INT16U disconnect_cnt;
	
	INT32U threshold2acc_high;
	INT32U threshold2acc_low;
	INT16U threshold2acc_cnt;
}KEY_PARA_E;

typedef struct{
   BOOLEAN is_start;
   INT8U  key_pressed;
   INT16U times;
}SHORT_KEY_PRESS;
	
typedef struct {
	INT8U  enable;
	INT8U  sta;
	INT8U  crash_sta;			
	INT8U  crash_sta_pre;			
	INT8U  fault_sta;			
	INT32U time_mask;	//上电延迟检测异常
	INT32U time_out;		//超时未接收到信号
} AIRBAG_STA_CAN;
typedef struct {
	INT8U  enable;
	INT8U  normal_cnt;
	INT8U  error_cnt;
	INT8U  crash_cnt;
	INT8U  sta;
	INT8U  sta_pre;
	INT32U time_mask;		//上电延迟检测异常
	INT32U time_out;		//超时未接收到信号
} AIRBAG_STA_PWM;

/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static AIRBAG_STA_CAN s_airbag_sta_can;
static AIRBAG_STA_PWM s_airbag_sta_pwm;
static INT8U s_airbag_sta, s_airbag_sta_pre;

static KEY_PARA_E s_ecall_key;
static BOOLEAN s_cancel_enable;
static INT8U  s_retransKeyReport_tmr;
static INT8U s_key_report[10] = {0x00,0x01,0x02,0x05,0x06,0x07,0x08,0x09,0x0a, 0x0b};//按键无效、按键ecall、测试ecall、取消按键ecall、退出测试ecall、希望退出测试模式、短按、10-15s、15-20s
static INT16U s_prepress_count;

static INT8U   s_ecallTmr;
static INT8U  s_MIC_status;
static INT8U  s_spk_status;
static INT8U  s_ecall_mode;
static INT8U  s_ecall_status;
static INT8U  s_calling_status;
static INT8U  s_key_status;
static INT16U s_LEDs_status, s_LEDs_status_pre;
static INT8U  s_fault_status;
static INT32U s_acc_on_cnt;
INT8U s_can_send_period;
static INT32U s_HostSta_cnt, s_McuSta_cnt;

static INT16U s_led_timeout = 0;
INT16U s_reset_timeout = 0;
static     PWM_PARA pwmdata;
static INT8U  s_test_mutestatus;

static SHORT_KEY_PRESS s_short_keypress[5];

/*
********************************************************************************
* 定义本地函数
********************************************************************************
*/
/*******************************************************************************
 ** 函数名:	   LedCtrl
 ** 函数描述:	Led输出状态控制
 ** 参数: 	  led	  选择led
				mode	led控制模式
				period	led闪烁周期(只在模式为LED_MODE_FLASH时有意义，单位100ms)
 ** 返回: 	  无
 ******************************************************************************/
static void LedCtrl(INT8U led, INT8U mode, INT8U time_high, INT8U time_low)
{
	switch (led) {
		case ECALL_IO_BTN_BL:
			if (LED_MODE_ON == mode) {
				DAL_OUTPUT_StopPermentFlash(OPT_BCALLLED);
				DAL_OUTPUT_CtlPort(OPT_BCALLLED, 1);
			} else if (LED_MODE_FLASH == mode) {
				DAL_OUTPUT_StartPermentFlash(OPT_BCALLLED, time_high, time_low);
			} else {
				DAL_OUTPUT_StopPermentFlash(OPT_BCALLLED);
				DAL_OUTPUT_CtlPort(OPT_BCALLLED, 0);
			}
			break;
    #if 1
		case ECALL_IO_BTN_EL:
            DAL_OUTPUT_StopPermentFlash(OPT_ECALLLED);
			DAL_OUTPUT_CtlPort(OPT_ECALLLED, 1);
            #if 0
			if (LED_MODE_ON == mode) {
				DAL_OUTPUT_StopPermentFlash(OPT_ECALLLED);
				DAL_OUTPUT_CtlPort(OPT_ECALLLED, 1);
			} else if (LED_MODE_FLASH == mode) {
				DAL_OUTPUT_StartPermentFlash(OPT_ECALLLED, time_high, time_low);
			} else {
				DAL_OUTPUT_StopPermentFlash(OPT_ECALLLED);
				DAL_OUTPUT_CtlPort(OPT_ECALLLED, 0);
			}
            #endif
			break;
    #endif
		case ECALL_IO_LED_RED:
			if (LED_MODE_ON == mode) {
				DAL_OUTPUT_StopPermentFlash(OPT_ECALLRLED);
				DAL_OUTPUT_CtlPort(OPT_ECALLRLED, 1);
			} else if (LED_MODE_FLASH == mode) {
				DAL_OUTPUT_StartPermentFlash(OPT_ECALLRLED, time_high, time_low);
			} else {
				DAL_OUTPUT_StopPermentFlash(OPT_ECALLRLED);
				DAL_OUTPUT_CtlPort(OPT_ECALLRLED, 0);
			}
			break;
		case ECALL_IO_LED_GREEN:
			if (LED_MODE_ON == mode) {
				DAL_OUTPUT_StopPermentFlash(OPT_ECALLGLED);
				DAL_OUTPUT_CtlPort(OPT_ECALLGLED, 1);
			} else if (LED_MODE_FLASH == mode) {
				DAL_OUTPUT_StartPermentFlash(OPT_ECALLGLED, time_high, time_low);
			} else {
				DAL_OUTPUT_StopPermentFlash(OPT_ECALLGLED);
				DAL_OUTPUT_CtlPort(OPT_ECALLGLED, 0);
			}
			break;

	}
}

/*****************************************************************************
**  函数名:  EcallIoCtrl
**  函数描述: ecall io控制
**  参数:    [in] io    : 见 ECALL_IO_E
**           [in] level :
**  返回:    无
*****************************************************************************/
static void EcallIoCtrl(ECALL_IO_E io, BOOLEAN level)
{
    switch (io) {
        case ECALL_IO_MIC_EN:
            if (level) 
                DAL_GPIO_PullupMICPower();
            else
                DAL_GPIO_PulldownMICPower();
            break;

        case ECALL_IO_MUTE_ON:
            if (level) 
                DAL_GPIO_PullupMuteExt_Ctrl();
            else
                DAL_GPIO_PulldownMuteExt_Ctrl();
            break;
        
        case ECALL_IO_12V_LED:
            if (level) 
                DAL_GPIO_PullupHsdOut_Ctrl();
            else
                DAL_GPIO_PulldownHsdOut_Ctrl();
            break;
        #if 0    
        case ECALL_IO_BTN_BL:
            if (level) 
                DAL_GPIO_PullupeCallLED();
            else
                DAL_GPIO_PulldowneCallLED();
            break;
            
        case ECALL_IO_LED_RED:
            if (level) 
                DAL_GPIO_PullupRedLED();
            else
                DAL_GPIO_PulldownRedLED();
            break;
            
        case ECALL_IO_LED_GREEN:
            if (level) 
                DAL_GPIO_PullupGreenLED();
            else
                DAL_GPIO_PulldownGreenLED();
            break;

        case ECALL_IO_BTNCTL:
            if (level) 
                DAL_GPIO_PullupBtn_Ctrl();
            else
                DAL_GPIO_PulldownBtn_Ctrl();
            break;
		#endif	
		case ECALL_IO_PA_MUTE:
			if (level) 
				DAL_GPIO_PullupMutePA_Ctrl();
			else
				DAL_GPIO_PulldownMutePA_Ctrl();
			break;
			
		case ECALL_IO_PA_STB:
			if (level) 
				DAL_GPIO_PullupPA_Stb();
			else
				DAL_GPIO_PulldownPA_Stb();
			break;
        default:
            break;
    }

}
/*******************************************************************************
 ** 函数名:     LedOut
 ** 函数描述:   Led状态输出
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
static void LedOut(INT16U status)
{
    switch(status) {
		case WORKSTATUS_IDLE:
			 /* ERA模式 */
			LedCtrl(ECALL_IO_BTN_EL,   	LED_MODE_OFF, 0, 0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_ON,  0, 0);
			LedCtrl(ECALL_IO_LED_RED, 	LED_MODE_OFF, 0, 0);
			break;
        case WORKSTATUS_SELFTEST_STEP1:
            /* 终端自检 	 */
			LedCtrl(ECALL_IO_BTN_EL,	LED_MODE_ON,	0, 0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_OFF,   0, 0);
			LedCtrl(ECALL_IO_LED_RED,	LED_MODE_ON,    0, 0);
            break;
		case WORKSTATUS_SELFTEST_STEP2:
			/* 终端自检 	 */
			LedCtrl(ECALL_IO_BTN_EL,	LED_MODE_ON,	0, 0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_ON,    0, 0);
			LedCtrl(ECALL_IO_LED_RED,	LED_MODE_ON,    0, 0);
			break;
		case WORKSTATUS_CALLING:
			/* 终端自检 ON	ON	ON	ON	5s	亮黄色 */
			LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_ON,    0,   0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_FLASH, 5,   5);
			LedCtrl(ECALL_IO_LED_RED,   LED_MODE_OFF,   0,   0);
			break;		
        case WORKSTATUS_KEY_ECALL:
			/* 终端自检 ON	ON	ON	ON	5s	亮黄色 */
			LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_ON,    0,   0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_FLASH, 1,   1);
			LedCtrl(ECALL_IO_LED_RED,	LED_MODE_FLASH, 1,   1);
			break;
		case WORKSTATUS_CALL_WAITTING:
			/* 终端自检 ON	ON	ON	ON	5s	亮黄色 */
			LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_OFF, 0,  0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_ON,  0,  0);
			if (DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
				LedCtrl(ECALL_IO_LED_RED,	LED_MODE_OFF, 0,  0);
			} else {
				LedCtrl(ECALL_IO_LED_RED,	LED_MODE_ON, 0,  0);
			}
			break;
		case WORKSTATUS_TEST:
			/* 测试模式 */
			LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_ON,  0,  0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_FLASH, 2,  2);
			LedCtrl(ECALL_IO_LED_RED,   LED_MODE_FLASH, 2,  2);
			break;
		case WORKSTATUS_RESET:
			/* 复位 */
			LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_ON, 0,  0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_FLASH, 5,  5);
			LedCtrl(ECALL_IO_LED_RED,   LED_MODE_FLASH, 5,  5);
			break;
        case WORKSTATUS_FAULT:
            /* 故障	 */
			LedCtrl(ECALL_IO_BTN_EL,	LED_MODE_OFF, 0,  0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_OFF, 0,  0);
			LedCtrl(ECALL_IO_LED_RED,	LED_MODE_ON,  0,  0);
            break;       
        case WORKSTATUS_OFF:
            /* 下电	 */
			LedCtrl(ECALL_IO_BTN_EL,	LED_MODE_OFF, 0,  0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_OFF, 0,  0);
			LedCtrl(ECALL_IO_LED_RED,	LED_MODE_OFF, 0,  0);
            break;
		case WORKSTATUS_CALL_CANCEL:
            /* 取消ecall	 */
			LedCtrl(ECALL_IO_BTN_EL,	LED_MODE_ON,  0,  0);
			LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_OFF, 0,  0);
			LedCtrl(ECALL_IO_LED_RED,	LED_MODE_FLASH, 5,  5);
			break;
        default:
            break;
    }
}

/*******************************************************************
** 函数名:        
** 函数描述:   LED控制
** 参数:      
** 返回:       无
********************************************************************/
void YX_LED_Close(void)
{
    LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_OFF, 0, 0);
    LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_OFF, 0, 0);
    LedCtrl(ECALL_IO_LED_RED,   LED_MODE_OFF, 0, 0);
    //LedCtrl(LED_BCALL,   LED_MODE_OFF, 0);
    LedOut(s_LEDs_status);
}

void YX_LED_Flash(INT16U period)
{
    /* 测试模式 */
    LedCtrl(ECALL_IO_BTN_EL,    LED_MODE_FLASH, period,  period);
    LedCtrl(ECALL_IO_LED_GREEN, LED_MODE_FLASH, period,  period);
    LedCtrl(ECALL_IO_LED_RED,   LED_MODE_FLASH, period,  period);
}
/*******************************************************************************
 ** 函数名:     Set_TestMuteStatus
 ** 函数描述:   录音静音控制
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
void Set_TestMuteStatus(BOOLEAN on)
{
    if (on) 
    {
        s_test_mutestatus = true;
    }  
    else
    {
        s_test_mutestatus = false;
    }
}
/*******************************************************************************
 ** 函数名:    YX_SetMICSta
 ** 函数描述:   MIC状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
void YX_SetMICSta(INT8U sta)
{
    s_MIC_status = sta;
}

/*******************************************************************************
 ** 函数名:    YX_GetMICSta
 ** 函数描述:   MIC状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
INT8U YX_GetMICSta(void)
{
	return s_MIC_status;
}

/*******************************************************************************
 ** 函数名:    YX_SetSpkSta
 ** 函数描述:   SPK状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
void YX_SetSpkSta(INT8U sta)
{
    s_spk_status = sta;
}

/*******************************************************************************
 ** 函数名:    YX_GetSpkSta
 ** 函数描述:   SPK状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
INT8U YX_GetSpkSta(void)
{
    return s_spk_status;
}

/*******************************************************************************
 ** 函数名:    YX_SetEcallMode
 ** 函数描述:   ecall模式
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
void YX_SetEcallMode(INT8U mode)
{
    s_ecall_mode = mode;
}

/*******************************************************************************
 ** 函数名:    YX_SetEcallSta
 ** 函数描述:   ecall状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
void YX_SetEcallSta(INT8U sta)
{
    s_ecall_status = sta;
}

/*******************************************************************************
 ** 函数名:    YX_SetCallingSta
 ** 函数描述:   通话状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
void YX_SetCallingSta(INT8U sta)
{
    s_calling_status = sta;
}

/*******************************************************************************
 ** 函数名:    YX_GetCallingSta
 ** 函数描述:   通话状态
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
INT8U YX_GetCallingSta(void)
{
    return s_calling_status;
}

/*******************************************************************************
 ** 函数名:    YX_Key_GetEcallSta
 ** 函数描述:   提供当前Ecall键值
 ** 参数:       无
 ** 返回:       无
 ******************************************************************************/
INT8U  YX_Key_GetEcallSta(void)
{
    return s_key_status;
}

INT8U YX_Get_Pulse_Freq(void)
{
    return (INT8U)pwmdata.freq;
}

/*******************************************************************************
 ** 函数名:    KeyCheck
 ** 函数描述:   按键连接情况自检
 ** 参数:       无
 ** 返回:       检测结果 false - 正常， true - 异常
 ******************************************************************************/
BOOLEAN KeyCheck(void)
{
    if(s_ecall_key.key_state == KEY_STATUS_DISCONNECT|| s_ecall_key.key_state == KEY_STATUS_GND || s_ecall_key.key_state == KEY_STATUS_VCC || s_ecall_key.key_state == KEY_STATUS_STUCKPRESS){
        return true;
    }else{
        return false;
    }
}

/*******************************************************************************
 ** 函数名:    KeyCheck
 ** 函数描述:   按键连接情况自检
 ** 参数:       无
 ** 返回:       检测结果 false - 正常， true - 异常
 ******************************************************************************/
void YX_Clear_KeyEcall(void)
{
    s_ecall_key.ecall_step = STEP_CANCEL;
}
/*******************************************************************************
 ** 函数名:    YX_Get_KeyEcallDTC
 ** 函数描述:   ECALL按键DTC
 ** 参数:       无
 ** 返回:       检测结果 false - 正常， true - 异常
 ******************************************************************************/
INT8U YX_Get_KeyEcallDTC(void)
{
    if(s_ecall_key.key_state == KEY_STATUS_STUCKPRESS){
        return 2;
    }else if(s_ecall_key.key_state == KEY_STATUS_DISCONNECT){
        return 3;
    }else if(s_ecall_key.key_state == KEY_STATUS_VCC){
        return 4;
    }else if(s_ecall_key.key_state == KEY_STATUS_GND){
        return 5;
    }else{
        return 1;
    }
}

/*******************************************************************************
 ** 函数名:    EcallKeyParse
 ** 函数描述:   读取Eall键值
 ** 参数:       无
 ** 返回:       检测结果
 ******************************************************************************/
INT8U EcallKeyParse(void)
{
    static INT32U count = 0;
    /* 按键信号检测 */
	s_ecall_key.current_ad = AC_ADC_GetValue(ADC_CH_ECALL);

    #if 1//DEBUG_KEY > 0
    if (count++ >= 100)
    {   
        count = 0;
        // debug_printf_2_mpu("Ecallad=%d\r\n",s_ecall_key.current_ad);
    }
    #endif
	#if 0
    /*对地短路*/
    if(s_ecall_key.current_ad >=  s_ecall_key.threshold2gnd_low && s_ecall_key.current_ad <= s_ecall_key.threshold2gnd_high){
        s_ecall_key.threshold2gnd_cnt++;
        if(s_ecall_key.threshold2gnd_cnt >= s_ecall_key.keystate_period){
            s_ecall_key.threshold2gnd_cnt = s_ecall_key.keystate_period;
            s_ecall_key.key_state = KEY_STATUS_GND;
        }
    }else{
        s_ecall_key.threshold2gnd_cnt = 0;
    }
	#endif
     /*按下*/
    if(s_ecall_key.current_ad >=  s_ecall_key.keypress_low && s_ecall_key.current_ad <= s_ecall_key.keypress_high){
        s_ecall_key.keypress_cnt++;
        if(s_ecall_key.keypress_cnt >= s_ecall_key.keystate_period){
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_PRESS;

            #if DEBUG_KEY > 1
            debug_printf("Ead=%d\r\n",s_ecall_key.current_ad);
            #endif
        }
        if(s_ecall_key.keypress_cnt >= PERIOD_2S){
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_PRESS_2S;
        }
        if(s_ecall_key.keypress_cnt >= PERIOD_5S){
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_PRESS_5S;
        }
        if(s_ecall_key.keypress_cnt >= PERIOD_10S){
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_PRESS_10S;
        }
        if(s_ecall_key.keypress_cnt >= PERIOD_15S){
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_PRESS_15S;
        }
        if(s_ecall_key.keypress_cnt >= PERIOD_20S){
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_PRESS_20S;
        }
        if(s_ecall_key.keypress_cnt >= s_ecall_key.keystuckpress_period){
            s_ecall_key.keypress_cnt = s_ecall_key.keystuckpress_period;
            s_prepress_count = s_ecall_key.keypress_cnt;
            s_ecall_key.key_state = KEY_STATUS_STUCKPRESS;
        }
    }else{
        s_ecall_key.keypress_cnt = 0;
    }
     /*连接正常未按下*/
    if(s_ecall_key.current_ad >=  s_ecall_key.keyrelese_low && s_ecall_key.current_ad <= s_ecall_key.keyrelese_high){
        s_ecall_key.keyrelese_cnt++;
        if(s_ecall_key.keyrelese_cnt >= s_ecall_key.keystate_period){
            s_ecall_key.keyrelese_cnt = s_ecall_key.keystate_period;
            s_ecall_key.key_state = KEY_STATUS_RELEASE;
        }
    }else{
        s_ecall_key.keyrelese_cnt = 0;
    }
	#if 0
     /*连接断开*/
    if(s_ecall_key.current_ad >=  s_ecall_key.disconnect_low && s_ecall_key.current_ad <= s_ecall_key.disconnect_high){
        s_ecall_key.disconnect_cnt++;
        if(s_ecall_key.disconnect_cnt >= s_ecall_key.keystate_period){
            s_ecall_key.disconnect_cnt = s_ecall_key.keystate_period;
            s_ecall_key.key_state = KEY_STATUS_DISCONNECT;
        }
    }else{
        s_ecall_key.disconnect_cnt = 0;
    }
     /*对电源正短路*/
    if(s_ecall_key.current_ad >=  s_ecall_key.threshold2acc_low && s_ecall_key.current_ad <= s_ecall_key.threshold2acc_high){
        s_ecall_key.threshold2acc_cnt++;
        if(s_ecall_key.threshold2acc_cnt >= s_ecall_key.keystate_period){
            s_ecall_key.threshold2acc_cnt = s_ecall_key.keystate_period;
            s_ecall_key.key_state = KEY_STATUS_VCC;
        }
    }else{
        s_ecall_key.threshold2acc_cnt = 0;
    }
	#endif
	#if 0
    /*给 0x05 协议用*/
    if (s_ecall_key.key_state == KEY_STATUS_RELEASE) {
        s_key_status = 0x01;
    } else if (s_ecall_key.key_state == KEY_STATUS_STUCKPRESS) {
            s_key_status = 0x11;
    } else if (s_ecall_key.key_state == KEY_STATUS_DISCONNECT) {
        s_key_status = 0x10;
    } else if(s_ecall_key.key_state == KEY_STATUS_PRESS || s_ecall_key.key_state == KEY_STATUS_LONGPRESS) {
        s_key_status = 0x01;
    } else {
        s_key_status = 0;
    }
	#endif
    return s_ecall_key.key_state;
}

/*****************************************************************************
**  函数名:  YX_LED_status_Hdl
**  函数描述: LED状态处理
**  参数:    [in] para :
**  返回:    无
*****************************************************************************/
static void YX_LED_status_Hdl(void)
{
	if (s_reset_timeout) {    //复位mpu
	   s_reset_timeout--;
	   s_led_timeout = 0;
	   s_LEDs_status = WORKSTATUS_RESET;
	} else if (s_calling_status == 0x01 || s_calling_status == 0x04) { //建立通话 通话中
		s_LEDs_status = WORKSTATUS_CALLING;
		s_led_timeout = 0;
	} else if (s_calling_status == 0x05) {	//等待回拨
		s_LEDs_status = WORKSTATUS_CALL_WAITTING;
		s_led_timeout = 0;
	} else if (s_ecall_key.ecall_step == STEP_TRIGGER || s_ecall_status == 0x01 || s_ecall_status == 0x02 || s_ecall_status == 0x03) {
		s_LEDs_status = WORKSTATUS_KEY_ECALL;
		s_led_timeout = 0;
	} else if (s_ecall_mode == 0x01) {	//测试模式
		s_LEDs_status = WORKSTATUS_TEST;
		s_led_timeout = 0;
	} else if (s_led_timeout) {	//手动取消
		s_led_timeout--;
		s_LEDs_status = WORKSTATUS_CALL_CANCEL;
	} else {
        if (FALSE == DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
            s_LEDs_status = WORKSTATUS_OFF;
		} else if (s_acc_on_cnt <= 6 * 100) {
			s_LEDs_status = WORKSTATUS_SELFTEST_STEP1;
		} else if (s_acc_on_cnt <= 30 * 100) {
			s_LEDs_status = WORKSTATUS_SELFTEST_STEP2;
		} else {
			 if (s_fault_status) {
				s_LEDs_status = WORKSTATUS_FAULT;
			} else {
				s_LEDs_status = WORKSTATUS_IDLE;
			}
		}
	}

#if 0
	if (s_ecall_mode == 0x01) {	//测试模式
		s_LEDs_status = WORKSTATUS_TEST;
	} else /*if (s_ecall_mode == 0x03)*/ {	//紧急呼叫模式
		if (s_calling_status == 0x01 || s_calling_status == 0x04) {	//建立通话 通话中
			s_LEDs_status = WORKSTATUS_CALLING;
		} else if (s_calling_status == 0x05) {	//等待回拨
			s_LEDs_status = WORKSTATUS_CALL_WAITTING;
		} else if (s_ecall_key.ecall_step == STEP_TRIGGER || s_ecall_status == 0x01 || s_ecall_status == 0x02 || s_ecall_status == 0x03) {
			s_LEDs_status = WORKSTATUS_CALLING;
		} else {
            if (FALSE == DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
                s_LEDs_status = WORKSTATUS_OFF;
			} else if (s_acc_on_cnt <= 6 * 100) {
				s_LEDs_status = WORKSTATUS_SELFTEST_STEP1;
			} else if (s_acc_on_cnt <= 30 * 100) {
				s_LEDs_status = WORKSTATUS_SELFTEST_STEP2;
			} else {
				 if (s_fault_status) {
					s_LEDs_status = WORKSTATUS_FAULT;
				} else {
					s_LEDs_status = WORKSTATUS_IDLE;
				}
			}
		}
	}
#endif
	if (s_LEDs_status_pre != s_LEDs_status) {
        if (0 == s_test_mutestatus) {
            LedOut(s_LEDs_status);
        }
	}
	s_LEDs_status_pre = s_LEDs_status;
}

/*
********************************************************************************
* 定义对外接口
********************************************************************************
*/

/*****************************************************************************
**  函数名:  YX_ECALL_IO_CTRL
**  函数描述: ecall io控制
**  参数:    [in] isGzTest : TRUE:工装控制 FALSE:正常控制
**           [in] io       : 见 ECALL_IO_E
**           [in] level    : TRUE:高电平 FALSE:低电平
**  返回:    0:执行失败 1:执行成功
*****************************************************************************/
BOOLEAN YX_ECALL_IO_CTRL(BOOLEAN isGzTest, ECALL_IO_E io, BOOLEAN level)
{
    if ((io == ECALL_IO_MIC_EN) /*|| (io == ECALL_IO_MUTE_ON)*/ || 
        (io == ECALL_IO_12V_LED) || (io == ECALL_IO_BTNCTL) || 
        (io == ECALL_IO_PA_MUTE) || (io == ECALL_IO_PA_STB)) {
        EcallIoCtrl(io, level);
        return TRUE;
    } else {
        if (isGzTest != YX_COM_GzTestSta()) return FALSE;
        EcallIoCtrl(io, level);
        return TRUE;
    }
}

/*****************************************************************************
**  函数名:  YX_ECALL_AirBagCheck
**  函数描述: 气囊信号处理
**  参数:    [in] 
**           [in] io       : 
**           [in] 
**  返回: 无
*****************************************************************************/
void YX_ECALL_AirBagCheck_CAN(INT8U com, INT32U id, INT8U* data, INT8U dlc)
{
	if (FALSE == DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
		if (id == 0x31c && (data[3] &0x1f) != 0) {
			debug_printf_2_mpu("<accoff, data:%d>\r\n", data[3]);
		}
		return;
	}
    if ((com == UDS_CAN_CH) && (id == 0x31c)) {
		s_airbag_sta_can.time_out = 0;
		if ((data[3] &0x1f) != 0) {
			s_airbag_sta_can.crash_sta = 1;	//触发
		} else {
			s_airbag_sta_can.crash_sta = 0;	//未触发
		}
		if(s_airbag_sta_can.crash_sta == 1 && s_airbag_sta_can.crash_sta_pre != 1){
			#if DEBUG_ECALL > 0
			debug_printf("安全气囊状态弹出，上报模块 %d\r\n", s_airbag_sta_can.crash_sta);
			#endif
			YX_MMI_SendAirbagSta(&s_airbag_sta_can.crash_sta, 1, true);	 
			debug_printf_2_mpu("<CAN报文触发上报:%d, 报文值:%d>\r\n",s_airbag_sta_can.crash_sta, data[3]);
		}
		s_airbag_sta_can.crash_sta_pre = s_airbag_sta_can.crash_sta;

		//故障判断
		if (((data[0] & 0xc0) == 0x01) && (s_airbag_sta_can.time_mask == 0)) {	//故障
			s_airbag_sta_can.fault_sta = 1;
		} else {
			s_airbag_sta_can.fault_sta = 0;
		}
		s_airbag_sta_can.sta = (s_airbag_sta_can.fault_sta << 1) | s_airbag_sta_can.crash_sta;
	}
}
/*****************************************************************************
**  函数名:  YX_ECALL_AirBagCheck
**  函数描述: 气囊信号处理
**  参数:    [in] 
**  返回: 无
*****************************************************************************/
static void YX_ECALL_AirBagCheck_PWM(void)
{
	INT32U num;
	
	num = DAL_PWM_Used();
	if (FALSE == DAL_INPUT_ReadFilterStatus(IPT_ACC)) {	//accoff 只为了触发状态
		if (num > 0) {
			for (; num > 0; num--) {
				if (DAL_PWM_ReadData(&pwmdata)) {
					if (pwmdata.freq > 2.0 && pwmdata.freq < 6.0 && pwmdata.duty > 10.0 && pwmdata.duty < 25.0) {
						debug_printf_2_mpu("<accoff, duty:%f freq:%f>\r\n",pwmdata.duty, pwmdata.freq);
					}
				}
			}
			return;
		}
		return;
	}
	if (num > 0) {
		s_airbag_sta_pwm.time_out = 0;
		for (; num > 0; num--) {
			if (DAL_PWM_ReadData(&pwmdata)) {
				//连续3次确认正常
				if (pwmdata.freq > 2.0 && pwmdata.freq < 6.0 && pwmdata.duty > 75.0 && pwmdata.duty < 90.0) {
					if(++s_airbag_sta_pwm.normal_cnt >= 3){
						s_airbag_sta_pwm.normal_cnt = 3;
						s_airbag_sta_pwm.error_cnt = 0;
						s_airbag_sta_pwm.crash_cnt = 0;
						s_airbag_sta_pwm.sta = 0;
					}
				} else {
					s_airbag_sta_pwm.normal_cnt = 0;
					//连续3次确认点爆
					if (pwmdata.freq > 2.0 && pwmdata.freq < 6.0 && pwmdata.duty > 10.0 && pwmdata.duty < 25.0) {
						if(++s_airbag_sta_pwm.crash_cnt >= 3){
							s_airbag_sta_pwm.crash_cnt = 3;
							s_airbag_sta_pwm.normal_cnt = 0;
							s_airbag_sta_pwm.error_cnt = 0;
							s_airbag_sta_pwm.sta = 1;
						}
					} else {
						s_airbag_sta_pwm.crash_cnt = 0;
						if (s_airbag_sta_can.time_mask == 0) {
							if (++s_airbag_sta_pwm.error_cnt > 3) {
								s_airbag_sta_pwm.error_cnt = 3;
								s_airbag_sta_pwm.crash_cnt = 0;
								s_airbag_sta_pwm.normal_cnt = 0;
								s_airbag_sta_pwm.sta = 2;
							}
						}
					}
				}
			}
		}
	}
	if (s_airbag_sta_pwm.sta_pre != 1 && s_airbag_sta_pwm.sta == 1) {	//点爆立即上报
		YX_MMI_SendAirbagSta(&s_airbag_sta_pwm.sta, 1, true);	 
	} 
	s_airbag_sta_pwm.sta_pre = s_airbag_sta_pwm.sta;
}

/*****************************************************************************
**  函数名:  YX_ECALL_AirBagCheck
**  函数描述: 气囊信号处理
**  参数:    [in] 
**  返回: 无
*****************************************************************************/
static void YX_ECALL_AirBagCheck(void)
{
	INT8U data1 = 1, data2 = 2;

	if (s_airbag_sta_pwm.time_out >= 800) {
		s_airbag_sta_pwm.sta &= ~0x01;	//超时把点爆状态清除		
		s_airbag_sta_pwm.sta |=  0x02;	//超时异常置位
	}
	if (s_airbag_sta_can.time_out >= 800) {
		s_airbag_sta_can.sta &= ~0x01;	//超时把点爆状态清除		
		s_airbag_sta_can.sta |=  0x02;	//超时异常置位
	}
	s_airbag_sta = s_airbag_sta_can.sta | s_airbag_sta_pwm.sta;

    if (s_airbag_sta != s_airbag_sta_pre) {
        debug_printf_2_mpu("<气囊状态有变:当前状态:%d>\r\n",s_airbag_sta);
	    if(DAL_INPUT_ReadFilterStatus(IPT_ACC)){ //ACC有效才上报
            if(s_airbag_sta == 3){
				YX_MMI_SendAirbagSta(&data1, 1, true);  
				YX_MMI_SendAirbagSta(&data2, 1, false);  
            }else{
				if (s_airbag_sta == 1) {
					YX_MMI_SendAirbagSta(&s_airbag_sta, 1, true);  
				} else {
					YX_MMI_SendAirbagSta(&s_airbag_sta, 1, false);  
				}
            }
	        debug_printf_2_mpu("<气囊状态上报:%d 脉宽:%d,频率:%d, can状态:%d>\r\n",s_airbag_sta);
			#if DEBUG_AIRBAG > 0
	        debug_printf("安全气囊状态改变，上报模块 %d\r\n", s_airbag_sta);
			#endif			  
		}
    } 
	s_airbag_sta_pre = s_airbag_sta;
}

/*****************************************************************************
**  函数名:  YX_ECALL_Key_Hdl
**  函数描述: 按键处理
**  参数:    [in] 
**  返回: 无
*****************************************************************************/
static void YX_ECALL_Key_Hdl(void)
{
	INT8U Ecallcurkey;
	INT8U beepdata = 0x01;
	INT8U i, j;

	if (FALSE == DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
		return;
	}

	for(i=0;i<5;i++){
		if(s_short_keypress[i].is_start){
			s_short_keypress[i].times++;
		}
	}
    
    
    
	//读取Ecall key
	Ecallcurkey = EcallKeyParse();

	if(s_ecall_key.key_prestate != s_ecall_key.key_state){
		debug_printf_2_mpu("<按键状态变化:前一状态:%d,当前状态:%d>\r\n",s_ecall_key.key_prestate,s_ecall_key.key_state);

		if((s_ecall_key.key_prestate == KEY_STATUS_PRESS) && (s_ecall_key.key_state == KEY_STATUS_RELEASE)){ //短按弹起			
			YX_MMI_SendEBcall(&s_key_report[6],1);	  
			#if DEBUG_KEY > 0
			debug_printf("<***短按弹起***>\r\n");
			#endif
			s_ecall_key.is_key_repress = true;	//新的一个短按
            
            for(i=0;i<5;i++){
                if(!s_short_keypress[i].is_start){
                    s_short_keypress[i].is_start = true;
                    s_short_keypress[i].times = 0;
                    s_short_keypress[i].key_pressed = 0;
                    break;
                }
            }
            for(i=0;i<5;i++){
                if(s_short_keypress[i].is_start){
                    s_short_keypress[i].key_pressed++;
                    if(s_short_keypress[i].times > 500){ // 5s内
                        s_short_keypress[i].is_start = false;
                        s_short_keypress[i].times = 0;
                        s_short_keypress[i].key_pressed = 0;
                    }
                    if(s_short_keypress[i].key_pressed >= 5){
                        for(j = 0; j < 5; j++){
                            s_short_keypress[j].is_start = false;
                            s_short_keypress[j].times = 0;
                            s_short_keypress[j].key_pressed = 0;
                        }
                        YX_MMI_SendEBcall(&s_key_report[9], 1);	   //
                        break;
                    }
                }
            }
		}
		if (s_ecall_key.key_state == KEY_STATUS_PRESS_10S) {
			if (s_ecall_mode == 0x02 || s_ecall_status == 0x05) {
				#if DEBUG_KEY > 0
				debug_printf("<***蜂鸣器请求***>\r\n");
				#endif
				YX_MMI_SendBeepCtrl(&beepdata, 1, false);//响蜂鸣器
			}
		}		
		if (s_ecall_key.key_state == KEY_STATUS_PRESS_15S) {
			if (s_ecall_mode == 0x02 || s_ecall_status == 0x05) {
				#if DEBUG_KEY > 0
				debug_printf("<***蜂鸣器请求***>\r\n");
				#endif
				YX_MMI_SendBeepCtrl(&beepdata, 1, false);//响蜂鸣器
			}
		}
		if((s_ecall_key.key_prestate == KEY_STATUS_PRESS_10S) && (s_ecall_key.key_state == KEY_STATUS_RELEASE)){ //10-15s之间弹起
			if (s_ecall_mode == 0x02) {	//进入测试模式	//正常
				YX_MMI_SendEBcall(&s_key_report[7],1);	  
			}
		}
		if((s_ecall_key.key_prestate == KEY_STATUS_PRESS_15S) && (s_ecall_key.key_state == KEY_STATUS_RELEASE)){ //10-15s之间弹起
			if (s_ecall_mode == 0x02 || s_ecall_status == 0x05) {	//重启//正常 或 等待回拨
				YX_MMI_SendEBcall(&s_key_report[8],1);	  
			}
		}
	}
	switch (s_ecall_key.ecall_step) {
		case STEP_IDEL:
			//按2s弹起 上报 正常状态
			if(s_ecall_key.key_prestate == KEY_STATUS_PRESS_2S && s_ecall_key.key_state == KEY_STATUS_RELEASE){
				if (1/*s_ecall_mode == 0x02*/) {	//空闲模式下
					#if DEBUG_KEY > 0
					debug_printf("<长按ECallKey>\r\n");
					#endif
					s_ecall_key.ecall_starttimes = 0;
					s_ecall_key.ecall_step = STEP_TRIGGER;
					//YX_MMI_SendEBcall(&s_key_report[1],1);	   //手动触发ecall
					debug_printf_2_mpu("<长按2s>\r\n");
					#if DEBUG_KEY > 0
					debug_printf("<***长按2s触发ecall key_report=%d>\r\n",s_key_report[1]);
					#endif
				}
			}
			break;
		case STEP_TRIGGER: 
			s_ecall_key.ecall_starttimes++;
			if((s_ecall_key.ecall_starttimes <= WAIT_CANCEL_ECALL) && (s_ecall_key.is_key_repress)){
				#if DEBUG_KEY > 0
				debug_printf("<***s_prepress_count:%d s_cancel_enable:%d ***>\r\n",s_prepress_count,s_cancel_enable);
				#endif
				if(s_prepress_count >= KEY_CANCEL_ECALL){
					s_ecall_key.ecall_step = STEP_CANCEL;
					#if DEBUG_KEY > 0
					debug_printf("<***取消手动ecall***>\r\n");
					#endif
					s_led_timeout = 300;
					//YX_MMI_SendEBcall(&s_key_report[3],1);	   //取消ecall
				}
			}
			if(s_ecall_key.ecall_starttimes > WAIT_CANCEL_ECALL){
				s_ecall_key.ecall_step = STEP_IDEL;//STEP_CANCEL;
				YX_MMI_SendEBcall(&s_key_report[1],1);	   //手动触发ecall
				#if DEBUG_KEY > 0
				debug_printf("<长按触发上报 starttimes=%d>\r\n",s_ecall_key.ecall_starttimes);
				#endif
				debug_printf_2_mpu("<长按触发上报>\r\n");
			}
			break;
			
		case STEP_CANCEL:
			s_ecall_key.ecall_step = STEP_IDEL;
			break;
		
		default:
			break;
	}

	s_ecall_key.key_prestate = s_ecall_key.key_state;
	if(s_ecall_key.key_prestate == KEY_STATUS_RELEASE){
		s_ecall_key.is_key_repress = false;	//新的短按结束
	}
}

/*****************************************************************************
**  函数名:  YX_ECALL_Fault_Check_Hdl
**  函数描述: 故障检测
**  参数:    [in] 
**  返回: 无
*****************************************************************************/
static void YX_ECALL_Fault_Check_Hdl(void)
{
#if 0
	INT8U ret;

	ret = YX_BAT_GetBatStatus();
	if (ret & 0x01) {
		s_fault_status |= FAULT_BAKDISCONN;
	} else {
		s_fault_status &= ~FAULT_BAKDISCONN;
	} 
	if (ret & 0x04) {
		s_fault_status |= FAULT_BAKPOWER;
	} else {
		s_fault_status &= ~FAULT_BAKPOWER;
	} 
	if (s_airbag_sta & 0x02) {
		s_fault_status |= FAULT_AIRBAG;
	} else {
		s_fault_status &= ~FAULT_AIRBAG;
	}
	if (!DAL_INPUT_ReadFilterStatus(IPT_POWDECT2)) {
		s_fault_status |= FAULT_MAINPOWER;
	} else {
		s_fault_status &= ~FAULT_MAINPOWER;
	}
	if (s_MIC_status != 0) {
		s_fault_status |= FAULT_MIC;
	} else {
		s_fault_status &= ~FAULT_MIC;
	}
	if (s_spk_status != 0) {
		s_fault_status |= FAULT_SPEAKER;
	} else {
		s_fault_status &= ~FAULT_SPEAKER;
	}
#else
	if (YX_DTC_Relat_SOS()) {
		s_fault_status = 1;
	} else {
		s_fault_status = 0;
	}
	
#endif
}
/*****************************************************************************
**  函数名:  YX_ECALL_Fault_Check_Hdl
**  函数描述: 故障检测
**  参数:    [in] 
**  返回: 无
*****************************************************************************/
static void YX_ECALL_Mute_Ctrl(void)
{
	CAN_DATA_T sdata;
	
	if (1/*TRUE == DAL_INPUT_ReadFilterStatus(IPT_ACC) || s_calling_status == 0x01 || s_calling_status == 0x04
        || s_ecall_mode == 0x01 || s_ecall_mode == 0x03*/) {
		//发静音报文
		if ((s_can_send_period % 10) == 0) {
			sdata.id  = 0x393;
			sdata.dlc = 8;
			if (sdata.id <= 0x7FF) {
				sdata.idtype = CAN_ID_TYPE_STD;
			} else {
				sdata.idtype = CAN_ID_TYPE_EXT;
			}
			sdata.datatype = CAN_RTR_TYPE_DATA;		
			sdata.index = 0;
            sdata.data[1] = 0x00;
            sdata.data[2] = 0x00;
            sdata.data[3] = 0x00;
            sdata.data[4] = 0x00;
            sdata.data[5] = 0x00;            
            sdata.data[6] = 0x00;
            sdata.data[7] = 0x00;
			if (/*s_ecall_mode == 0x01 || s_ecall_mode == 0x03 
                || */s_calling_status == 0x01 || s_calling_status == 0x04 || s_test_mutestatus == true
                /*|| s_ecall_status == 0x01 || s_ecall_status == 0x02*/) {
				sdata.data[0] = 0x0A;
			} else {
				sdata.data[0] = 0x01;
			}
			//HAL_CAN_SendData(0, &sdata);
		}
        s_can_send_period++;
        if (s_can_send_period > 9) {
            s_can_send_period = 0;
        }
	}
    #if EN_GZ_TEST > 0
    if (YX_COM_GzTestSta()) {
        #if DEBUG_BAT > 0
        debug_printf("<**** 工装测试,不处理静音硬线控制 ****>\r\n");
        #endif        
        return;
    }
    #endif
	if (/*s_ecall_mode == 0x01 || s_ecall_mode == 0x03 ||*/ s_calling_status == 0x01 || s_calling_status == 0x04 || s_test_mutestatus == true
        /*|| s_ecall_status == 0x01 || s_ecall_status == 0x02*/) {
		EcallIoCtrl(ECALL_IO_MUTE_ON, 1);
	} else {
		EcallIoCtrl(ECALL_IO_MUTE_ON, 0);
	}
}
/*******************************************************************************
**  函数名称:  DvpReport
**  功能描述:  RTC定时唤醒定时器函数
**  输入参数:  无
**  返回参数:  None
*******************************************************************************/
static void DvpReport(void) 
{
    INT8U ack[17];
#if 1
    INT16U vol_bat, speed, vol_main;

    vol_main = (INT16U)((((FP32)AC_ADC_GetValue(ADC_CH_POWER))*0.008567+0.837)*10);

    if(!DAL_INPUT_ReadFilterStatus(IPT_POWDECT2)){
        ack[0] = 0x02;        //????
	#if EN_DEBUG > 1
        debug_printf("????\r\n");
	#endif
    }else if(!DAL_INPUT_ReadFilterStatus(IPT_MPLOW)){
        ack[0] = 0x03;                //????
	#if EN_DEBUG > 1
        debug_printf("????\r\n");
	#endif
    }else if(!DAL_INPUT_ReadFilterStatus(IPT_MPHIGH)){
        ack[0] = 0x04;                //????
	#if EN_DEBUG > 1
        debug_printf("????\r\n");
	#endif
    }else{
        ack[0] = 0x01;                //????
	#if EN_DEBUG > 1
        debug_printf("????\r\n");
	#endif
    }
	//ack[0] = DAL_INPUT_ReadFilterStatus(IPT_POWDECT2);			   //????
    ack[1] = vol_main >> 8;         //????
    ack[2] = vol_main & 0xff;

    
	if ((YX_BAT_Status() & BAT_STA_CON) == 0) {
        ack[3] = 0x03;              // ????
	} else if (YX_BAT_Status() & BAT_STA_HEALTH) {
        ack[3] = 0x04;              // ??????????????
	} else if (YX_BAT_Status() & BAT_STA_LOWPOWER) {
        ack[3] = 0x02;              // ????
	} else {
    	ack[3] = 0x01;              // ????
	}
	if (YX_BAT_Status() & BAT_STA_CHARGE) {
		ack[4] = 0x01;			 //??????
	} else {
		ack[4] = 0x02;
	}
    if((s_airbag_sta & 0x02) != 0){    
        ack[5] = 0x03;           //??????
    }
    //else if (s_airselffault){
    //    ack[5] = 0x02;           //????
    //}
    else{
        ack[5] = 0x01;
    }   
	if (1/*!GsenCheck()*/) {
		ack[6] = 0x01;				//??
	} else {
		ack[6] = 0x02;				//??
	}
    ack[7] = YX_Get_KeyEcallDTC(); //ecall key
    ack[8] = DAL_GPIO_GetBatCharEnSta();//s_charge_mode_slect;

	vol_bat = AC_ADC_GetValue_Send(ADC_CH_POWER_BACK);
	vol_bat = (vol_bat * 0.0018 - 0.017) * 10.0;//0.002058 -0.413 ;

    ack[9] = vol_bat >> 8;         //备电电压
    ack[10] = vol_bat & 0xff;
    ack[11] = 0x7f;        //乘客数量
    speed = 0;//YX_UDS_GetSpeed();     //车速
    ack[12] = speed >> 8;
    ack[13] = speed & 0xff;
    ack[14] = 1;//YX_Get_KeyBcallDTC();   //bcall key
    if (YX_CAN_GetBusoffCnt(0) >= 3) {
        ack[15] = 0; //bus state
    } else {
        ack[15] = 0;
    }
    ack[16] = 1;

	#if EN_DEBUG > 1
    debug_printf("<***DTC数据:");
    printf_hex(ack, 16);
    debug_printf("***>\r\n");
    #endif
    YX_MMI_DirSend(UP_PE_CMD_DVP_DATA_UP, ack, 17);

#endif

}
/*****************************************************************************
**  函数名:  EcallTmr
**  函数描述: ecall定时器
**  参数:    [in] para :
**  返回:    无
*****************************************************************************/
static void EcallTmr(void* para)
{	

	if (FALSE == DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
		//return;
	}
    
	//MCU状态上报
	if (++s_McuSta_cnt >= 100) {
		s_McuSta_cnt = 0;
		//SigalReport();
		DvpReport();
	}
    
	//气囊检测
	YX_ECALL_AirBagCheck_PWM();
	YX_ECALL_AirBagCheck();

	if (DAL_INPUT_ReadFilterStatus(IPT_ACC)) {
		if (s_airbag_sta_can.time_mask) {
			s_airbag_sta_can.time_mask--;
		}
		if (s_airbag_sta_pwm.time_mask) {
			s_airbag_sta_pwm.time_mask--;
		}
		s_airbag_sta_can.time_out++;
		s_airbag_sta_pwm.time_out++;
		s_acc_on_cnt++;
	}
	//亮灯处理
	YX_LED_status_Hdl();
	//按键处理
	YX_ECALL_Key_Hdl();
	//故障判断
	YX_ECALL_Fault_Check_Hdl();
	//静音控制
	YX_ECALL_Mute_Ctrl();
}

/*****************************************************************************
**  函数名:  AccStatusChange
**  函数描述: ACC状态变化
**  参数:    [in] port : 输入口，见INPUT_IO_E
**           [in] mode : 触发模式，见INPUT_TRIG_E
**  返回:    无
*****************************************************************************/
static void AccStatusChange(INT8U port, INT8U mode)
{
    OS_ASSERT((port == IPT_ACC), RETURN_VOID);
    
    if (INPUT_TRIG_POSITIVE == mode) {
		if (s_LEDs_status == WORKSTATUS_CALL_WAITTING) {
			LedCtrl(ECALL_IO_LED_RED,   LED_MODE_OFF, 0,  0);
		}
		s_airbag_sta_can.time_mask = 30 * 100;
		s_airbag_sta_pwm.time_mask = 30 * 100;
    } else if (INPUT_TRIG_NEGATIVE == mode) {
		if (s_LEDs_status == WORKSTATUS_CALL_WAITTING) {
			LedCtrl(ECALL_IO_LED_RED,   LED_MODE_ON, 0,  0);
		}
		s_airbag_sta_can.time_out = 0;
		s_airbag_sta_pwm.time_out = 0;
		s_acc_on_cnt = 0;
    }
}

/*****************************************************************************
**  函数名:  YX_ECALL_Init
**  函数描述: ecall功能初始化
**  参数:    无
**  返回:    无
*****************************************************************************/
void YX_ECALL_Init(void)
{
    s_ecall_key.threshold2gnd_low    = KEY_ADC_GND_LOW;
    s_ecall_key.threshold2gnd_high   = KEY_ADC_GND_HIGH;
    s_ecall_key.keypress_low         = KEY_ADC_PRESS_LOW;
    s_ecall_key.keypress_high        = KEY_ADC_PRESS_HIGH;
    s_ecall_key.keyrelese_low        = KEY_ADC_RELEASE_LOW;
    s_ecall_key.keyrelese_high       = KEY_ADC_RELEASE_HIGH;
    s_ecall_key.disconnect_low       = KEY_ADC_DISCONNECT_LOW;
    s_ecall_key.disconnect_high      = KEY_ADC_DISCONNECT_HIGH;
    s_ecall_key.threshold2acc_low    = KEY_ADC_VCC_LOW;
    s_ecall_key.threshold2acc_high   = KEY_ADC_VCC_HIGH;
    s_ecall_key.keystate_period      = KEY_STATE_CONFIRM;
    s_ecall_key.keylongpress_period  = KEY_LONG_PRESS;
    s_ecall_key.keystuckpress_period = KEY_STUCK_PRESS;
    s_ecall_key.key_state            = KEY_STATUS_RELEASE;
    s_ecall_key.key_prestate         = KEY_STATUS_RELEASE;

    DAL_GPIO_InitHsdOut_Ctrl();
    DAL_GPIO_PullupHsdOut_Ctrl();
	
    DAL_GPIO_InitBIP();
    DAL_GPIO_PullupBIP();
    
    s_can_send_period = 8;  //首帧报文要在网管之后

    
    s_ecall_mode = 0x02;//默认空闲
    
	LedOut(WORKSTATUS_SELFTEST_STEP1);
    s_ecallTmr = OS_CreateTmr(TSK_ID_APP, (void *)0, EcallTmr);
    OS_StartTmr(s_ecallTmr, _TICK, 1); 
	
    DAL_INPUT_InstallTriggerProc(IPT_ACC, INPUT_TRIG_POSITIVE | INPUT_TRIG_NEGATIVE, AccStatusChange);
}

