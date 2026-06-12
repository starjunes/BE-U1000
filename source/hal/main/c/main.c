/**
 *****************************************************************************
 *  @file       source/hal/main/c/main.c
 *  @brief      BE-U1000 Demo - main entry
 *****************************************************************************
 */
#include "hal_include.h"
#include "clock_config.h"
#include "bsp.h"

int __io_putchar(int ch)
{
    while ((UART_GetLineStatus(BSP_UART_INSTANCE) & UART_LINE_STATUS_THRE) == 0UL);
    UART_TransmitData8b(BSP_UART_INSTANCE, (uint8_t)ch);
    return ch;
}

int __io_getchar(void)
{
    return -1;
}

int main(void)
{
    SystemClock_Config();

    CLIC_Config(1U, 1U);
    CLIC_SetLevelThreshold(0U);

    OS_InitErrMan();
    OS_InitTimer();
    OS_InitQMsg();

    /* Enable interrupts globally (mtime + UART interrupts start firing) */
    __enable_irq();

    printf("\r\n========================================\r\n");
    printf("  BE-U1000 SDK Demo\r\n");
    printf("  MCU: BE-U1000 (RISC-V BR-350)\r\n");
    printf("  Board: EVU_BA_2_5\r\n");
    printf("========================================\r\n");
    printf("\r\n[APP] System started, entering main loop...\r\n");

    for (;;) {
        OS_TmrTskEntry();
        OS_MsgSchedEntry();
        OS_ErrTskEntry();

        /* System tick driven by CLINT mtime (Timer_IRQHandler, 1ms period) */
        printf("[APP] SysTick=%u - UART printf OK\r\n", (unsigned int)g_systicks);
        __delay_ms(1000);
    }

    return 0;
}
