/**
 * @file  source/app/stub/yx_app_mmi_test.c
 * @brief MMI 串口发送测试（简化版，直接调用 UART 驱动）
 */
#include "hal_include.h"
#include "BE_uart_drv.h"

#define MMI_TEST_INTERVAL   _SECOND, 2   /* 每 2 秒发送一次 */
#define UART_COM_MMI        UART_COM_1   /* MMI 使用 UART1 */

static INT8U s_test_tmr;
static INT32U s_send_count = 0;

/* MMI 协议帧格式：
 * [0xAA 0x55] [长度L] [外设类型] [命令高] [命令低] [数据...] [校验和]
 */

/*******************************************************************
** 函数名:     _mmi_calc_checksum
** 函数描述:   计算 MMI 协议校验和
** 参数:       [in] data: 数据指针（从长度字节开始）
**             [in] len:  数据长度（不含帧头和校验）
** 返回:       校验和
********************************************************************/
static INT8U _mmi_calc_checksum(INT8U *data, INT16U len)
{
    INT16U i;
    INT8U sum = 0;
    for (i = 0; i < len; i++) {
        sum += data[i];
    }
    return sum;
}

/*******************************************************************
** 函数名:     _mmi_test_send
** 函数描述:   定时发送 MMI 测试帧
** 参数:       [in] para: 定时器参数
** 返回:       无
********************************************************************/
static void _mmi_test_send(void *para)
{
    (void)para;
    INT8U frame[16];
    INT8U idx = 0;

    OS_StartTmr(s_test_tmr, MMI_TEST_INTERVAL);

    /* 构造 MMI 协议帧：UP_PE_CMD_BEAT_REQ (0x0002) */
    frame[idx++] = 0xAA;           /* 帧头1 */
    frame[idx++] = 0x55;           /* 帧头2 */
    frame[idx++] = 0x05;           /* 长度：外设类型(1) + 命令(2) + 数据(1) + 校验(1) */
    frame[idx++] = 0x0E;           /* 外设类型：PE_TYPE_YXMMI */
    frame[idx++] = 0x00;           /* 命令高字节 */
    frame[idx++] = 0x02;           /* 命令低字节：UP_PE_CMD_BEAT_REQ */
    frame[idx++] = 0x0A;           /* 数据：链路维护时间 10 秒 */
    frame[idx++] = _mmi_calc_checksum(&frame[2], 5);  /* 校验和 */

    /* 发送数据 */
    if (BE_UART_WriteBlock(UART_COM_MMI, frame, idx)) {
        s_send_count++;
        printf("[MMI_TEST] Sent BEAT_REQ #%u, frame_len=%d\r\n",
               (unsigned int)s_send_count, idx);

        /* 打印帧内容 */
        printf("[MMI_TEST] Frame: ");
        for (INT8U i = 0; i < idx; i++) {
            printf("%02X ", frame[i]);
        }
        printf("\r\n");
    } else {
        printf("[MMI_TEST] Send failed! TX buffer full?\r\n");
    }

    /* 打印 TX 缓冲区状态 */
    INT32U tx_left = BE_UART_LeftOfSendbuf(UART_COM_MMI);
    printf("[MMI_TEST] TX buffer left: %u bytes\r\n\r\n", (unsigned int)tx_left);
}

/*******************************************************************
** 函数名:     YX_APP_MMI_TEST_Init
** 函数描述:   MMI 发送测试初始化
** 参数:       无
** 返回:       无
********************************************************************/
void YX_APP_MMI_TEST_Init(void)
{
    UART_CFG_T cfg;

    printf("\r\n[MMI_TEST] ===== MMI UART Send Test =====\r\n");
    printf("[MMI_TEST] Target: UART_COM_1 (MMI channel)\r\n");
    printf("[MMI_TEST] Protocol: MMI frame format\r\n");
    printf("[MMI_TEST] Command: UP_PE_CMD_BEAT_REQ (0x0002)\r\n");
    printf("[MMI_TEST] Interval: 2 seconds\r\n");
    printf("[MMI_TEST] ===================================\r\n\r\n");

    /* 配置 UART1 for MMI */
    cfg.com     = UART_COM_MMI;
    cfg.baud    = 115200;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    cfg.parity  = 0;  /* No parity */
    cfg.rx_fcm  = UART_FCM_NULL;
    cfg.tx_fcm  = UART_FCM_NULL;
    cfg.rx_len  = 512;
    cfg.tx_len  = 1024;

    if (BE_UART_OpenUart(&cfg)) {
        printf("[MMI_TEST] UART1 opened OK (115200 baud, 8N1)\r\n");
    } else {
        printf("[MMI_TEST] UART1 open FAILED!\r\n");
        return;
    }

    s_send_count = 0;

    s_test_tmr = OS_CreateTmr(TSK_ID_APP, (void *)0, _mmi_test_send);
    OS_StartTmr(s_test_tmr, _SECOND, 2);  /* 2 秒后开始 */

    printf("[MMI_TEST] Timer started, sending frames...\r\n\r\n");
}

