/******************************************************************************
**
** Filename:     BE_can_test_main.c
** Copyright:
** Description:  CAN 驱动测试主程序
**
*******************************************************************************
**             Revision history
**-----------------------------------------------------------------------------
**| 2026/06/18 | 刘俊 |  创建文件
*******************************************************************************/
#include <stdio.h>
#include "bmcu_common.h"
#include "bmcu_cru.h"
#include "bmcu_gpio.h"
#include "bsp.h"
#include "BE_can_test.h"

/*
********************************************************************************
* 系统时钟初始化
********************************************************************************
*/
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
     * CANx2CLK = 100MHz
     * CANCLK = 50MHz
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

    /* Configure CANx2CLK (100MHz for CAN timing) */
    CRU_SetCANx2CLKPrescaler(CRU_CLK_DIV_2);
    CRU_CANx2CLKPrescaler_Enable();
    CRU_SetCANx2CLKSource(CRU_CLK_SRC_PLL);

    /* Configure 1MHz clocks */
    CRU_SetCCLK1MHzPrescaler(99UL);
    CRU_SetHCLK1MHzPrescaler(49UL);
}

/*
********************************************************************************
* UART 输出重定向
********************************************************************************
*/
int __io_putchar(int ch)
{
    return bsp_serial_putchar(ch);
}

int __io_getchar(void)
{
    return -1;
}

/*
********************************************************************************
* 主函数
********************************************************************************
*/
int main(void)
{
    /* 初始化系统时钟 */
    CLK_Init();

    /* 初始化 BSP (UART 等) */
    bsp_init();

    printf("\n\n");
    printf("****************************************\n");
    printf("*    BE-U1000 CAN 驱动测试程序        *\n");
    printf("*    Build: %s %s            *\n", __DATE__, __TIME__);
    printf("****************************************\n");

    /* 使能 CAN 时钟 */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_CANFD0);
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);

    /* 运行所有测试用例 */
    BE_CAN_RunTest();

    /* 测试完成，进入循环 */
    printf("\n按任意键运行单个测试...\n");
    printf("可选测试:\n");
    printf("  0 - 回环模式测试\n");
    printf("  1 - 过滤器测试\n");
    printf("  2 - CAN FD 测试\n");
    printf("  3 - 诊断队列测试\n");
    printf("  4 - 发送策略测试\n");
    printf("  5 - 队列压力测试\n");

    while (1) {
        int ch = getchar();
        if (ch >= '0' && ch <= '5') {
            BE_CAN_RunSingleTest((TEST_CASE_E)(ch - '0'));
        }
    }

    return 0;
}
