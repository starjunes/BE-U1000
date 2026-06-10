/**
 *****************************************************************************
 *  @file       source/hal/main/c/main.c
 *  @brief      BE-U1000 Demo - main entry
 *****************************************************************************
 */
#include "hal_include.h"
#include "clock_config.h"
#include "bsp.h"
#include "bmcu_cru.h"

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

    CRU_APB0_EnableClock(CRU_APB0_PERIPH_UART0);
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);
    bsp_serial_init();

    printf("\r\n========================================\r\n");
    printf("  BE-U1000 SDK Demo\r\n");
    printf("  MCU: BE-U1000 (RISC-V BR-350)\r\n");
    printf("  Board: EVU_BA_2_5\r\n");
    printf("========================================\r\n");

    OS_InitErrMan();
    OS_InitTimer();
    OS_InitQMsg();

    printf("\r\n[APP] System started, entering main loop...\r\n");

    INT32U tick = 0;
    for (;;) {
        OS_TmrTskEntry();
        OS_MsgSchedEntry();
        OS_ErrTskEntry();

        printf("[APP] Tick=%u - UART printf OK\r\n", (unsigned int)tick++);
        __delay_ms(1000);
    }

    return 0;
}
