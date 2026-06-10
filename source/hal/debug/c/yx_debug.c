/**
 *****************************************************************************
 *  @file       source/hal/debug/c/yx_debug.c
 *  @brief      BE-U1000 debug output (printf wrapper)
 *****************************************************************************
 */
#include "hal_include.h"
#include "yx_debug.h"
#include <stdio.h>
#include <stdarg.h>

BOOLEAN printf_com(const char *fmt, ...)
{
    char sendbuf[128];
    va_list ap;
    va_start(ap, fmt);
    int len = vsnprintf(sendbuf, sizeof(sendbuf), fmt, ap);
    va_end(ap);
    if (len > 0) {
        printf("%s", sendbuf);
        return TRUE;
    }
    return FALSE;
}

BOOLEAN printf_hex(INT8U *ptr, INT16U len)
{
    if (!ptr || !len) return FALSE;
    for (INT16U i = 0; i < len; i++) {
        printf("%02X ", ptr[i]);
    }
    return TRUE;
}

BOOLEAN printf_raw(INT8U *ptr, INT16U len)
{
    if (!ptr || !len) return FALSE;
    for (INT16U i = 0; i < len; i++) {
        printf("%c", ptr[i]);
    }
    return TRUE;
}

BOOLEAN printf_irq(INT8U *ptr, INT16U len)
{
    /* IRQ-safe printf: direct UART in interrupt context */
    if (!ptr || !len) return FALSE;
    for (INT16U i = 0; i < len; i++) {
        __io_putchar(ptr[i]);
    }
    return TRUE;
}
