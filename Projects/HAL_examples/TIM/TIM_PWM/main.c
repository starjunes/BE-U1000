/**
 * *****************************************************************************
 *  @file       Projects/HAL_examples/TIM/TIM_PWM/main.c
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
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#include "bmcu_common.h"
#include "bmcu_cru.h"
#include "bmcu_gpio.h"
#include "bmcu_tim.h"

/**
 * @brief Clock configuration:
 *
 * PLL   = 200MHz
 * CCLK  = 100MHz
 * PCLK0 = 100MHz
 * PCLK1 = 100MHz
 * PCLK2 = 100MHz
 * HCLK  = 100MHz
 */
void
CLK_Init (void) {

    CRU_PLL_BypassMode_Disable();

    CRU_PLL_SetSource(CRU_PLL_SRC_C0);

    CRU_PLL_ForceReset();
    CRU_PLL_Config(1UL, 48UL, 6UL, 48UL);
    CRU_PLL_ReleaseReset();

    __delay_cycles(500UL);

    CRU_SetCCLKPrescaler(CRU_CLK_DIV_2);
    CRU_CCLKPrescaler_Enable();
    CRU_SetCCLKSource(CRU_CLK_SRC_PLL);

    CRU_SetPCLK0Prescaler(CRU_CLK_DIV_2);
    CRU_PCLK0Prescaler_Enable();
    CRU_SetPCLK0Source(CRU_CLK_SRC_PLL);

    CRU_SetPCLK1Prescaler(CRU_CLK_DIV_2);
    CRU_PCLK1Prescaler_Enable();
    CRU_SetPCLK1Source(CRU_CLK_SRC_PLL);

    CRU_SetPCLK2Prescaler(CRU_CLK_DIV_2);
    CRU_PCLK2Prescaler_Enable();
    CRU_SetPCLK2Source(CRU_CLK_SRC_PLL);

    CRU_SetHCLKPrescaler(CRU_CLK_DIV_2);
    CRU_HCLKPrescaler_Enable();
    CRU_SetHCLKSource(CRU_CLK_SRC_PLL);

    CRU_SetCCLK1MHzPrescaler(99UL);
    CRU_SetHCLK1MHzPrescaler(99UL);

    CRU_USB_PHY_PLL_Enable();
    __delay_cycles(100UL);
    CRU_USB_PHY_ReleaseReset();
    __delay_us(500UL);
}

void TIM1_init(void)
{
    /* Enable TIM1 clock */
    CRU_APB1_EnableClock(CRU_APB1_PERIPH_TIM1);    

    /* Enable GPIO1 clock */
    CRU_APB1_EnableClock(CRU_APB1_PERIPH_GPIO1);    

    /* Configure alternate function of TIM1 pins */
    CRU_SetPinAF(CRU_PORT_B, CRU_PIN_14, CRU_PIN_AF_5);    /* TIM1 PWM */
    CRU_SetPinAF(CRU_PORT_B, CRU_PIN_15, CRU_PIN_AF_5);    /* TIM1 PWM */
    
    TIM_DeInit(TIM1, TIM_CH2);
    TIM_DeInit(TIM1, TIM_CH3);  
    
    CRU_Clocks_TypeDef cru_clocks;    
    CRU_GetSystemClocksFreq(&cru_clocks);    

    /* Init timer channel */
    TIM_InitStruct_TypeDef TIM_InitStruct;
    TIM_StructInit(&TIM_InitStruct);
    TIM_InitStruct.CounterMode = TIM_COUNTERMODE_PERIODIC;                    // user-defined mode
    TIM_InitStruct.LoadCount = (cru_clocks.PCLK0_Frequency / 50) - 1UL;       // Number of tick for LOW state (20ms)
    TIM_InitStruct.LoadCount2 = ((cru_clocks.PCLK0_Frequency / 1000)) - 1UL;  // Number of tick for HI state  (1ms)
    TIM_InitStruct.PWMOutputCtrl = ENABLE;
    
    TIM_Init(TIM1, TIM_CH2, &TIM_InitStruct);
    TIM_Init(TIM1, TIM_CH3, &TIM_InitStruct);    

    TIM_DisableIT(TIM1, TIM_CH2);
    TIM_DisableIT(TIM1, TIM_CH3);   
    
    TIM_EnableChannel(TIM1, TIM_CH2);
    TIM_EnableChannel(TIM1, TIM_CH3);    
}

uint32_t getTIMclk(void)
{
    CRU_Clocks_TypeDef cru_clocks;    
    CRU_GetSystemClocksFreq(&cru_clocks);

    return cru_clocks.PCLK0_Frequency;
}

void TIM_SetPWM_us (TIM_TypeDef *TIMx, TIM_Channels_TypeDef Channel,uint32_t us)
{
    uint32_t TIMclk = getTIMclk();                                          // 100 MHz in example
    uint32_t full_ticks_20ms = TIMclk/50;                                   // The total number of ticks for a PWM period of 20ms
    TIM_SetLoadCount (TIMx, Channel, (full_ticks_20ms - (us * 100)) - 1);   // The number of ticks at which the pin will be at a LOW level
    TIM_SetLoadCount2 (TIMx, Channel, (us * 100) - 1);                      // The number of ticks at which the pin will be at a HI level    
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

    /* TIM1 Init */
    TIM1_init();

}

int main(void)
{
    Init();

    for(;;)
    {
        while (1){
            for (int i = 0; i < 3; i++)
            {
                TIM_SetPWM_us(TIM1, TIM_CH2, 1000 + (i*500) ); // Set the HI state for 1000us, 1500us, and 2000us (For servos, this means 0, 90, and 180 degrees)
                TIM_SetPWM_us(TIM1, TIM_CH3, 2000 - (i*500) ); // Set the HI state for 2000us, 1500us, and 1000us (For servos, this means 180, 90, and 0 degrees)
                __delay_ms(2000UL);
            }
        }
    }

	return 0;
}
