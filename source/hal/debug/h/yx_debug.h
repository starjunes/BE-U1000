/**
 *****************************************************************************
 *  @file       source/hal/debug/h/yx_debug.h
 *  @brief      BE-U1000 debug output header (portable)
 *****************************************************************************
 */
#ifndef YX_DEBUG_H
#define YX_DEBUG_H
#define debug_printf      printf_com

#include "os_type.h"

/* BE-U1000: map debug UART to printf-based functions */
#define DEBUG_UART_WriteBlock     printf_raw
#define DEBUG_UART_SendChar(x, y) __io_putchar((int)(y))

extern int __io_putchar(int ch);

BOOLEAN printf_com(const char *fmt, ...);
BOOLEAN printf_hex(INT8U *ptr, INT16U len);
BOOLEAN printf_raw(INT8U *ptr, INT16U len);
BOOLEAN printf_irq(INT8U *ptr, INT16U len);

#endif
