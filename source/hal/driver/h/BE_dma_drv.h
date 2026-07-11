/**
 *****************************************************************************
 *  @file       source/hal/driver/h/BE_dma_drv.h
 *  @brief      BE-U1000 DMA HAL driver — peripheral-agnostic DMA channel management
 *
 *              Separates DMA concerns from UART driver.
 *              Pattern: AC784x dma_drv.c → ac_uart_drv.c
 *****************************************************************************
 */
#ifndef BE_DMA_DRV_H
#define BE_DMA_DRV_H

#include "os_type.h"
#include "yx_loopbuf.h"

/* ====== DMA event callback ====== */
typedef void (*BE_DMA_Callback)(INT8U com);

/* ====== DMA channel pair (TX + RX for one peripheral, e.g. one UART) ====== */
typedef struct {
    INT32U    tx_ch;          /* DMA_CH0..CH7, 0 = unused */
    INT32U    rx_ch;          /* DMA_CH0..CH7, 0 = unused */
    INT32U    tx_hs;          /* Hardware handshake number */
    INT32U    rx_hs;
    uint32_t  periph_addr;    /* Peripheral DMA reg addr (UART_DMA_GetRegAddr result) */
    uint32_t  last_rx_dst;    /* RX sync: last known DMA dest address */
    INT8U     com;            /* Logical channel ID for callback */
    INT8U     dma_inst;       /* DMA instance: 0 = DMA0, 1 = DMA1 */
    INT8U     isLink;         
    INT8U     *link_point;         
    BE_DMA_Callback tx_done_cb;  /* Called on TX Block Complete */
    BE_DMA_Callback rx_done_cb;  /* Called on RX Block Complete */
} BE_DMA_CHN_T;

/* ====== Public API ====== */

/* Register a DMA channel pair (indexed by com, stored for ISR traversal) */
void    BE_DMA_Register(INT8U com, BE_DMA_CHN_T *ch);

/* Global one-time DMA/CLIC init (call once from OS init chain) */
void    BE_DMA_InitDrv(void);

/* Initialize RX DMA (peripheral → auto-reload circular buffer) */
void    BE_DMA_InitRx(BE_DMA_CHN_T *ch, INT8U *rx_buf, INT32U rx_len);

/* Initialize TX DMA (buffer → peripheral, single-shot) */
void    BE_DMA_InitTx(BE_DMA_CHN_T *ch, INT8U *tx_buf);

/* Start TX DMA from ring buffer read-pointer position */
void    BE_DMA_TxStart(BE_DMA_CHN_T *ch, LOOP_BUF_T *tx_ring);

/* Sync DMA RX position to ring buffer (lazy, on read or interrupt) */
void    BE_DMA_RxSync(BE_DMA_CHN_T *ch, INT8U *rx_buf, INT32U rx_len,
                      LOOP_BUF_T *rx_ring);

/* Stop and release DMA channels */
void    BE_DMA_DeInit(BE_DMA_CHN_T *ch);

#endif /* BE_DMA_DRV_H */
