/********************************************************************************
**
** 文件名:     yx_mmi_power.c
** 版权所有:   (c) 2007-2008 厦门雅迅网络股份有限公司
** 文件描述:   该模块主要实现外设电源管理,包括:断电、上电、复位
**
*********************************************************************************
**             修改历史记录
**===============================================================================
**| 日期       | 作者   |  修改记录
**===============================================================================
**| 2011/01/21 | 叶德焰 |  创建第一版本
*********************************************************************************/
#include "yx_include.h"
#include "rcm_drv.h"
#include "yx_dym_drv.h"
#include "yx_loopbuf.h"
#include "BE_uart_drv.h"
#include "dal_gpio_cfg.h"
#include "yx_debug.h"

#if EN_MMI > 0
#include "yx_mmi_drv.h"


/*
********************************************************************************
* 宏定义
********************************************************************************
*/
#define _POWERON             0x01

#define STEP_POWERDOWN       0
#define STEP_POWERUP         1
#define STEP_ON              2
#define STEP_ON_OVER         3
#define STEP_WAKE_UP         4
#define STEP_WAKE_UP_OVER    5
#define STEP_END             6

#define PERIOD_DELAY         _MILTICK,  1
#define PERIOD_POWERDOWN     _SECOND,   2
#define PERIOD_POWERUP       _SECOND,   3
#define PERIOD_ON            _SECOND,   1
#define PERIOD_WAKE_UP       _SECOND,   1


/*
********************************************************************************
* 定义模块数据结构
********************************************************************************
*/
typedef struct {
    INT8U status;
    INT8U step;
} DCB_T;


/*
********************************************************************************
* 定义模块变量
********************************************************************************
*/
static INT8U s_powertmr;
static DCB_T s_dcb;
static BOOLEAN s_first_pwron = FALSE;

/*******************************************************************
** 函数名:     PowerTmrProc
** 函数描述:   延时上电定时器
** 参数:       [in] pdata：定时器特征值
** 返回:       无
********************************************************************/
static void PowerTmrProc(void *pdata)
{
    switch (s_dcb.step)
    {
    case STEP_POWERDOWN:                                                       /* 断电 */
        #if DEBUG_MMI > 0
        printf_com("<gsm 断电>\r\n");
        #endif
        
        YX_MMI_CloseCom();                                                     /* 关闭串口 */

        DAL_GPIO_PulldownGpsPower();
        DAL_GPIO_PulldownPhyPower();
        DAL_GPIO_PulldownGsmPower();
        DAL_GPIO_PulldownGsmOnOff();
        DAL_GPIO_PulldownGsmWake();
        
        s_dcb.step = STEP_POWERUP;
        OS_StartTmr(s_powertmr, PERIOD_POWERDOWN);
        
        break;
    case STEP_POWERUP:                                                         /* 上电 */
        #if DEBUG_MMI > 0
        printf_com("<gsm 上电>\r\n");
        #endif

        DAL_GPIO_PullupGsmPower();
        DAL_GPIO_PullupGpsPower();
        DAL_GPIO_PullupPhyPower();
        YX_MMI_CfgBaud(GSM_BAUD, UART_DATABIT_8, UART_STOPBIT_1, UART_PARITY_DISABLED);
        
        s_dcb.step = STEP_ON;
        OS_StartTmr(s_powertmr, PERIOD_POWERUP);
        break;
        
    case STEP_ON:                                                              /* 开机 */
        #if DEBUG_MMI > 0
        printf_com("<gsm 开机>\r\n");
        #endif

        /* 开机信号:1s */
        DAL_GPIO_PullupGsmOnOff();
        
        s_dcb.step = STEP_ON_OVER;
        OS_StartTmr(s_powertmr, PERIOD_ON);
        break;

    case STEP_ON_OVER:
        #if DEBUG_MMI > 0
        printf_com("<gsm 开机over>\r\n");
        #endif

        DAL_GPIO_PulldownGsmOnOff();
        DAL_GPIO_PulldownGsmWake();
        
        s_dcb.step = STEP_WAKE_UP;
        OS_StartTmr(s_powertmr, PERIOD_DELAY);
        break;

    case STEP_WAKE_UP:
        #if DEBUG_MMI > 0
        printf_com("<gsm 唤醒>\r\n");
        #endif
        
        DAL_GPIO_PullupGsmWake();

        s_dcb.step = STEP_WAKE_UP_OVER;
        OS_StartTmr(s_powertmr, PERIOD_WAKE_UP);
        break;
        
    case STEP_WAKE_UP_OVER:
        #if DEBUG_MMI > 0
        printf_com("<gsm 唤醒over>\r\n");
        #endif

        //DAL_GPIO_PulldownGsmWake();
        s_dcb.step = STEP_END;
        OS_StopTmr(s_powertmr);
        break;

    case STEP_END:
    default:
        OS_StopTmr(s_powertmr);
        break;
    }
}
BOOLEAN external_reset = FALSE;
/*******************************************************************
** 函数名:     YX_MMI_InitPower
** 函数描述:   DVR通信通道初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_InitPower(void)
{
	INT32U reset_reson;
	
    YX_MEMSET(&s_dcb, 0, sizeof(s_dcb));
    
    s_powertmr = OS_CreateTmr(TSK_ID_APP, (void *)0, PowerTmrProc);

    DAL_GPIO_InitPhyPower();
    DAL_GPIO_InitGpsPower();
    DAL_GPIO_InitGsmPower();
    DAL_GPIO_InitGsmOnOff();
    DAL_GPIO_InitGsmWake();

	reset_reson = RCM_DRV_GetResetStatus();
	if ((reset_reson & (CKGEN_RCM_STATUS_LVR_RST_FLAG_Msk | CKGEN_RCM_STATUS_POR_RST_FLAG_Msk)) == 0) {
	    /* 如果是软件复位、看门狗复位、复位引脚复位，则第一次上电不重启MPU电源 */
	    if (reset_reson & (CKGEN_RCM_STATUS_EXT_RST_FLAG_Msk | CKGEN_RCM_STATUS_WDG_RST_FLAG_Msk | CKGEN_RCM_STATUS_SW_RST_FLAG_Msk)) {
	        //s_first_pwron = TRUE;
            external_reset = TRUE;
	    } else {
	        s_first_pwron = FALSE;
            external_reset = FALSE;
	    }
	}

	RCM_DRV_ClearResetStatus();
    #if DEBUG_MMI > 0
    printf_com("<gsm first pwr on:%d>\r\n",s_first_pwron);
    #endif
}

/*******************************************************************
** 函数名:     YX_MMI_PowerOn
** 函数描述:   打开电源
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_PowerOn(void)
{
    if ((s_dcb.status & _POWERON) == 0) {
        s_dcb.status = _POWERON;
        s_dcb.step   = STEP_POWERDOWN;
        
        /* 第一次上电不启动开机流程 */
        if (s_first_pwron) {
            s_first_pwron = FALSE;
        } else {
            OS_StartTmr(s_powertmr, PERIOD_DELAY);
        }
    }
}

/*******************************************************************
** 函数名:     YX_MMI_PowerOff
** 函数描述:   关闭电源
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_PowerOff(void)
{
    if ((s_dcb.status & _POWERON) != 0) {
        s_dcb.status = 0;
        s_dcb.step   = STEP_POWERDOWN;
        
        YX_MMI_CloseCom();                                                     /* 关闭串口 */
        DAL_GPIO_PulldownGpsPower();
        DAL_GPIO_PulldownPhyPower();
        DAL_GPIO_PulldownGsmPower();
        DAL_GPIO_PulldownGsmOnOff();
        DAL_GPIO_PulldownGsmWake();        
        OS_StopTmr(s_powertmr);
    }
}

/*******************************************************************
** 函数名:     YX_MMI_PowerOff
** 函数描述:   唤醒主机
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_PowerWake(void)
{
    if ((s_dcb.status & _POWERON) == 0) {
        s_dcb.status = _POWERON;
        s_dcb.step   = STEP_POWERDOWN;
        OS_StartTmr(s_powertmr, PERIOD_DELAY);
    } else {
        s_dcb.step   = STEP_WAKE_UP;
        OS_StartTmr(s_powertmr, PERIOD_DELAY);
    }
}

/*******************************************************************
** 函数名:     YX_MMI_PowerReset
** 函数描述:   复位重启
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_PowerReset(void)
{
    if ((s_dcb.status & _POWERON) != 0) {
        s_dcb.step   = STEP_POWERDOWN;
        
        OS_StartTmr(s_powertmr, PERIOD_DELAY);
    }
}

/*******************************************************************
** 函数名:     YX_MMI_PowerIsOn
** 函数描述:   是否已开启电源
** 参数:       无
** 返回:       是则返回TRUE, 否则返回FALSE
********************************************************************/
BOOLEAN YX_MMI_PowerIsOn(void)
{
    if ((s_dcb.status & _POWERON) != 0) {
        if (s_dcb.step >= STEP_ON) {
            return true;
        }
    }
    return false;
}

BOOLEAN get_reset_information(void)
{
    return external_reset;
}
BOOLEAN set_reset_information(BOOLEAN reset_state)
{
    external_reset = reset_state;
}
#endif


