/**
 *****************************************************************************
 *  @file       source/hal/driver/h/BE_uart_drv.h
 *  @brief      BE-U1000 UART driver (ported from AC7840x ac_uart_drv.h)
 *****************************************************************************
 */
#ifndef BE_UART_DRV_H
#define BE_UART_DRV_H

#include "BE_uart_reg.h"

/* ====== Flow control ====== */
typedef enum {
    UART_FCM_NULL = 0,
    UART_FCM_XONXOFF,
    UART_FCM_RTS,
    UART_FCM_MAX
} UART_FCM_E;

/* ====== Data bits ====== */
typedef enum {
    UART_DATABIT_NULL = 0,
    UART_DATABIT_5, UART_DATABIT_6, UART_DATABIT_7,
    UART_DATABIT_8, UART_DATABIT_9,
    UART_DATABIT_MAX
} UART_DATABIT_E;

/* ====== Stop bits ====== */
typedef enum {
    UART_STOPBIT_NULL = 0,
    UART_STOPBIT_1, UART_STOPBIT_2,
    UART_STOPBIT_0_5, UART_STOPBIT_1_5,
    UART_STOPBIT_MAX
} UART_STOPBIT_E;

/* ====== UART config ====== */
typedef struct {
    INT32U com;         /* Channel ID (UART_COM_E) */
    INT32U baud;        /* Baud rate */
    INT32U parity;      /* Parity */
    INT32U databit;     /* Data bits */
    INT32U stopbit;     /* Stop bits */
    INT32U rx_fcm;      /* RX flow control */
    INT32U tx_fcm;      /* TX flow control */
    INT32U rx_len;      /* RX ring buffer size */
    INT32U tx_len;      /* TX ring buffer size */
} UART_CFG_T;

/* ====== Public API ====== */
void    BE_UART_InitDrv(void);
BOOLEAN BE_UART_OpenUart(UART_CFG_T *cfg);
BOOLEAN BE_UART_CloseUart(INT8U com);
INT32S  BE_UART_ReadChar(INT8U com);
BOOLEAN BE_UART_WriteChar(INT8U com, INT8U data);
BOOLEAN BE_UART_WriteBlock(INT8U com, INT8U *sptr, INT16U slen);
INT32U  BE_UART_GetRecvBytes(INT8U com);
INT32U  BE_UART_LeftOfSendbuf(INT8U com);
UART_CFG_T *BE_UART_GetLastCfg(INT8U com);

/* Interrupt service routines (called from ISRs) */
void BE_UARTx_TxIRQHandler(INT8U com);
void BE_UARTx_RxIRQHandler(INT8U com);

#endif /* BE_UART_DRV_H */
