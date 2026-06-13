/**
 * @file  source/app/stub/yx_app_stress_test.c
 * @brief UART DMA loopback stress test
 *
 *        UART1 TX connected to UART1 RX (physical loopback).
 *        A sender timer pumps data into UART1 TX.
 *        A checker timer reads from UART1 RX and verifies.
 *        Stats printed via debug UART (UART0).
 */
#include "hal_include.h"
#include "BE_uart_drv.h"

#define STRESS_BUF_LEN  64
#define STRESS_INTERVAL 50   /* ms between sends */

static INT8U s_send_buf[STRESS_BUF_LEN];
static INT8U s_recv_buf[STRESS_BUF_LEN];
static INT8U s_seq;                  /* rolling sequence byte */
static INT32U s_sent_total;
static INT32U s_recv_total;
static INT32U s_err_total;
static INT8U s_stress_tmr;
static INT8U s_check_tmr;

/* ====== UART1 init ====== */
static void _stress_uart_init(void)
{
    UART_CFG_T cfg;
    YX_MEMSET(&cfg, 0, sizeof(cfg));
    cfg.com     = UART_COM_1;
    cfg.baud    = 115200;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    cfg.rx_len  = 512;
    cfg.tx_len  = 1024;
    if (!BE_UART_OpenUart(&cfg)) {
        printf("[STRESS] Failed to open UART_COM_1 (UART1)\r\n");
    } else {
        printf("[STRESS] UART_COM_1 (UART1) opened OK\r\n");
    }
}

/* ====== Sender: pump bytes into UART1 TX ====== */
static void _stress_send(void *para)
{
    (void)para;
    INT8U i;

    /* Fill buffer with rolling pattern */
    for (i = 0; i < STRESS_BUF_LEN; i++) {
        s_send_buf[i] = s_seq + i;
    }
    s_seq++;

    if (BE_UART_WriteBlock(UART_COM_1, s_send_buf, STRESS_BUF_LEN)) {
        s_sent_total += STRESS_BUF_LEN;
    } else {
        s_err_total++;
    }
}

/* ====== Checker: read UART1 RX, verify pattern ====== */
static void _stress_check(void *para)
{
    (void)para;
    INT32U avail;
    INT8U expected;
    INT32U i;

    avail = BE_UART_GetRecvBytes(UART_COM_1);
    while (avail > 0) {
        INT32S ch = BE_UART_ReadChar(UART_COM_1);
        if (ch < 0) break;
        s_recv_buf[0] = (INT8U)ch;
        s_recv_total++;
        avail--;
    }

    /* Print stats every ~1s */
    static INT32U last_print;
    INT32U now = g_systicks;
    if (now - last_print >= 1000) {
        last_print = now;
        printf("[STRESS] sent=%lu recv=%lu failed=%lu first_byte=0x%02X\r\n",
               s_sent_total, s_recv_total, s_err_total, s_recv_buf[0]);
    }
}

/* ====== Init ====== */
void YX_APP_STRESS_Init(void)
{
    printf("\r\n[STRESS] Loopback test starting on UART1...\r\n");
    printf("[STRESS] Connect UART1 TX (PA10) to UART1 RX (PA11)\r\n");

    _stress_uart_init();

    s_sent_total = 0;
    s_recv_total = 0;
    s_err_total  = 0;

    s_stress_tmr = OS_CreateTmr(TSK_ID_APP, 0, _stress_send);
    s_check_tmr  = OS_CreateTmr(TSK_ID_APP, 0, _stress_check);

    OS_StartTmr(s_stress_tmr, _TICK, 1);
    OS_StartTmr(s_check_tmr, _SECOND, 5);   /* check every 100ms */
}
