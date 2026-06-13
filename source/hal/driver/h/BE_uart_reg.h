/**
 *****************************************************************************
 *  @file       source/hal/driver/h/BE_uart_reg.h
 *  @brief      BE-U1000 UART register table
 *****************************************************************************
 */
#ifndef BE_UART_REG_H
#define BE_UART_REG_H

#include "os_type.h"

/* ====== UART pin/channel descriptor ====== */
typedef struct {
    INT8U   com;            /* Logical port ID (UART_COM_E) */
    INT8U   enable;         /* 1 = enabled, 0 = disabled */
    INT8U   tx_af;          /* TX pin alternate function */
    INT8U   rx_af;          /* RX pin alternate function */
    void   *uart;           /* UART peripheral base (BSP_UART_INSTANCE etc.) */
    INT32U  port;           /* CRU port (CRU_PORT_A/B/C) */
    INT32U  pin_tx;         /* TX pin number */
    INT32U  pin_rx;         /* RX pin number */
    INT32U  dma_inst;       /* DMA instance (0=DMA0, 1=DMA1, DMA_CH_NONE=none) */
    INT32U  dma_tx;         /* DMA TX channel (DMA_CH_NONE = none) */
    INT32U  dma_rx;         /* DMA RX channel (DMA_CH_NONE = none) */
} UART_TBL_T;

/* ====== Unified UART channel IDs (generated from .def) ====== */
#ifdef BEGIN_UART_CFG
#undef BEGIN_UART_CFG
#endif
#ifdef END_UART_CFG
#undef END_UART_CFG
#endif
#ifdef UART_DEF
#undef UART_DEF
#endif

#define BEGIN_UART_CFG
#define UART_DEF(_COM_, ...)  _COM_,
#define END_UART_CFG

typedef enum {
    #include "BE_uart_reg.def"
    UART_COM_MAX
} UART_COM_E;

const UART_TBL_T *BE_UART_GetRegTblInfo(INT8U com);
INT8U BE_UART_GetCfgTblMax(void);

#endif /* BE_UART_REG_H */
