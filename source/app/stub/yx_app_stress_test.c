/**
 * @file  source/app/stub/yx_app_stress_test.c
 * @brief UART DMA loopback stress test
 */
#include "hal_include.h"
#include "BE_uart_drv.h"
#include "bmcu_cru.h"
#include "bmcu_dma.h"

#define STRESS_BUF_LEN  64   /* Match 16:34 working config */
#define STRESS_INTERVAL 50   /* ms between sends */

static INT8U s_send_buf[STRESS_BUF_LEN];
static INT8U s_recv_buf[STRESS_BUF_LEN];
static INT8U s_seq;
static INT32U s_sent_total;
static INT32U s_recv_total;
static INT32U s_err_total;
static INT8U s_stress_tmr;
static INT8U s_check_tmr;
static INT8U s_first_sent[10];  /* First 10 bytes sent */
static INT8U s_first_recv[10];  /* First 10 bytes received */
static INT8U s_sent_logged = 0;
static INT8U s_recv_logged = 0;
static INT8U s_printed = 0;

/* ====== UART1 init ====== */
static void _stress_uart_init(void)
{
    UART_CFG_T cfg;
    YX_MEMSET(&cfg, 0, sizeof(cfg));
    cfg.com     = UART_COM_1;
    cfg.baud    = 921600;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    cfg.rx_len  = 64;     /* Match STRESS_BUF_LEN */
    cfg.tx_len  = 1024;

    /* Dump registers BEFORE init */
    printf("[STRESS] === UART1 before init ===\r\n");
    printf("[STRESS] PCLK0EN=0x%08lX IOAFCR1=0x%08lX\r\n",
           CRU->PCLK0EN, CRU->IOAFCR1);
    printf("[STRESS] UART1 LSR=0x%02lX IID=0x%02lX\r\n",
           UART1->LSR, UART1->IIR & 0xFF);

    if (!BE_UART_OpenUart(&cfg)) {
        printf("[STRESS] Failed to open UART_COM_1\r\n");
        return;
    }

    /* Dump registers AFTER init */
    printf("[STRESS] === UART1 after init ===\r\n");
    printf("[STRESS] IOAFCR1=0x%08lX LSR=0x%02lX IID=0x%02lX\r\n",
           CRU->IOAFCR1, UART1->LSR, UART1->IIR & 0xFF);
    printf("[STRESS] DMA CH3 SAR=0x%08lX DAR=0x%08lX CFG0=0x%08lX CFG1=0x%08lX CTL0=0x%08lX CTL1=0x%08lX\r\n",
           DMA0->CH[DMA_CH3].SAR, DMA0->CH[DMA_CH3].DAR,
           DMA0->CH[DMA_CH3].CFG0, DMA0->CH[DMA_CH3].CFG1,
           DMA0->CH[DMA_CH3].CTL0, DMA0->CH[DMA_CH3].CTL1);
    printf("[STRESS] DMA CH4 SAR=0x%08lX DAR=0x%08lX CFG0=0x%08lX CFG1=0x%08lX\r\n",
           DMA0->CH[DMA_CH4].SAR, DMA0->CH[DMA_CH4].DAR,
           DMA0->CH[DMA_CH4].CFG0, DMA0->CH[DMA_CH4].CFG1);
    printf("[STRESS] DMA0 CFG=0x%08lX CH_EN=0x%08lX RAW_BLOCK=0x%08lX\r\n",
           DMA0->MSC.CFG, DMA0->MSC.CH_EN, DMA0->INT.RAW_BLOCK);
    printf("[STRESS] UART_COM_1 opened OK\r\n");
}

/* ====== Sender: pump bytes into UART1 TX ====== */
/* Data pattern: printable ASCII '!' (0x21) to '~' (0x7E), 94 chars, cyclic */
static void _stress_send(void *para)
{
    (void)para;
    INT8U i;

    for (i = 0; i < STRESS_BUF_LEN; i++) {
        s_send_buf[i] = 0x21 + ((s_seq + i) % 94);
    }

    /* Log first send for comparison */
    if (!s_sent_logged) {
        for (i = 0; i < 10; i++) {
            s_first_sent[i] = s_send_buf[i];
        }
        s_sent_logged = 1;
    }

    s_seq++;

    if (BE_UART_WriteBlock(UART_COM_1, s_send_buf, STRESS_BUF_LEN)) {
        s_sent_total += STRESS_BUF_LEN;
    } else {
        s_err_total++;
    }
    OS_StartTmr(s_stress_tmr, _TICK, 1);
}

/* ====== Checker: read UART1 RX ====== */
static void _stress_check(void *para)
{
    (void)para;
    INT32U avail;
    static INT8U expected_seq = 0;
    static INT8U expected_offset = 0;

    avail = BE_UART_GetRecvBytes(UART_COM_1);
    while (avail > 0) {
        INT32S ch = BE_UART_ReadChar(UART_COM_1);
        if (ch < 0) break;

        INT8U received = (INT8U)ch;

        /* Log first 10 received bytes */
        if (!s_recv_logged && s_recv_total < 10) {
            s_first_recv[s_recv_total] = received;
            if (s_recv_total == 9) s_recv_logged = 1;
        }

        INT8U expected = 0x21 + ((expected_seq + expected_offset) % 94);

        if (received != expected) {
            s_err_total++;
            if (s_err_total <= 5) {
                printf("[STRESS] ERR#%lu at byte %lu: got '%c'(0x%02X) expected '%c'(0x%02X)\r\n",
                       s_err_total, s_recv_total,
                       (received >= 0x20 && received <= 0x7E) ? received : '.', received,
                       (expected >= 0x20 && expected <= 0x7E) ? expected : '.', expected);
            }
        }

        s_recv_total++;
        avail--;

        expected_offset++;
        if (expected_offset >= STRESS_BUF_LEN) {
            expected_offset = 0;
            expected_seq++;
        }
    }

    /* Print stats every ~1s */
    static INT32U last_print;
    INT32U now = g_systicks;
    if (now - last_print >= 1000) {
        last_print = now;

        /* Print first 10 sent vs first 10 received for comparison */
        if (s_sent_logged && s_recv_logged && !s_printed) {
            s_printed = 1;
            printf("[STRESS] --- DATA COMPARE ---\r\n");
            printf("[STRESS] SENT: ");
            for (INT8U k = 0; k < 10; k++) printf("%02X ", s_first_sent[k]);
            printf("\r\n");
            printf("[STRESS] RECV: ");
            for (INT8U k = 0; k < 10; k++) printf("%02X ", s_first_recv[k]);
            printf("\r\n");
            printf("[STRESS] -------------------\r\n");
        }

        printf("[STRESS] sent=%lu recv=%lu err=%lu LSR=0x%02lX\r\n",
               s_sent_total, s_recv_total, s_err_total, UART1->LSR);
    }
}

/* ====== Init ====== */
void YX_APP_STRESS_Init(void)
{
    printf("\r\n[STRESS] Loopback test on UART1 (PA10/PA11)\r\n");

    _stress_uart_init();

    s_sent_total = 0;
    s_recv_total = 0;
    s_err_total  = 0;

    s_stress_tmr = OS_CreateTmr(TSK_ID_APP, 0, _stress_send);
    s_check_tmr  = OS_CreateTmr(TSK_ID_APP, 0, _stress_check);

    OS_StartTmr(s_stress_tmr, _SECOND, 1);   /* Match 16:34: first send after 500ms */
    OS_StartTmr(s_check_tmr, _TICK, 1);

    printf("[STRESS] Timers started\r\n");
}
