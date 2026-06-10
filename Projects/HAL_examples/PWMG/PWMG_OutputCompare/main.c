/**
 * *****************************************************************************
 *  @file       Projects/HAL_examples/PWMG/PWMG_OutputCompare/main.c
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
#include <stdint.h>

#include "bmcu_common.h"
#include "bmcu_cru.h"
#include "bmcu_gpio.h"
#include "bmcu_pwmg.h"

void CLK_Init(void)
{
    /*
     * Clock configuration:
     *
     * PLL = 200MHz
     * CCLK = 100MHz
     * PCLK0 = 100MHz
     * PCLK1 = 100MHz
     * PCLK2 = 100MHz
     * HCLK = 50MHz
     */

    CRU_PLL_BypassMode_Disable();

    /* Set PLL source clock to C0 */
    CRU_PLL_SetSource(CRU_PLL_SRC_C0);

    /* Configure PLL */
    CRU_PLL_ForceReset();
    CRU_PLL_Config(1UL, 48UL, 6UL, 48UL);
    CRU_PLL_ReleaseReset();

    /* PLL lock time min. 500 cycles */
    __delay_cycles(500UL);

    /* Configure CCLK */
    CRU_SetCCLKPrescaler(CRU_CLK_DIV_2);
    CRU_CCLKPrescaler_Enable();
    CRU_SetCCLKSource(CRU_CLK_SRC_PLL);

    /* Configure PCLK0 */
    CRU_SetPCLK0Prescaler(CRU_CLK_DIV_2);
    CRU_PCLK0Prescaler_Enable();
    CRU_SetPCLK0Source(CRU_CLK_SRC_PLL);

    /* Configure PCLK1 */
    CRU_SetPCLK1Prescaler(CRU_CLK_DIV_2);
    CRU_PCLK1Prescaler_Enable();
    CRU_SetPCLK1Source(CRU_CLK_SRC_PLL);

    /* Configure PCLK2 */
    CRU_SetPCLK2Prescaler(CRU_CLK_DIV_2);
    CRU_PCLK2Prescaler_Enable();
    CRU_SetPCLK2Source(CRU_CLK_SRC_PLL);

    /* Configure HCLK */
    CRU_SetHCLKPrescaler(CRU_CLK_DIV_4);
    CRU_HCLKPrescaler_Enable();
    CRU_SetHCLKSource(CRU_CLK_SRC_PLL);

    /* Configure 1MHz clocks */
    CRU_SetCCLK1MHzPrescaler(99UL);
    CRU_SetHCLK1MHzPrescaler(49UL);
}

void PWMG0_Init(void)
{
    /* Enable PWMG0 clock */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_PWMG0);

    /* Enable GPIO0 clock */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);

    /* Configure alternate function of PWMG0 pin */
    CRU_SetPinAF(CRU_PORT_A, CRU_PIN_15, CRU_PIN_AF_4);

    PWMG_DeInit(PWMG0);

    /* Initialize timer */
    PWMG_InitStruct_TypeDef PWMG_InitStruct;
    PWMG_StructInit(&PWMG_InitStruct);

    PWMG_InitStruct.Prescaler = 9999U;
    PWMG_InitStruct.Autoreload = 9999U;

    PWMG_Init(PWMG0, &PWMG_InitStruct);

    /* Configure channel in Output Compare mode */
    PWMG_OC_InitStruct_TypeDef PWMG_OC_InitStruct;
    PWMG_OC_StructInit(&PWMG_OC_InitStruct);

    PWMG_OC_InitStruct.OCMode = PWMG_OC_MODE_PWM1;
    PWMG_OC_InitStruct.OCPolarity = PWMG_OC_POLARITY_HIGH;
    PWMG_OC_InitStruct.CompareValue = 999U;

    PWMG_OC_Init(PWMG0, &PWMG_OC_InitStruct);

    PWMG_CC_EnableChannel(PWMG0);

    /* Enable Update interrupt */
    PWMG_EnableIT(PWMG0, PWMG_IT_UPDATE);

    /* Enable Capture/Compare interrupt */
    PWMG_EnableIT(PWMG0, PWMG_IT_CC0);

    /* Configure timer interrupt in CLIC */
    CLIC_ConfigIRQ(CLIC_PWMG0_IRQn,                 /* Interrupt */
                   CLIC_INTATTR_MODE_MACHINE,       /* Privilege mode */
                   1U,                              /* Level */
                   1U,                              /* Priority */
                   CLIC_INTATTR_SHV_VECTORED,       /* Vector mode */
                   CLIC_INTATTR_TRIG_TYPE_LEVEL,    /* Type */
                   CLIC_INTATTR_TRIG_POL_P);        /* Polarity */

    CLIC_EnableIRQ(CLIC_PWMG0_IRQn);
}

void Init(void)
{
    /* Prepare eFlash to 100 MHz CCLK. See PLL configuration */
    EFLASH_Init(100000000UL);

    /* Init clock */
    CLK_Init();

    /* Init CLIC */
    CLIC_Config(1U, 1U);
    CLIC_SetLevelThreshold(0U);

    /* Init LED */
    bsp_led_init();

    /* Init PWMG */
    PWMG0_Init();

    /* Enable interrupts globally */
    __enable_irq();
}

int main(void)
{
    /* Init hardware */
    Init();

    /* Enable counter */
    PWMG_EnableCounter(PWMG0);

    for(;;) {}

	return 0;
}

void __attribute__ ((interrupt)) PWMG0_IRQHandler(void)
{
    if (PWMG_IsActiveFlag(PWMG0, PWMG_FLAG_UPDATE) != 0UL)
    {
        /* Switch LED on */
        bsp_led_on();

        /* Clear Update interrupt flag */
        PWMG_ClearFlag(PWMG0, PWMG_FLAG_UPDATE);
    }

    if (PWMG_IsActiveFlag(PWMG0, PWMG_FLAG_CC0) != 0UL)
    {
        /* Switch LED off */
        bsp_led_off();

        /* Clear Compare interrupt flag */
        PWMG_ClearFlag(PWMG0, PWMG_FLAG_CC0);
    }

    /* Clear interrupt */
    PWMG_ClearIT(PWMG0);
}
