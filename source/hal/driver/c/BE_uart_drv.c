/**
 *****************************************************************************
 *  @file       source/hal/driver/c/BE_uart_drv.c
 *  @brief      BE-U1000 UART driver (interrupt-driven, ring-buffered)
 *
 *              Ported from AC7840x ac_uart_drv.c.
 *              ARM APIs replaced with BE-U1000 SDK equivalents:
 *                GPIO_DRV_SetMuxModeSel → CRU_SetPinAF
 *                UART_DRV_*             → UART_* (bmcu_uart.h)
 *                AC_IRQ_*               → CLIC_* (basis_core_riscv.h)
 *****************************************************************************
 */
#include "hal_include.h"
#include "os_errman.h"
#include "yx_loopbuf.h"
#include "BE_uart_reg.h"
#include "BE_uart_drv.h"
#include "bmcu_uart.h"
#include "bmcu_cru.h"
#include "bmcu_dma.h"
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
    LOOP_BUF_T  rx_ring;        /* RX ring buffer */
    LOOP_BUF_T  tx_ring;        /* TX ring buffer */
    INT8U      *rx_buf;         /* RX ring buffer memory */
    INT8U      *tx_buf;         /* TX ring buffer memory */
    INT8U       use_dma;        /* 1 = DMA path, 0 = IT path */
    uint32_t    last_rx_dst;    /* Last known DMA RX dest addr (for sync) */
} UART_DEV_T;

static UART_DEV_T s_uart[UART_COM_MAX];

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

static void _uart_hw_init(const UART_TBL_T *p)
{
    (void)p;

    /* Exact same sequence as SDK bsp_serial_init() — verified working */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_UART0);
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);

    UART_DeInit(BSP_UART_INSTANCE);

    UART_InitStruct_TypeDef init;
    UART_StructInit(&init);
    init.BaudRate   = 115200UL;
    init.DataWidth  = UART_DATAWIDTH_8B;
    init.StopBits   = UART_STOP_1BIT;
    init.Parity     = UART_PARITY_NONE;
    init.Transfer9b = UART_TRANSFER_9B_DISABLE;
    init.CtrlFIFO   = DISABLE;
    UART_Init(BSP_UART_INSTANCE, &init);

    /* Enable RX interrupt at UART peripheral level */
    UART_EnableIT(BSP_UART_INSTANCE, UART_IT_RDA);

    /* Configure UART0 interrupt in CLIC (one-time) */
    static INT8U clic_done = 0;
    if (!clic_done) {
        clic_done = 1;
        CLIC_ConfigIRQ(CLIC_UART0_IRQn,
                       CLIC_INTATTR_MODE_MACHINE,
                       1U, 1U,
                       CLIC_INTATTR_SHV_VECTORED,
                       CLIC_INTATTR_TRIG_TYPE_LEVEL,
                       CLIC_INTATTR_TRIG_POL_P);
        CLIC_EnableIRQ(CLIC_UART0_IRQn);
    }
}

/* ====== DMA helpers ====== */

/**
 * @brief  Get DMA hardware handshake interface number for UART TX
 * @note   BE-U1000 DMA0: UART0=8, UART1=10, UART2=2, UART6=0
 */
static INT8U _uart_get_dma_tx_hs(INT8U com)
{
    switch (com) {
    case 0: return 8;    /* UART0 */
    case 1: return 10;   /* UART1 (reserved) */
    case 2: return 2;    /* UART2 (reserved) */
    case 6: return 0;    /* UART6 (reserved) */
    default: return 0;
    }
}

/**
 * @brief  Get DMA hardware handshake interface number for UART RX
 * @note   BE-U1000 DMA0: UART0=9, UART1=11, UART2=3, UART6=1
 */
static INT8U _uart_get_dma_rx_hs(INT8U com)
{
    switch (com) {
    case 0: return 9;    /* UART0 */
    case 1: return 11;   /* UART1 (reserved) */
    case 2: return 3;    /* UART2 (reserved) */
    case 6: return 1;    /* UART6 (reserved) */
    default: return 0;
    }
}

/**
 * @brief  Initialize DMA RX channel (UART RBR → ring buffer, auto-reload)
 * @return TRUE on success
 */
static BOOLEAN _uart_dma_rx_init(const UART_TBL_T *p, UART_DEV_T *dev)
{
    if (!p->dma_rx || !dev->rx_buf) return FALSE;

    DMA_Channels_TypeDef ch = (DMA_Channels_TypeDef)p->dma_rx;
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    DMA_DeInit(DMA0, ch);

    DMA_InitStruct_TypeDef init;
    DMA_StructInit(&init);

    /* Source: UART RBR (Receive Buffer Register) */
    init.SrcAddress              = UART_DMA_GetRegAddr(uart);
    init.SrcMode                 = DMA_MODE_NORMAL;
    init.SrcIncMode              = DMA_INC_MODE_NO_CHANGE;
    init.SrcTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.SrcBurstLength          = DMA_BURST_LENGTH_1;
    init.SrcLinkedListCtrl       = DISABLE;
    init.SrcHandshake            = DMA_HS_HARDWARE;
    init.SrcHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.SrcHWHandshakeInterface = _uart_get_dma_rx_hs(p->com);

    /* Destination: ring buffer (reload to same address for continuous RX) */
    init.DstAddress              = (uint32_t)dev->rx_buf;
    init.DstMode                 = DMA_MODE_AUTO_RELOAD;
    init.DstIncMode              = DMA_INC_MODE_INCREMENT;
    init.DstTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.DstBurstLength          = DMA_BURST_LENGTH_1;
    init.DstLinkedListCtrl       = DISABLE;
    init.DstHandshake            = DMA_HS_SOFTWARE;
    init.DstHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.DstHWHandshakeInterface = 0U;

    init.Direction               = DMA_DIR_PERIPH_TO_MEMORY;
    init.Priority                = DMA_PRIORITY_7;
    init.FIFOMode                = DMA_FIFO_MODE_0;
    init.LinkedListPointer       = 0x0UL;
    init.NbData                  = dev->cfg.rx_len;  /* Transfer entire ring buffer */

    DMA_Init(DMA0, ch, &init);

    /* Enable Block Transfer Complete interrupt */
    DMA_EnableIT_IntBlock(DMA0, ch);
    DMA_ClearIT_IntBlock(DMA0, ch);
    DMA_ClearIT_IntTfr(DMA0, ch);
    DMA_ClearIT_IntErr(DMA0, ch);

    /* Enable DMA0, then the channel */
    DMA_Enable(DMA0);
    DMA_EnableChannel(DMA0, ch);

    /* Track DMA write position for lazy sync */
    dev->last_rx_dst = (uint32_t)dev->rx_buf;

    return TRUE;
}

/**
 * @brief  Initialize DMA TX channel (ring buffer → UART THR, single-shot)
 * @note   Channel is configured but NOT enabled — enabled on demand when data available
 */
static BOOLEAN _uart_dma_tx_init(const UART_TBL_T *p, UART_DEV_T *dev)
{
    if (!p->dma_tx || !dev->tx_buf) return FALSE;

    DMA_Channels_TypeDef ch = (DMA_Channels_TypeDef)p->dma_tx;
    UART_TypeDef *uart = (UART_TypeDef *)p->uart;

    DMA_DeInit(DMA0, ch);

    DMA_InitStruct_TypeDef init;
    DMA_StructInit(&init);

    /* Source: ring buffer (single-shot from current read position) */
    init.SrcAddress              = (uint32_t)dev->tx_buf;
    init.SrcMode                 = DMA_MODE_NORMAL;
    init.SrcIncMode              = DMA_INC_MODE_INCREMENT;
    init.SrcTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.SrcBurstLength          = DMA_BURST_LENGTH_1;
    init.SrcLinkedListCtrl       = DISABLE;
    init.SrcHandshake            = DMA_HS_SOFTWARE;
    init.SrcHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.SrcHWHandshakeInterface = 0U;

    /* Destination: UART THR (Transmit Holding Register) */
    init.DstAddress              = UART_DMA_GetRegAddr(uart);
    init.DstMode                 = DMA_MODE_NORMAL;
    init.DstIncMode              = DMA_INC_MODE_NO_CHANGE;
    init.DstTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.DstBurstLength          = DMA_BURST_LENGTH_1;
    init.DstLinkedListCtrl       = DISABLE;
    init.DstHandshake            = DMA_HS_HARDWARE;
    init.DstHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.DstHWHandshakeInterface = _uart_get_dma_tx_hs(p->com);

    init.Direction               = DMA_DIR_MEMORY_TO_PERIPH;
    init.Priority                = DMA_PRIORITY_7;
    init.FIFOMode                = DMA_FIFO_MODE_0;
    init.LinkedListPointer       = 0x0UL;
    init.NbData                  = 1;  /* Will be updated by _dma_tx_start */

    DMA_Init(DMA0, ch, &init);

    /* Enable Block Transfer Complete interrupt */
    DMA_EnableIT_IntBlock(DMA0, ch);
    DMA_ClearIT_IntBlock(DMA0, ch);
    DMA_ClearIT_IntTfr(DMA0, ch);
    DMA_ClearIT_IntErr(DMA0, ch);

    return TRUE;
}

/**
 * @brief  Start DMA TX transfer from ring buffer
 * @note   Reads data from tx_ring, configures DMA, and kicks off the channel
 */
static void _dma_tx_start(INT8U com)
{
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
    if (!p || !p->dma_tx || !(dev->status & _OPEN)) return;

    /* Check how many bytes are pending in the TX ring buffer */
    INT32U avail = YX_UsedOfLoopBuffer_INT(&dev->tx_ring);
    if (avail == 0) {
        dev->status &= ~_SENDING;
        return;
    }

    /* Limit to ring buffer linear segment (from rptr to eptr) to avoid wrapping.
     * If data wraps, send just the first segment; the rest follows on next ISR. */
    INT32U linear = (INT32U)(dev->tx_ring.eptr - dev->tx_ring.rptr);
    INT32U len = (avail < linear) ? avail : linear;

    DMA_Channels_TypeDef ch = (DMA_Channels_TypeDef)p->dma_tx;

    /* Disable channel, re-init, re-enable */
    DMA_DisableChannel(DMA0, ch);
    DMA_ClearIT_IntBlock(DMA0, ch);

    DMA_DeInit(DMA0, ch);

    DMA_InitStruct_TypeDef init;
    DMA_StructInit(&init);

    /* Source: ring buffer read pointer, linear segment only */
    init.SrcAddress              = (uint32_t)dev->tx_ring.rptr;
    init.SrcMode                 = DMA_MODE_NORMAL;
    init.SrcIncMode              = DMA_INC_MODE_INCREMENT;
    init.SrcTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.SrcBurstLength          = DMA_BURST_LENGTH_1;
    init.SrcLinkedListCtrl       = DISABLE;
    init.SrcHandshake            = DMA_HS_SOFTWARE;
    init.SrcHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.SrcHWHandshakeInterface = 0U;

    /* Destination: UART THR (Transmit Holding Register) — no increment */
    init.DstAddress              = UART_DMA_GetRegAddr((UART_TypeDef *)p->uart);
    init.DstMode                 = DMA_MODE_NORMAL;
    init.DstIncMode              = DMA_INC_MODE_NO_CHANGE;
    init.DstTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.DstBurstLength          = DMA_BURST_LENGTH_1;
    init.DstLinkedListCtrl       = DISABLE;
    init.DstHandshake            = DMA_HS_HARDWARE;
    init.DstHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.DstHWHandshakeInterface = _uart_get_dma_tx_hs(p->com);

    init.Direction               = DMA_DIR_MEMORY_TO_PERIPH;
    init.Priority                = DMA_PRIORITY_7;
    init.FIFOMode                = DMA_FIFO_MODE_0;
    init.LinkedListPointer       = 0x0UL;
    init.NbData                  = len;

    DMA_Init(DMA0, ch, &init);

    DMA_EnableIT_IntBlock(DMA0, ch);
    DMA_ClearIT_IntBlock(DMA0, ch);

    DMA_Enable(DMA0);
    DMA_EnableChannel(DMA0, ch);

    /* Advance ring buffer read pointer (data will be read by DMA) */
    dev->tx_ring.rptr += len;
    if (dev->tx_ring.rptr >= dev->tx_ring.eptr) {
        dev->tx_ring.rptr = dev->tx_ring.bptr;
    }
    dev->tx_ring.used -= len;
}

/**
 * @brief  Combined DMA init: configures RX + TX DMA channels and CLIC
 */
static void _uart_dma_init(const UART_TBL_T *p, UART_DEV_T *dev)
{
    if (p->dma_rx) {
        _uart_dma_rx_init(p, dev);
    }
    if (p->dma_tx) {
        _uart_dma_tx_init(p, dev);
    }

    /* CLIC: DMA0 shared interrupt (one-time config) */
    static INT8U dma_clic_done = 0;
    if (!dma_clic_done) {
        dma_clic_done = 1;
        CLIC_ConfigIRQ(CLIC_DMA0_IRQn,
                       CLIC_INTATTR_MODE_MACHINE,
                       1U, 1U,
                       CLIC_INTATTR_SHV_VECTORED,
                       CLIC_INTATTR_TRIG_TYPE_LEVEL,
                       CLIC_INTATTR_TRIG_POL_P);
        CLIC_EnableIRQ(CLIC_DMA0_IRQn);
    }
}

/**
 * @brief  Sync DMA RX position to ring buffer wptr (lazy sync on read)
 * @note   Reads DMA current destination address, computes bytes received
 *         since last sync, advances ring buffer write pointer and used count.
 */
static void _uart_dma_rx_sync(INT8U com)
{
    UART_DEV_T *dev = &s_uart[com];
    const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);

    if (!p || !p->dma_rx || !dev->use_dma) return;
    if (!(dev->status & _OPEN)) return;

    DMA_Channels_TypeDef ch = (DMA_Channels_TypeDef)p->dma_rx;
    uint32_t cur_dst = DMA_GetDstAddress(DMA0, ch);
    uint32_t base   = (uint32_t)dev->rx_buf;
    uint32_t buf_sz = (uint32_t)dev->cfg.rx_len;

    /* Compute offset in buffer (0 .. buf_sz-1) */
    uint32_t cur_off  = cur_dst - base;
    uint32_t last_off = dev->last_rx_dst - base;

    /* Calculate new bytes received since last sync (handles wrap) */
    INT32U delta;
    if (cur_off >= last_off) {
        delta = cur_off - last_off;
    } else {
        /* DMA wrapped: (buf_sz - last_off) + cur_off */
        delta = (buf_sz - last_off) + cur_off;
    }

    if (delta == 0) return;

    /* Prevent overflow: if ring buffer would overrun, advance rptr to drop old data */
    if (delta > dev->rx_ring.memsize - dev->rx_ring.used) {
        INT32U overflow = delta - (dev->rx_ring.memsize - dev->rx_ring.used);
        dev->rx_ring.rptr += overflow;
        if (dev->rx_ring.rptr >= dev->rx_ring.eptr) {
            dev->rx_ring.rptr = dev->rx_ring.bptr + (dev->rx_ring.rptr - dev->rx_ring.eptr);
        }
        dev->rx_ring.used -= overflow;
    }

    /* Advance write pointer */
    dev->rx_ring.wptr += delta;
    while (dev->rx_ring.wptr >= dev->rx_ring.eptr) {
        dev->rx_ring.wptr -= (dev->rx_ring.eptr - dev->rx_ring.bptr);
    }
    dev->rx_ring.used += delta;

    dev->last_rx_dst = cur_dst;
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
    cfg.rx_len  = 256;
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

    /* Allocate ring buffers */
    if (!dev->rx_buf || dev->cfg.rx_len != cfg->rx_len) {
        if (dev->rx_buf) YX_DYM_Free(dev->rx_buf);
    }
    if (!dev->rx_buf) {
        dev->rx_buf = YX_DYM_Alloc(cfg->rx_len);
        if (!dev->rx_buf) return FALSE;
    }
    YX_InitLoopBuffer(&dev->rx_ring, dev->rx_buf, cfg->rx_len);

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

    /* Always init UART hardware (clock + UART_Init) */
    _uart_hw_init(p);

    /* DMA path: configure DMA channels on top.
     * TX: disable THRE IT (DMA handles TX).
     * RX: keep RDA IT enabled for Character Timeout detection;
     *      DMA handles data transfer via hardware handshake,
     *      RDA ISR skips reading RBR, Timeout ISR syncs DMA position. */
    if (p->dma_rx || p->dma_tx) {
        _uart_dma_init(p, dev);
        dev->use_dma = 1;
        UART_DisableIT((UART_TypeDef *)p->uart, UART_IT_THRE);
        /* RDA IT stays on — Char Timeout shares the same enable bit */
    } else {
        dev->use_dma = 0;
    }

    YX_MEMCPY(&dev->cfg, sizeof(dev->cfg), cfg, sizeof(UART_CFG_T));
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
        /* Disable and deinit DMA channels if active */
        if (dev->use_dma) {
            if (p->dma_tx) {
                DMA_DisableChannel(DMA0, (DMA_Channels_TypeDef)p->dma_tx);
                DMA_DeInit(DMA0, (DMA_Channels_TypeDef)p->dma_tx);
            }
            if (p->dma_rx) {
                DMA_DisableChannel(DMA0, (DMA_Channels_TypeDef)p->dma_rx);
                DMA_DeInit(DMA0, (DMA_Channels_TypeDef)p->dma_rx);
            }
        }
        _uart_pins_config(p, FALSE);
        UART_DeInit((UART_TypeDef *)p->uart);
    }

    if (dev->rx_buf) { YX_DYM_Free(dev->rx_buf); dev->rx_buf = 0; }
    if (dev->tx_buf) { YX_DYM_Free(dev->tx_buf); dev->tx_buf = 0; }

    YX_MEMSET(dev, 0, sizeof(*dev));
    return TRUE;
}

INT32S BE_UART_ReadChar(INT8U com)
{
    if (com >= UART_COM_MAX) return -1;
    UART_DEV_T *dev = &s_uart[com];
    if (!(dev->status & _OPEN)) return -1;

    /* Lazy sync: update ring buffer from DMA RX position before reading */
    if (dev->use_dma) {
        _uart_dma_rx_sync(com);
    }
    return YX_ReadLoopBuffer(&dev->rx_ring);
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
        if (dev->use_dma) {
            _dma_tx_start(com);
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
        if (dev->use_dma) {
            _dma_tx_start(com);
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

    /* Lazy sync: update ring buffer from DMA RX position before reading */
    if (dev->use_dma) {
        _uart_dma_rx_sync(com);
    }
    return YX_UsedOfLoopBuffer(&dev->rx_ring);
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

/* ====== UART0 ISR (registered in CLIC vector table as UART0_IRQHandler) ====== */
void __attribute__((interrupt)) UART0_IRQHandler(void)
{
    UART_TypeDef *uart = (UART_TypeDef *)BSP_UART_INSTANCE;

    /* Read IIR to identify interrupt source.
     * Reading IIR auto-clears RX interrupts on BE-U1000. */
    uint32_t iid = uart->IIR & UART_IIR_IID_Msk;

    switch (iid) {
    case UART_IIR_IID_RX_DATA_AVAILABLE:    /* 0x4 — FIFO has data */
        if (!s_uart[0].use_dma) {
            /* IT path: read from RBR into ring buffer */
            BE_UARTx_RxIRQHandler(0);
        }
        /* DMA path: RDA fires but DMA drains RBR via hardware handshake.
         *          Don't touch RBR — just return. Lightweight, ~0.17% CPU @115200bps. */
        break;
    case UART_IIR_IID_CHAR_TIMEOUT:         /* 0xC — 4 char-times idle after last byte */
        if (s_uart[0].use_dma) {
            /* DMA RX sync: line went idle → flush remaining DMA data to ring buffer */
            _uart_dma_rx_sync(0);
            /* Read one dummy byte to clear the timeout IIR flag.
             * If FIFO is empty (DMA already drained it), returns 0. */
            (void)UART_ReceiveData8b(uart);
        } else {
            BE_UARTx_RxIRQHandler(0);
        }
        break;
    case UART_IIR_IID_THR_EMPTY:            /* 0x2 */
        if (!s_uart[0].use_dma) {
            BE_UARTx_TxIRQHandler(0);
        }
        break;
    default:
        break;
    }
}

/* ====== DMA0 ISR (shared by all DMA channels, CLIC_DMA0_IRQn = 65) ====== */
void __attribute__((interrupt)) DMA0_IRQHandler(void)
{
    INT8U com;

    for (com = 0; com < UART_COM_MAX; com++) {
        UART_DEV_T *dev = &s_uart[com];
        if (!(dev->status & _OPEN) || !dev->use_dma) continue;

        const UART_TBL_T *p = BE_UART_GetRegTblInfo(com);
        if (!p) continue;

        /* RX DMA Block Transfer Complete (buffer full round) */
        if (p->dma_rx && DMA_IsActiveIT_IntBlock(DMA0, (DMA_Channels_TypeDef)p->dma_rx)) {
            DMA_ClearIT_IntBlock(DMA0, (DMA_Channels_TypeDef)p->dma_rx);
            /* Sync DMA position: DMA has written a full rx_len bytes */
            _uart_dma_rx_sync(com);
        }

        /* TX DMA Block Transfer Complete */
        if (p->dma_tx && DMA_IsActiveIT_IntBlock(DMA0, (DMA_Channels_TypeDef)p->dma_tx)) {
            DMA_ClearIT_IntBlock(DMA0, (DMA_Channels_TypeDef)p->dma_tx);

            /* TX done → clear sending flag */
            dev->status &= ~_SENDING;

            /* Check if more data queued in tx_ring, start next transfer */
            if (YX_UsedOfLoopBuffer_INT(&dev->tx_ring) > 0) {
                dev->status |= _SENDING;
                _dma_tx_start(com);
            }
        }
    }
}
