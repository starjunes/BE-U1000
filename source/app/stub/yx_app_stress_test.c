/**
 * @file  source/app/stub/yx_app_stress_test.c
 * @brief UART DMA loopback stress test — embed sequence number per packet
 *        Packet format (64 bytes):
 *          [0]     = packet sequence number (0..255, wraps)
 *          [1..63] = data pattern: 0x21 + (seq + i) % 94
 */
#include "hal_include.h"
#include "BE_uart_drv.h"
#include "bmcu_cru.h"
#include "bmcu_dma.h"

#define STRESS_BUF_LEN  64   /* One packet = 64 bytes (matches DMA rx_len) */
#define STRESS_INTERVAL 50   /* ms between sends */

static INT8U s_send_buf[STRESS_BUF_LEN];
static INT8U s_pkt_seq;          /* Packet sequence number to send next */

/* --- statistics --- */
static INT32U s_pkt_sent;        /* Total packets sent */
static INT32U s_pkt_recv;        /* Total packets received */
static INT32U s_pkt_lost;        /* Packets lost (detected by seq gap) */
static INT32U s_byte_err;        /* Byte-level mismatch within received packet */
static INT32U s_sync_err;        /* Sync lost / garbage bytes before valid packet */

/* --- receiver state --- */
static INT8U  s_rx_state;        /* 0 = hunt, 1 = collecting */
static INT8U  s_rx_pkt[STRESS_BUF_LEN];  /* RX packet assembly buffer */
static INT8U  s_rx_pos;          /* Write position in s_rx_pkt */
static INT8U  s_rx_last_seq;     /* Last valid packet seq received */
static INT8U  s_rx_seq_inited;   /* First packet received flag */

/* --- debug --- */
static INT8U s_first_sent[10];
static INT8U s_first_recv[10];
static INT8U s_sent_logged = 0;
static INT8U s_recv_logged = 0;
static INT8U s_printed = 0;

static INT8U s_stress_tmr;
static INT8U s_check_tmr;

/* ====== UART1 init ====== */
static void _stress_uart_init(void)
{
    UART_CFG_T cfg;
    YX_MEMSET(&cfg, 0, sizeof(cfg));
    cfg.com     = UART_COM_1;
    cfg.baud    = 921600;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    cfg.rx_len  = 64;     /* Match DMA block size */
    cfg.tx_len  = 1024;

    if (!BE_UART_OpenUart(&cfg)) {
        printf("[STRESS] Failed to open UART_COM_1\r\n");
        return;
    }

    printf("[STRESS] UART_COM_1 opened, rx_len=%u tx_len=%u\r\n",
           (unsigned)cfg.rx_len, (unsigned)cfg.tx_len);
}

/* ====== Sender: fill buffer with [seq | data] and fire ====== */
static void _stress_send(void *para)
{
    (void)para;
    INT8U i;

    s_send_buf[0] = s_pkt_seq;
    for (i = 1; i < STRESS_BUF_LEN; i++) {
        s_send_buf[i] = (INT8U)(0x21 + ((s_pkt_seq + i) % 94));
    }

    /* Log first packet for comparison */
    if (!s_sent_logged) {
        for (i = 0; i < 10; i++) {
            s_first_sent[i] = s_send_buf[i];
        }
        s_sent_logged = 1;
    }

    s_pkt_seq++;

    if (BE_UART_WriteBlock(UART_COM_1, s_send_buf, STRESS_BUF_LEN)) {
        s_pkt_sent++;
    }
    OS_StartTmr(s_stress_tmr, _TICK, 1);
}

/* ====== Receiver: validate one complete 64-byte packet ====== */
static void _stress_validate_pkt(INT8U *pkt, INT8U seq)
{
    INT8U i, expected;
    INT8U byte_errs = 0;

    /* Validate data bytes [1..63] */
    for (i = 1; i < STRESS_BUF_LEN; i++) {
        expected = (INT8U)(0x21 + ((seq + i) % 94));
        if (pkt[i] != expected) {
            byte_errs++;
        }
    }

    s_byte_err += byte_errs;

    if (byte_errs && s_byte_err <= 50) {
        printf("[STRESS] PKT seq=%u: %u byte errors\r\n",
               (unsigned)seq, (unsigned)byte_errs);
    }

    /* Detect lost packets via sequence gap */
    if (!s_rx_seq_inited) {
        s_rx_seq_inited = 1;
        s_rx_last_seq = seq;
    } else {
        INT8U gap = (INT8U)(seq - s_rx_last_seq - 1);  /* wraps correctly */
        if (gap != 0) {
            s_pkt_lost += (INT32U)gap;
            if (s_pkt_lost <= 10) {
                printf("[STRESS] LOST %u pkt(s): last_seq=%u cur_seq=%u\r\n",
                       (unsigned)gap, (unsigned)s_rx_last_seq, (unsigned)seq);
            }
        }
        s_rx_last_seq = seq;
    }
    s_pkt_recv++;
}

/* ====== Checker: drain RX → assemble packets → validate ====== */
static void _stress_check(void *para)
{
    (void)para;
    INT32U avail;

    avail = BE_UART_GetRecvBytes(UART_COM_1);
    while (avail > 0) {
        INT32S ch = BE_UART_ReadChar(UART_COM_1);
        if (ch < 0) break;

        INT8U b = (INT8U)ch;
        avail--;

        /* Log first 10 received bytes */
        if (!s_recv_logged) {
            s_first_recv[s_recv_logged] = b;
            s_recv_logged++;
            if (s_recv_logged >= 10) s_recv_logged = 10;
        }

        /* ── Packet receiver state machine ── */
        s_rx_pkt[s_rx_pos] = b;
        s_rx_pos++;

        if (s_rx_pos >= STRESS_BUF_LEN) {
            /* Got a full packet: byte[0] is the sequence number */
            s_rx_pos = 0;
            _stress_validate_pkt(s_rx_pkt, s_rx_pkt[0]);
        }
    }

    /* ── Periodic report (~1s interval) ── */
    static INT32U last_print;
    INT32U now = g_systicks;
    if (now - last_print >= 1000) {
        last_print = now;

        /* First packet data compare */
        if (s_sent_logged && !s_printed && s_pkt_recv > 0) {
            s_printed = 1;
            printf("[STRESS] --- FIRST PKT COMPARE ---\r\n");
            printf("[STRESS] SENT: ");
            for (INT8U k = 0; k < 10; k++) printf("%02X ", s_first_sent[k]);
            printf("\r\n");
            printf("[STRESS] RECV: ");
            for (INT8U k = 0; k < 10; k++) printf("%02X ", s_first_recv[k]);
            printf("\r\n");
            printf("[STRESS] -----------------------\r\n");
        }

        /* Core stats */
        printf("[STRESS] pkt_sent=%u pkt_recv=%u pkt_lost=%u byte_err=%u LSR=0x%02lX\r\n",
               (unsigned)s_pkt_sent, (unsigned)s_pkt_recv,
               (unsigned)s_pkt_lost, (unsigned)s_byte_err,
               UART1->LSR);

        /* Stall detection */
        static INT32U last_recv;
        if (s_pkt_recv > 0 && s_pkt_recv == last_recv && s_pkt_sent > 0) {
            printf("[STRESS] *** STALLED: no new packets received! ***\r\n");
        }
        last_recv = s_pkt_recv;
    }
}

/* ====== Init ====== */
void YX_APP_STRESS_Init(void)
{
    printf("\r\n[STRESS] DMA loopback test on UART1 (PA10/PA11)\r\n");
    printf("[STRESS] Packet: %u bytes [seq|63B_data]\r\n", (unsigned)STRESS_BUF_LEN);

    _stress_uart_init();

    s_pkt_sent  = 0;
    s_pkt_recv  = 0;
    s_pkt_lost  = 0;
    s_byte_err  = 0;
    s_sync_err  = 0;
    s_rx_pos    = 0;
    s_rx_seq_inited = 0;

    s_stress_tmr = OS_CreateTmr(TSK_ID_APP, 0, _stress_send);
    s_check_tmr  = OS_CreateTmr(TSK_ID_APP, 0, _stress_check);

    OS_StartTmr(s_stress_tmr, _SECOND, 1);   /* First send after 1s */
    OS_StartTmr(s_check_tmr, _TICK, 1);

    printf("[STRESS] Started. Timers: send=%u check=%u\r\n",
           (unsigned)s_stress_tmr, (unsigned)s_check_tmr);
}
