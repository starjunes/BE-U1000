/**
 * @file  source/app/stub/yx_app_mmi_test.c
 * @brief MMI 协议发送测试（使用 YX_MMI_DirSend 验证接口适配）
 */
#include "hal_include.h"
#include "BE_uart_drv.h"
#include "yx_mmi_type.h"
#include "yx_mmi_send.h"
#include "yx_mmi_com.h"

#define MMI_TEST_INTERVAL   _SECOND, 2   /* 每 2 秒发送一次 */

static INT8U s_test_tmr;
static INT32U s_send_count = 0;

/*******************************************************************
** 函数名:     _mmi_test_send
** 函数描述:   定时发送 MMI 测试帧（使用 YX_MMI_DirSend）
** 参数:       [in] para: 定时器参数
** 返回:       无
********************************************************************/
static void _mmi_test_send(void *para)
{
    (void)para;
    INT8U test_data = 10;  /* 链路维护时间 10 秒 */

    OS_StartTmr(s_test_tmr, MMI_TEST_INTERVAL);

    /* 使用 MMI 模块的 YX_MMI_DirSend 发送 */
    if (YX_MMI_DirSend(UP_PE_CMD_BEAT_REQ, &test_data, 1)) {
        s_send_count++;
        printf("[MMI_TEST] YX_MMI_DirSend(UP_PE_CMD_BEAT_REQ) #%u OK\r\n",
               (unsigned int)s_send_count);
    } else {
        printf("[MMI_TEST] YX_MMI_DirSend FAILED!\r\n");
    }
}

/*******************************************************************
** 函数名:     YX_MMI_TestInit
** 函数描述:   MMI 发送测试初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_MMI_TestInit(void)
{
    printf("\r\n[MMI_TEST] ===== MMI YX_MMI_DirSend Test =====\r\n");
    printf("[MMI_TEST] Target: UART_COM_1 (MMI channel)\r\n");
    printf("[MMI_TEST] Protocol: MMI frame via YX_MMI_DirSend()\r\n");
    printf("[MMI_TEST] Command: UP_PE_CMD_BEAT_REQ (0x0002)\r\n");
    printf("[MMI_TEST] Interval: 2 seconds\r\n");
    printf("[MMI_TEST] ==========================================\r\n\r\n");

    /* 打开 MMI 串口 */
    YX_MMI_CfgBaud(115200, UART_DATABIT_8, UART_STOPBIT_1, 0);

    s_send_count = 0;

    s_test_tmr = OS_CreateTmr(TSK_ID_APP, (void *)0, _mmi_test_send);
    OS_StartTmr(s_test_tmr, _SECOND, 2);

    printf("[MMI_TEST] Timer started, testing YX_MMI_DirSend...\r\n\r\n");
}
