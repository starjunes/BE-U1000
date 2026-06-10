/**
 * *****************************************************************************
 *  @file       Projects/HAL_examples/UART/UART_printf/main.c
 *  @author     Baikal electronics SDK team
 *  @brief      HAL example source file
 *  @version    2.2.0
 *  @date       2026.04.02
 * *****************************************************************************
 *  @copyright Copyright (c) 2025 Baikal Electronics JSC
 *
 *  This software is licensed under terms that can be found in the LICENSE file
 *  in the root directory of this software component.
 *  If no LICENSE file comes with this software, it is provided AS-IS.
 * *****************************************************************************
 */
#include <stdio.h>
#include "bmcu_cru.h"
#include "bsp.h"

#define MSG_PRINT_PERIOD (1000U)


int
__io_putchar (int ch) {
    return bsp_serial_putchar(ch);
}


int
main (void) {
    /* Configure 1MHz clocks */
    CRU_SetCCLK1MHzPrescaler(24UL);

    /* Enable UART0 and GPIO0 clocks (required for BE_U1000) */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_UART0);
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);

    /* Init serial interface */
    bsp_serial_init();
    bsp_led_init();
    for (;;) {
        bsp_led_toggle();
        __delay_ms(500UL);
        printf("UART printf example\r\n");
        __delay_ms(MSG_PRINT_PERIOD);
    }

	return 0;
}
