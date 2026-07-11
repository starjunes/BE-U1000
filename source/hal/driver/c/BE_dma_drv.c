/**
 *****************************************************************************
 *  @file       source/hal/driver/c/BE_dma_drv.c
 *  @brief      BE-U1000 DMA HAL driver — peripheral-agnostic channel management
 *
 *              All DMA register access goes through this layer.
 *              Upper layers (UART, I2C, SPI...) call BE_DMA_* APIs.
 *              Pattern: AC784x dma_drv.c
 *****************************************************************************
 */
#include "hal_include.h"
#include "bmcu_dma.h"
#include "bmcu_cru.h"
#include "be_u1000.h"
#include "BE_dma_drv.h"

/* ====== Internal defines ====== */
#define BE_DMA_MAX_CHN  8

/* ====== Registered channel table (indexed by logical com ID) ====== */
static BE_DMA_CHN_T *s_registered[BE_DMA_MAX_CHN];
static INT8U s_clic_done = 0;  /* bit0=DMA0 done, bit1=DMA1 done */

/* Helper: get DMA base pointer from instance index */
static DMA_TypeDef *_dma_base(INT8U inst)
{
    return (inst == 0) ? DMA0 : DMA1;
}

/* Lazy CLIC init: called on first use of a DMA instance */
static void _dma_ensure_clic(INT8U inst)
{
    INT8U bit = (INT8U)(1 << inst);
    if (s_clic_done & bit) return;
    s_clic_done |= bit;

    INT32U irqn = (inst == 0) ? CLIC_DMA0_IRQn : CLIC_DMA1_IRQn;
    CLIC_ConfigIRQ(irqn,
                   CLIC_INTATTR_MODE_MACHINE,
                   1U, 1U,
                   CLIC_INTATTR_SHV_VECTORED,
                   CLIC_INTATTR_TRIG_TYPE_LEVEL,
                   CLIC_INTATTR_TRIG_POL_P);
    CLIC_EnableIRQ(irqn);
}

/* ====== Public API ====== */

void BE_DMA_Register(INT8U com, BE_DMA_CHN_T *ch)
{
    if (com < BE_DMA_MAX_CHN) {
        s_registered[com] = ch;
    }
}

void BE_DMA_InitDrv(void)
{
    /* CLIC config happens lazily when first DMA channel is used.
     * Kept as a no-op entry point for OS init chain compatibility. */
}

void BE_DMA_InitRx(BE_DMA_CHN_T *ch, INT8U *rx_buf, INT32U rx_len)
{
    if (!ch || !ch->rx_ch || !rx_buf || !rx_len) return;

    /* DMA hw limit: BLOCK_TS is 8-bit, max 255 bytes per block */
    if (rx_len > 255) rx_len = 255;

    DMA_TypeDef *dma = _dma_base(ch->dma_inst);
    DMA_Channels_TypeDef dma_ch = (DMA_Channels_TypeDef)ch->rx_ch;

    _dma_ensure_clic(ch->dma_inst);

    /* SDK sequence: DeInit (no DisableChannel before it) */
    DMA_DeInit(dma, dma_ch);

    DMA_InitStruct_TypeDef init;
    DMA_StructInit(&init);

    /* Source: peripheral -> fixed address, hardware handshake */
    init.SrcAddress              = ch->periph_addr;
    init.SrcMode                 = DMA_MODE_NORMAL;
    init.SrcIncMode              = DMA_INC_MODE_NO_CHANGE;
    init.SrcTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.SrcBurstLength          = DMA_BURST_LENGTH_1;
    init.SrcLinkedListCtrl       = DISABLE;
    init.SrcHandshake            = DMA_HS_HARDWARE;
    init.SrcHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.SrcHWHandshakeInterface = (uint8_t)ch->rx_hs;

    /* Destination: memory -> incrementing address */
    init.DstAddress              = (uint32_t)rx_buf;
    init.DstIncMode              = DMA_INC_MODE_INCREMENT;
    init.DstTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.DstBurstLength          = DMA_BURST_LENGTH_1;
    init.DstLinkedListCtrl       = DISABLE;
    init.DstHandshake            = DMA_HS_HARDWARE;
    init.DstHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.DstHWHandshakeInterface = 0U;

    if (ch->isLink && ch->link_point) {
        /* Block chaining mode: LLI descriptors, normal (no auto-reload) */
        init.DstMode             = DMA_MODE_NORMAL;
        init.DstLinkedListCtrl   = ENABLE;
        init.LinkedListPointer   = (uint32_t)ch->link_point;
    } else {
        /* Auto-reload single buffer */
        init.DstMode             = DMA_MODE_AUTO_RELOAD;
        init.DstLinkedListCtrl   = DISABLE;
        init.LinkedListPointer   = 0x0UL;
    }

    init.Direction               = DMA_DIR_PERIPH_TO_MEMORY;
    init.Priority                = DMA_PRIORITY_7;
    init.FIFOMode                = DMA_FIFO_MODE_0;
    init.NbData                  = (uint32_t)rx_len;

    DMA_Init(dma, dma_ch, &init);

    DMA_DisableIT(dma, dma_ch);
    DMA_EnableIT(dma, dma_ch);

    DMA_Enable(dma);

    DMA_EnableIT_IntBlock(dma, dma_ch);

    /* Clear all pending interrupt flags */
    DMA_ClearIT_IntTfr(dma, dma_ch);
    DMA_ClearIT_IntBlock(dma, dma_ch);
    DMA_ClearIT_IntSrcTran(dma, dma_ch);
    DMA_ClearIT_IntDstTran(dma, dma_ch);
    DMA_ClearIT_IntErr(dma, dma_ch);

    /* Enable channel to start transfer */
    DMA_EnableChannel(dma, dma_ch);

    ch->last_rx_dst = (uint32_t)rx_buf;
}

void BE_DMA_InitTx(BE_DMA_CHN_T *ch, INT8U *tx_buf)
{
    if (!ch || !ch->tx_ch || !tx_buf) return;

    DMA_TypeDef *dma = _dma_base(ch->dma_inst);
    DMA_Channels_TypeDef dma_ch = (DMA_Channels_TypeDef)ch->tx_ch;

    _dma_ensure_clic(ch->dma_inst);
    DMA_DeInit(dma, dma_ch);

    DMA_InitStruct_TypeDef init;
    DMA_StructInit(&init);

    init.SrcAddress              = (uint32_t)tx_buf;
    init.SrcMode                 = DMA_MODE_NORMAL;
    init.SrcIncMode              = DMA_INC_MODE_INCREMENT;
    init.SrcTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.SrcBurstLength          = DMA_BURST_LENGTH_1;
    init.SrcLinkedListCtrl       = DISABLE;
    init.SrcHandshake            = DMA_HS_SOFTWARE;
    init.SrcHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.SrcHWHandshakeInterface = 0U;

    init.DstAddress              = ch->periph_addr;
    init.DstMode                 = DMA_MODE_NORMAL;
    init.DstIncMode              = DMA_INC_MODE_NO_CHANGE;
    init.DstTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.DstBurstLength          = DMA_BURST_LENGTH_1;
    init.DstLinkedListCtrl       = DISABLE;
    init.DstHandshake            = DMA_HS_HARDWARE;
    init.DstHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.DstHWHandshakeInterface = (uint8_t)ch->tx_hs;

    init.Direction               = DMA_DIR_MEMORY_TO_PERIPH;
    init.Priority                = DMA_PRIORITY_7;
    init.FIFOMode                = DMA_FIFO_MODE_0;
    init.LinkedListPointer       = 0x0UL;
    init.NbData                  = 1;

    DMA_Init(dma, dma_ch, &init);

    DMA_EnableIT_IntBlock(dma, dma_ch);
    DMA_ClearIT_IntBlock(dma, dma_ch);
    DMA_ClearIT_IntTfr(dma, dma_ch);
    DMA_ClearIT_IntErr(dma, dma_ch);
}

void BE_DMA_TxStart(BE_DMA_CHN_T *ch, LOOP_BUF_T *tx_ring)
{
    if (!ch || !ch->tx_ch || !tx_ring) return;

    INT32U avail = YX_UsedOfLoopBuffer_INT(tx_ring);
    if (avail == 0) return;

    INT32U linear = (INT32U)(tx_ring->eptr - tx_ring->rptr);
    INT32U len = (avail < linear) ? avail : linear;

    DMA_TypeDef *dma = _dma_base(ch->dma_inst);
    DMA_Channels_TypeDef dma_ch = (DMA_Channels_TypeDef)ch->tx_ch;

    DMA_DisableChannel(dma, dma_ch);
    DMA_ClearIT_IntBlock(dma, dma_ch);

    DMA_DeInit(dma, dma_ch);

    DMA_InitStruct_TypeDef init;
    DMA_StructInit(&init);

    init.SrcAddress              = (uint32_t)tx_ring->rptr;
    init.SrcMode                 = DMA_MODE_NORMAL;
    init.SrcIncMode              = DMA_INC_MODE_INCREMENT;
    init.SrcTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.SrcBurstLength          = DMA_BURST_LENGTH_1;
    init.SrcLinkedListCtrl       = DISABLE;
    init.SrcHandshake            = DMA_HS_SOFTWARE;
    init.SrcHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.SrcHWHandshakeInterface = 0U;

    init.DstAddress              = ch->periph_addr;
    init.DstMode                 = DMA_MODE_NORMAL;
    init.DstIncMode              = DMA_INC_MODE_NO_CHANGE;
    init.DstTransferWidth        = DMA_TR_WIDTH_8BITS;
    init.DstBurstLength          = DMA_BURST_LENGTH_1;
    init.DstLinkedListCtrl       = DISABLE;
    init.DstHandshake            = DMA_HS_HARDWARE;
    init.DstHWHandshakePolarity  = DMA_HS_POLARITY_HIGH;
    init.DstHWHandshakeInterface = (uint8_t)ch->tx_hs;

    init.Direction               = DMA_DIR_MEMORY_TO_PERIPH;
    init.Priority                = DMA_PRIORITY_7;
    init.FIFOMode                = DMA_FIFO_MODE_0;
    init.LinkedListPointer       = 0x0UL;
    init.NbData                  = len;

    DMA_Init(dma, dma_ch, &init);

    DMA_EnableIT_IntBlock(dma, dma_ch);
    DMA_ClearIT_IntBlock(dma, dma_ch);

    DMA_Enable(dma);
    DMA_EnableChannel(dma, dma_ch);

    tx_ring->rptr += len;
    if (tx_ring->rptr >= tx_ring->eptr) {
        tx_ring->rptr = tx_ring->bptr;
    }
    tx_ring->used -= len;
}

void BE_DMA_RxSync(BE_DMA_CHN_T *ch, INT8U *rx_buf, INT32U rx_len,
                   LOOP_BUF_T *rx_ring)
{
    if (!ch || !ch->rx_ch || !rx_buf || !rx_ring) return;

    DMA_TypeDef *dma = _dma_base(ch->dma_inst);
    DMA_Channels_TypeDef dma_ch = (DMA_Channels_TypeDef)ch->rx_ch;
    uint32_t cur_dst = DMA_GetDstAddress(dma, dma_ch);
    uint32_t base    = (uint32_t)rx_buf;
    uint32_t buf_sz  = (uint32_t)rx_len;

    uint32_t cur_off  = cur_dst - base;
    uint32_t last_off = ch->last_rx_dst - base;

    INT32U delta;
    if (cur_off >= last_off) {
        delta = cur_off - last_off;
    } else {
        delta = (buf_sz - last_off) + cur_off;
    }

    if (delta == 0) return;

    /* Overflow protection: advance rptr if needed */
    if (delta > rx_ring->memsize - rx_ring->used) {
        INT32U overflow = delta - (rx_ring->memsize - rx_ring->used);
        rx_ring->rptr += overflow;
        if (rx_ring->rptr >= rx_ring->eptr) {
            rx_ring->rptr = rx_ring->bptr + (rx_ring->rptr - rx_ring->eptr);
        }
        rx_ring->used -= overflow;
    }

    /* Advance write pointer */
    rx_ring->wptr += delta;
    while (rx_ring->wptr >= rx_ring->eptr) {
        rx_ring->wptr -= (rx_ring->eptr - rx_ring->bptr);
    }
    rx_ring->used += delta;

    ch->last_rx_dst = cur_dst;
}

void BE_DMA_DeInit(BE_DMA_CHN_T *ch)
{
    if (!ch) return;

    DMA_TypeDef *dma = _dma_base(ch->dma_inst);

    if (ch->tx_ch) {
        DMA_DisableChannel(dma, (DMA_Channels_TypeDef)ch->tx_ch);
        DMA_DeInit(dma, (DMA_Channels_TypeDef)ch->tx_ch);
    }
    if (ch->rx_ch) {
        DMA_DisableChannel(dma, (DMA_Channels_TypeDef)ch->rx_ch);
        DMA_DeInit(dma, (DMA_Channels_TypeDef)ch->rx_ch);
    }

    ch->tx_ch = 0;
    ch->rx_ch = 0;
    ch->last_rx_dst = 0;
}

/* ====== Common ISR handler (DMA0_IRQHandler / DMA1_IRQHandler call this) ====== */
static void _dma_isr(INT8U inst)
{
    DMA_TypeDef *dma = _dma_base(inst);
    INT8U i;

    for (i = 0; i < BE_DMA_MAX_CHN; i++) {
        BE_DMA_CHN_T *ch = s_registered[i];
        if (!ch || ch->dma_inst != inst) continue;

        /* RX DMA Block Transfer Complete */
        if (ch->rx_ch && DMA_IsActiveIT_IntBlock(dma, (DMA_Channels_TypeDef)ch->rx_ch)) {
            DMA_ClearIT_IntBlock(dma, (DMA_Channels_TypeDef)ch->rx_ch);
            if (ch->rx_done_cb) {
                ch->rx_done_cb(ch->com);
            }
        }

        /* TX DMA Block Transfer Complete */
        if (ch->tx_ch && DMA_IsActiveIT_IntBlock(dma, (DMA_Channels_TypeDef)ch->tx_ch)) {
            DMA_ClearIT_IntBlock(dma, (DMA_Channels_TypeDef)ch->tx_ch);
            if (ch->tx_done_cb) {
                ch->tx_done_cb(ch->com);
            }
        }
    }
}

void __attribute__((interrupt)) DMA0_IRQHandler(void) { _dma_isr(0); }
void __attribute__((interrupt)) DMA1_IRQHandler(void) { _dma_isr(1); }
