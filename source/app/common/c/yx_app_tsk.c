/******************************************************************************
**
** Filename:     yx_app_tsk.c
** Copyright:    
** Description:  该模块主要实现APP层任务管理
**
-------------------------------------------------------------------------------
**             Revision history
**-----------------------------------------------------------------------------
**| 2014/03/09 | 叶德焰 |  创建文件
*******************************************************************************/
#include "hal_include.h"

/* Test modules */
extern void YX_APP_STRESS_Init(void);
extern void YX_MMI_TestInit(void);
extern void YX_APP_CAN_TestInit(void);

/*
********************************************************************************
* define config parameters
********************************************************************************
*/
#define MAX_NONETWORK        60

/*
********************************************************************************
* define struct
********************************************************************************
*/
typedef struct {
    INT8U creg;
    INT8U ct_nonetwork;
    INT8U is_set_rtc;
} DCB_T;

static INT8U s_apptmr;

/*
********************************************************************************
* define module variants
********************************************************************************
*/

/*******************************************************************
** 函数名:     Hdl_MSG_APP_OVERTIME
** 函数描述:   定时器超时处理
** 参数:       [in] tskid:任务编号
**              [in] msgid:消息编号
**              [in] para1:参数1
**              [in] para2:参数2
** 返回:       无
********************************************************************/
void Hdl_MSG_APP_OVERTIME(INT16U tskid, INT16U msgid, INT32U para1, INT32U para2)
{
    OS_ExeTmrFunc(tskid);
}

void YX_APP_UpdateRTC(INT32U newTime)
{
    ;
}

/*****************************************************************************
**  函数名:  AppTest
**  函数描述: 测试功能
**  参数:    无
**  返回:    无
*****************************************************************************/
static void AppTest(void* para)
{
    (void)para;
    // printf("[APP] SysTick=%u - UART printf OK\r\n", (unsigned int)g_systicks);
}


/*******************************************************************
** 函数名:     YX_APP_InitTsk
** 函数描述:   HAL任务初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_APP_InitTsk(void)
{
	// DAL_OUTPUT_StopPermentFlash(OPT_PLUSE1);
	// DAL_OUTPUT_CtlPort(OPT_PLUSE1, 1);
    //DAL_OUTPUT_StartPermentFlash(OPT_PLUSE1, 5, 5);

    s_apptmr = OS_CreateTmr(TSK_ID_APP, 0, AppTest);
    OS_StartTmr(s_apptmr, _SECOND, 1);

    /* Initialize test modules */
#if 0  /* UART DMA loopback test (enable) */
    YX_APP_STRESS_Init();
#endif

#if 1  /* MMI send test (enable) */
    YX_MMI_TestInit();
#endif

#if 0  /* CAN driver test */
    YX_APP_CAN_TestInit();
#endif
}

