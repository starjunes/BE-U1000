/**
 *****************************************************************************
 *  @file       source/hal/driver/c/BE_uart_drv.c
 *  @brief      BE-U1000 UART driver (IT or DMA, ring-buffered)
 *
 *              DMA concerns separated into BE_dma_drv.c — this file
 *              only calls BE_DMA_* APIs, never touches DMA registers.
 *              Pattern: AC784x ac_uart_drv.c → dma_drv.c
 *****************************************************************************
 */
#include "hal_include.h"
#include "os_errman.h"
#include "yx_loopbuf.h"
#include "BE_uart_reg.h"
#include "BE_uart_drv.h"
#include "BE_dma_drv.h"
#include "bmcu_dma.h"
#include "bmcu_uart.h"
#include "bmcu_cru.h"
#include "be_u1000.h"
#include "bsp.h"

/* ====== Internal defines ====== */
#define _OPEN           0x80
#define _SENDING        0x01
#define UART_RX_FIFO_SZ 16

/* ====== Per-UART state ====== */
typedef struct {
    INT8U       status;         /* _OPEN | _SENDING */
    UART_CFG_T  cfg;            /* Last opened config */
    LOOP_BUF_T  rx_ring;        /* RX ring buffer (app reads) */
    LOOP_BUF_T  tx_ring;        /* TX ring buffer */
    INT8U      *rx_buf;         /* DMA RX dest buffer 0 (128 bytes) */
    INT8U      *rx_buf2;        /* DMA RX dest buffer 1 (128 bytes) */
    INT8U      *rx_ring_buf;    /* RX ring buffer memory (separate, larger) */
    INT8U      *tx_buf;         /* TX ring buffer memory */
    BE_DMA_CHN_T dma;           /* DMA channel pair (0 = IT path) */
    DMA_LLI_TypeDef rx_lli[2];  /* LLI descriptors for RX block chain */
} UART_DEV_T;

static UART_DEV_T s_uart[UART_COM_MAX];

/* Forward declarations */
static INT32U _uart_get_clic_irqn(INT8U com);
static void   _uart_clk_enable(const UART_TBL_T *p);

/* ====== DMA callbacks ====== */

static void _uart_dma_tx_cb(INT8U com)
{
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return;

    /* TX done → clear sending flag */
    dev->status &= ~_SENDING;

    /* Check if more data queued, start next transfer */
    if (YX_UsedOfLoopBuffer_INT(&dev->tx_ring) > 0) {
        dev->status |= _SENDING;
        BE_DMA_TxStart(&dev->dma, &dev->tx_ring);
    }
}

static void _uart_dma_rx_cb(INT8U com)
{
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return;

    /* Block Complete: copy rx_buf (DMA) → rx_ring_buf (ring buffer) */
    YX_WriteBlockLoopBuffer(&dev->rx_ring, dev->rx_buf,
                            (INT16U)dev->cfg.rx_len);
}

/* ====== Helpers ====== */

static void _uart_pins_config(const UART_TBL_T *p, INT8U on)
{
    if (on) {
        CRU_SetPinAF(p->port, p->pin_tx, p->tx_af);
        CRU_SetPinAF(p->port, p->pin_rx, p->rx_af);
    } else {
        CRU_SetPinAF(p->port, p->pin_tx, 0);   /* AF0 = GPIO / disabled */
        CRU_SetPinAF(p->port, p->pin_rx, 0);
    }
}

static void _uart_hw_init(const UART_TBL_T *p, BOOLEAN use_dma, INT32U baud)
{
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    /* Enable UART clock */
    _uart_clk_enable(p);

    /* Reset UART to default state */
    UART_DeInit(uart);

    /* Configure UART parameters */
    UART_InitStruct_TypeDef init;
    UART_StructInit(&init);
    init.BaudRate   = baud;
    init.DataWidth  = UART_DATAWIDTH_8B;
    init.StopBits   = UART_STOP_1BIT;
    init.Parity     = UART_PARITY_NONE;
    init.Transfer9b = UART_TRANSFER_9B_DISABLE;
    init.CtrlFIFO   = DISABLE;
    init.TxFIFOThreshold = UART_TX_FIFO_EMPTY;
    init.RxFIFOThreshold = UART_RX_FIFO_CHAR_1;
    UART_Init(uart, &init);

    /* Configure DMA mode after UART_Init */
    if (use_dma) {
        /* Disable ELCOLR: LSR cleared on RBR read (required for DMA RX) */
        WRITE_REG(uart->IER, 0x0UL);
        UART_EnableFIFO(uart);
        UART_SetRxFIFOThresholdLevel(uart, UART_RX_FIFO_CHAR_1);
        UART_SetTxFIFOThresholdLevel(uart, UART_TX_FIFO_EMPTY);
        UART_DMA_SetMode(uart, UART_DMA_MODE1);
    }
}

/** Enable UART interrupts + CLIC config for IT mode (not called in DMA mode) */
static void _uart_enable_it(const UART_TBL_T *p)
{
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    /* CLIC: per-UART, one-time */
    static INT8U s_uart_clic_done = 0;
    INT8U bit = (INT8U)(1 << p->com);
    if (!(s_uart_clic_done & bit)) {
        s_uart_clic_done |= bit;
        CLIC_ConfigIRQ(_uart_get_clic_irqn(p->com),
                       CLIC_INTATTR_MODE_MACHINE,
                       1U, 1U,
                       CLIC_INTATTR_SHV_VECTORED,
                       CLIC_INTATTR_TRIG_TYPE_LEVEL,
                       CLIC_INTATTR_TRIG_POL_P);
        CLIC_EnableIRQ(_uart_get_clic_irqn(p->com));
    }

    UART_EnableIT(uart, UART_IT_RDA);
    UART_EnableIT(uart, UART_IT_THRE);
}

/* ====== UART hardware resource lookup (UART domain knowledge) ====== */

static INT32U _uart_get_clic_irqn(INT8U com)
{
    switch (com) {
    case 0: return CLIC_UART0_IRQn;
    case 1: return CLIC_UART1_IRQn;
    default: return 0;
    }
}

/** Enable UART + GPIO clocks for a given logical com.
 *  GPIO clock is derived from the CRU port in the registration table. */
static void _uart_clk_enable(const UART_TBL_T *p)
{
    switch (p->com) {
    case 0:
        CRU_APB0_EnableClock(CRU_APB0_PERIPH_UART0);
        break;
    case 1:
        CRU_APB0_EnableClock(CRU_APB0_PERIPH_UART1);
        break;
    default:
        break;
    }

    /* GPIO clock: infer APB bus from port */
    switch (p->port) {
    case CRU_PORT_A:
        CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);
        break;
    case CRU_PORT_B:
        CRU_APB1_EnableClock(CRU_APB1_PERIPH_GPIO1);
        break;
    default:
        break;
    }
}

/* ====== Handshake lookup (UART domain knowledge) ====== */


static INT32U _uart_get_dma_tx_hs(INT8U com)
{
    switch (com) {
    case 0: return 8;    /* UART0 */
    case 1: return 10;   /* UART1 (reserved) */
    case 2: return 2;    /* UART2 (reserved) */
    case 6: return 0;    /* UART6 (reserved) */
    default: return 0;
    }
}

static INT32U _uart_get_dma_rx_hs(INT8U com)
{
    switch (com) {
    case 0: return 9;    /* UART0 */
    case 1: return 11;   /* UART1 (reserved) */
    case 2: return 3;    /* UART2 (reserved) */
    case 6: return 1;    /* UART6 (reserved) */
    default: return 0;
    }
}

/* ====== Public API ====== */

void BE_UART_InitDrv(void)
{
    YX_MEMSET(&s_uart, 0, sizeof(s_uart));

    /* Open debug UART by default if EN_DEBUG enabled */
#if EN_DEBUG > 0
    UART_CFG_T cfg;
    YX_MEMSET(&cfg, 0, sizeof(cfg));
    cfg.com     = UART_COM_0;
    cfg.baud    = 115200;
    cfg.databit = UART_DATABIT_8;
    cfg.stopbit = UART_STOPBIT_1;
    cfg.rx_len  = 128;
    cfg.tx_len  = 1024;
    BE_UART_OpenUart(&cfg);
#endif
}

BOOLEAN BE_UART_OpenUart(UART_CFG_T *cfg)
{
    OS_ASSERT(cfg && cfg->com < UART_COM_MAX, FALSE);
    OS_ASSERT(cfg->tx_len && cfg->rx_len, FALSE);

    INT8U com = (INT8U)cfg->com;
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p || !p->enable) return FALSE;

    UART_DEV_T *dev = &s_uart[com];

    /* If already open, close first */
    if (dev->status & _OPEN) {
        BE_UART_CloseUart(com);
    }

    /* Allocate DMA RX buffer 0 (size = cfg.rx_len) */
    if (!dev->rx_buf || dev->cfg.rx_len != cfg->rx_len) {
        if (dev->rx_buf) { YX_DYM_Free(dev->rx_buf); dev->rx_buf = 0; }
    }
    if (!dev->rx_buf) {
        dev->rx_buf = YX_DYM_Alloc(cfg->rx_len);
        if (!dev->rx_buf) return FALSE;
    }

    /* Allocate ring buffer (separate, larger than DMA buffer) */
    if (!dev->rx_ring_buf) {
        dev->rx_ring_buf = YX_DYM_Alloc(cfg->rx_len * 8);  /* 8x DMA size */
        if (!dev->rx_ring_buf) return FALSE;
    }
    YX_InitLoopBuffer(&dev->rx_ring, dev->rx_ring_buf, cfg->rx_len * 8);

    if (!dev->tx_buf || dev->cfg.tx_len != cfg->tx_len) {
        if (dev->tx_buf) YX_DYM_Free(dev->tx_buf);
    }
    if (!dev->tx_buf) {
        dev->tx_buf = YX_DYM_Alloc(cfg->tx_len);
        if (!dev->tx_buf) return FALSE;
    }
    YX_InitLoopBuffer(&dev->tx_ring, dev->tx_buf, cfg->tx_len);

    /* Configure pins */
    _uart_pins_config(p, TRUE);

    /* Save config BEFORE any init (needed for rx_len/tx_len) */
    YX_MEMCPY(&dev->cfg, sizeof(dev->cfg), cfg, sizeof(UART_CFG_T));

    /* ── DMA channel shared config (BEFORE UART init to avoid missing handshakes) ── */
    if (p->dma_rx != DMA_CH_NONE || p->dma_tx != DMA_CH_NONE) {
        YX_MEMSET(&dev->dma, 0, sizeof(dev->dma));
        dev->dma.dma_inst    = (INT8U)p->dma_inst;
        dev->dma.periph_addr = UART_DMA_GetRegAddr((UART_TypeDef *)p->uart);
        dev->dma.com         = com;
        dev->dma.tx_done_cb  = _uart_dma_tx_cb;
        dev->dma.rx_done_cb  = _uart_dma_rx_cb;
        BE_DMA_Register(com, &dev->dma);
    }

    /* ── RX DMA: configure channel + block chain LLI ── */
    if (p->dma_rx != DMA_CH_NONE) {
        dev->dma.rx_ch = (INT32U)p->dma_rx;
        dev->dma.rx_hs = _uart_get_dma_rx_hs(com);

        /* Allocate second RX buffer (DMA block max 255 bytes) for block chain */
        {
            INT32U rx_len = (INT32U)dev->cfg.rx_len;
            INT32U blk_sz = (rx_len > 255) ? 255 : rx_len;  /* DMA hw limit: BLOCK_TS = 8-bit */
            if (!dev->rx_buf2 || dev->cfg.rx_len != cfg->rx_len) {
                if (dev->rx_buf2) { YX_DYM_Free(dev->rx_buf2); dev->rx_buf2 = 0; }
            }
            if (!dev->rx_buf2) {
                dev->rx_buf2 = YX_DYM_Alloc(blk_sz);
            }

            /* Set up LLI descriptors for RX block chain */
            if (dev->rx_buf2) {
                uint32_t periph = dev->dma.periph_addr;
                dev->rx_lli[0].SAR  = periph;
                dev->rx_lli[0].DAR  = (uint32_t)dev->rx_buf2;
                dev->rx_lli[0].LLP  = (uint32_t)&dev->rx_lli[1];
                dev->rx_lli[0].CTL0 = (DMA_DIR_PERIPH_TO_MEMORY |
                                       (DMA_BURST_LENGTH_1 << DMA_CH_CTL0_SRC_MSIZE_Pos) |
                                       (DMA_BURST_LENGTH_1 << DMA_CH_CTL0_DST_MSIZE_Pos) |
                                       (DMA_INC_MODE_NO_CHANGE << DMA_CH_CTL0_SINC_Pos) |
                                       (DMA_INC_MODE_INCREMENT << DMA_CH_CTL0_DINC_Pos) |
                                       (DMA_TR_WIDTH_8BITS << DMA_CH_CTL0_STW_Pos) |
                                       (DMA_TR_WIDTH_8BITS << DMA_CH_CTL0_DTW_Pos));
                dev->rx_lli[0].CTL1 = (blk_sz << DMA_CH_CTL1_BLOCK_TS_Pos);
                dev->rx_lli[1].SAR  = periph;
                dev->rx_lli[1].DAR  = (uint32_t)dev->rx_buf;
                dev->rx_lli[1].LLP  = (uint32_t)&dev->rx_lli[0];
                dev->rx_lli[1].CTL0 = dev->rx_lli[0].CTL0;
                dev->rx_lli[1].CTL1 = (blk_sz << DMA_CH_CTL1_BLOCK_TS_Pos);

                dev->dma.isLink     = 1;
                dev->dma.link_point = (INT8U *)&dev->rx_lli[0];
            }
        }

        BE_DMA_InitRx(&dev->dma, dev->rx_buf, dev->cfg.rx_len);
    }

    /* ── TX DMA: configure channel ── */
    if (p->dma_tx != DMA_CH_NONE) {
        dev->dma.tx_ch = (INT32U)p->dma_tx;
        dev->dma.tx_hs = _uart_get_dma_tx_hs(com);
        BE_DMA_InitTx(&dev->dma, dev->tx_buf);
    }

    /* Init UART hardware AFTER DMA config — enable FIFO if using DMA */
    BOOLEAN use_dma = (p->dma_rx != DMA_CH_NONE || p->dma_tx != DMA_CH_NONE);
    _uart_hw_init(p, use_dma, cfg->baud);

    /* ── CLIC: always configure (DMA RX needs char timeout, IT paths need data IRQ) ── */
    {
        static INT8U s_clic_done = 0;
        INT8U bit = (INT8U)(1 << com);
        if (!(s_clic_done & bit)) {
            s_clic_done |= bit;
            CLIC_ConfigIRQ(_uart_get_clic_irqn(com),
                           CLIC_INTATTR_MODE_MACHINE,
                           1U, 1U,
                           CLIC_INTATTR_SHV_VECTORED,
                           CLIC_INTATTR_TRIG_TYPE_LEVEL,
                           CLIC_INTATTR_TRIG_POL_P);
            CLIC_EnableIRQ(_uart_get_clic_irqn(com));
        }
    }

    /* ── Enable RX IT (DMA mode needs it for char timeout flush) ── */
    UART_EnableIT((UART_TypeDef *)p->uart, UART_IT_RDA);
    if (p->dma_tx == DMA_CH_NONE) {
        UART_EnableIT((UART_TypeDef *)p->uart, UART_IT_THRE);
    } else {
        UART_DisableIT((UART_TypeDef *)p->uart, UART_IT_THRE);
    }

    dev->status = _OPEN;

    return TRUE;
}

BOOLEAN BE_UART_CloseUart(INT8U com)
{
    if (com >= UART_COM_MAX) return FALSE;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return FALSE;

    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (p) {
        BE_DMA_DeInit(&dev->dma);
        _uart_pins_config(p, FALSE);
        UART_DeInit((UART_TypeDef *)p->uart);
    }

    if (dev->rx_buf)      { YX_DYM_Free(dev->rx_buf); dev->rx_buf = 0; }
    if (dev->rx_buf2)     { YX_DYM_Free(dev->rx_buf2); dev->rx_buf2 = 0; }
    if (dev->rx_ring_buf) { YX_DYM_Free(dev->rx_ring_buf); dev->rx_ring_buf = 0; }
    if (dev->tx_buf)      { YX_DYM_Free(dev->tx_buf); dev->tx_buf = 0; }

    YX_MEMSET(dev, 0, sizeof(*dev));
    return TRUE;
}

INT32S BE_UART_ReadChar(INT8U com)
{
    if (com >= UART_COM_MAX) return -1;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return -1;

    /* DMA callback copies data; ring buffer already has available bytes */
    return YX_ReadLoopBuffer(&dev->rx_ring_buf);
}

BOOLEAN BE_UART_WriteChar(INT8U com, INT8U data)
{
    if (com >= UART_COM_MAX) return FALSE;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return FALSE;

    YX_WriteLoopBuffer(&dev->tx_ring, data);

    /* Kick TX if not already sending */
    OS_ENTER_CRITICAL();
    if (!(dev->status & _SENDING)) {
        dev->status |= _SENDING;
        if (dev->dma.tx_ch) {
            BE_DMA_TxStart(&dev->dma, &dev->tx_ring);
        } else {
            BE_UARTx_TxIRQHandler(com);
        }
    }
    OS_EXIT_CRITICAL();
    return TRUE;
}

BOOLEAN BE_UART_WriteBlock(INT8U com, INT8U *sptr, INT16U slen)
{
    if (!sptr || !slen) return FALSE;
    if (com >= UART_COM_MAX) return FALSE;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return FALSE;

    YX_WriteBlockLoopBuffer(&dev->tx_ring, sptr, slen);

    OS_ENTER_CRITICAL();
    if (!(dev->status & _SENDING)) {
        dev->status |= _SENDING;
        if (dev->dma.tx_ch) {
            BE_DMA_TxStart(&dev->dma, &dev->tx_ring);
        } else {
            BE_UARTx_TxIRQHandler(com);
        }
    }
    OS_EXIT_CRITICAL();
    return TRUE;
}

INT32U BE_UART_GetRecvBytes(INT8U com)
{
    if (com >= UART_COM_MAX) return 0;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return 0;

    /* DMA callback copies data; ring buffer already has available bytes */
    return YX_UsedOfLoopBuffer(&dev->rx_ring);
}

INT32U BE_UART_LeftOfSendbuf(INT8U com)
{
    if (com >= UART_COM_MAX) return 0;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return 0;

    return YX_LeftOfLoopBuffer(&dev->tx_ring);
}

UART_CFG_T *BE_UART_GetLastCfg(INT8U com)
{
    if (com >= UART_COM_MAX) return 0;
    UART_DEV_T *dev = &s_uart[com];
    if (!dev->cfg.tx_len) return 0;
    return &dev->cfg;
}

/* ====== ISR handlers (called from UART0_IRQHandler) ====== */

void BE_UARTx_TxIRQHandler(INT8U com)
{
    if (com >= UART_COM_MAX) return;
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p) return;
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    INT32S ch = YX_ReadLoopBuffer_INT(&dev->tx_ring);
    if (ch >= 0) {
        /* Re-enable THRE IT (may have been disabled when buffer was empty) */
        UART_EnableIT(uart, UART_IT_THRE);
        /* Wait for THR empty, then send */
        while (!(UART_GetLineStatus(uart) & UART_LINE_STATUS_THRE));
        UART_TransmitData8b(uart, (INT8U)ch);
    } else {
        /* TX ring buffer empty → stop sending */
        dev->status &= ~_SENDING;
        /* Disable TX interrupt to avoid spinning */
        UART_DisableIT(uart, UART_IT_THRE);
    }
}

void BE_UARTx_RxIRQHandler(INT8U com)
{
    if (com >= UART_COM_MAX) return;
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p) return;
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    /* Drain RX FIFO */
    while (UART_GetLineStatus(uart) & UART_LINE_STATUS_DR) {
        INT8U data = UART_ReceiveData8b(uart);
        YX_WriteLoopBuffer_INT(&dev->rx_ring, data);
    }
}

/* ====== Common UART ISR (per-UART CLIC vectors call this with com index) ====== */
static void _uart_isr(INT8U com)
{
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p || !(dev->status & _OPEN)) return;

    UART_TypeDef *uart = (UART_TypeDef *)p->uart;
    uint32_t iid = uart->IIR & UART_IIR_IID_Msk;

    switch (iid) {
    case UART_IIR_IID_RX_DATA_AVAILABLE:
    case UART_IIR_IID_CHAR_TIMEOUT:
        if (!dev->dma.rx_ch) {
            BE_UARTx_RxIRQHandler(com);
        } else {
            /* DMA RX mode: read RBR to clear IRQ, put in ring buffer */
            while (uart->LSR & UART_LSR_DR) {
                INT8U ch = (INT8U)(uart->RBR & 0xFF);
                YX_WriteLoopBuffer(&dev->rx_ring, ch);
            }
        }
        break;
    case UART_IIR_IID_THR_EMPTY:
        if (!dev->dma.tx_ch) {
            BE_UARTx_TxIRQHandler(com);
        }
        break;
    default:
        break;
    }
}

void __attribute__((interrupt)) UART0_IRQHandler(void) { _uart_isr(0); }
void __attribute__((interrupt)) UART1_IRQHandler(void) { _uart_isr(1); }
