/**
 * @file  source/app/stub/yx_app_mmi_test.c
 * @brief MMI 协议发送测试（使用 YX_MMI_DirSend 验证接口适配）
 */
#include "hal_include.h"
#include "BE_uart_drv.h"
#include "yx_mmi_type.h"
#include "yx_mmi_send.h"
#include "yx_mmi_com.h"
#include "yx_mmi_extprotocol.h"

#define MMI_TEST_INTERVAL   _SECOND, 2

/* ============ Platform stubs for yx_mmi_extprotocol.c ============ */
/* Global variables */
INT8U g_gz_reced = 0;
INT8U s_ecall_status = 0;
INT8U s_an_status = 0;
INT32U temp_1f01_cnt = 0;
INT32U temp_1f01_print_tick = 0;
INT32U temp_1f01_last_cnt = 0;
INT32U temp_1f01_lost = 0;                /* 累计丢包数 */
INT8U s_wakeup_mpu = 0;

/* GPS status - defined in yx_mmi_extprotocol.h */

/* Function stubs */
void YX_POWER_MAN_SetGsmMode(INT8U mode) { (void)mode; }
void YX_NM_SetSleepflag(INT8U flag) { (void)flag; }
void YX_CAR_CTRL_UpdateFotaStatus(INT8U status) { (void)status; }
void YX_SetCallingSta(INT8U sta) { (void)sta; }
void YX_SetEcallSta(INT8U sta) { (void)sta; }
void YX_SetEcallMode(INT8U mode) { (void)mode; }
void YX_SetMICSta(INT8U sta) { (void)sta; }
void YX_SetSpkSta(INT8U sta) { (void)sta; }
void YX_BT_SetBtPara(INT8U *data, INT16U len) { (void)data; (void)len; }
char *YX_GetVersion(void) { return "BE-U1000-MMI"; }
void debug_printf_2_mpu(const char *fmt, ...) { (void)fmt; }
/* More extprotocol stubs */
void PP_DelAllPara(void) {}
void YX_BT_CtrlReq(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_BT_GetBtPara(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_BT_UpdateDataUpload(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_CAN_CTRL_TYPE_ChargeCtrl(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_CAN_CTRL_TYPE_GoCtrl(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_CAR_CTRL_TYPE_SetComand(INT8U type, INT8U *data, INT16U len) { (void)type; (void)data; (void)len; }
void YX_MMI_GzTestReqHdl(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_MMI_SetGsenReportPara(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_MMI_Sleep(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_MMI_Wakeup(INT16U cmd, INT8U *data, INT16U len) { (void)cmd; (void)data; (void)len; }
void YX_POWER_MAN_FastEnterStandby(void) {}

/* ============ MMI Test ============ */
static INT8U s_test_tmr;
static INT32U s_send_count = 0;

static void _mmi_test_send(void *para)
{
    (void)para;
    INT8U test_data = 10;

    OS_StartTmr(s_test_tmr, MMI_TEST_INTERVAL);

    if (YX_MMI_DirSend(UP_PE_CMD_BEAT_REQ, &test_data, 1)) {
        s_send_count++;
        printf("[MMI_TEST] YX_MMI_DirSend(BEAT_REQ) #%u OK\r\n", (unsigned int)s_send_count);
    } else {
        printf("[MMI_TEST] YX_MMI_DirSend FAILED!\r\n");
    }

    }

void YX_MMI_TestInit(void)
{
    printf("\r\n[MMI_TEST] ===== MMI DirSend + ExtProtocol Test =====\r\n");
    printf("[MMI_TEST] UART1 @ 921600, 1F01-1F03 handlers loaded\r\n");
    printf("[MMI_TEST] =============================================\r\n\r\n");

    YX_MMI_CfgBaud(921600, UART_DATABIT_8, UART_STOPBIT_1, 0);
    YX_MMI_InitRecv();
    YX_MMI_InitSend();
    YX_MMI_InitExtProtocol();

    s_send_count = 0;
    s_test_tmr = OS_CreateTmr(TSK_ID_APP, (void *)0, _mmi_test_send);
    OS_StartTmr(s_test_tmr, _SECOND, 2);

    printf("[MMI_TEST] Started - YX_MMI_DirSend every 2s\r\n\r\n");
}