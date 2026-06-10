/**
 * *****************************************************************************
 *  @file       Projects/HAL_examples/I2S/I2S_Slave_RX_NormalModeIT/main.c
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

#include "bmcu_common.h"
#include "bmcu_cru.h"
#include "bmcu_i2s.h"
#include "bmcu_spi.h"

#include "bsp.h"

int16_t i2s_rx_buf[48];

/* Interrupt flag are set in interrupt handlers */
volatile uint8_t i2s_rx_data_available_it_flag = 0;

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
}

int __io_putchar(int ch)
{
    return bsp_serial_putchar(ch);
}

int __io_getchar(void)
{
    return -1;
}

void SPI1_Init(void)
{
    /* Enable GPIO1 clock */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_GPIO0);

    /* Enable SPI1 clock */
    CRU_APB0_EnableClock(CRU_APB0_PERIPH_SPI1);

    /* Configure alternate function of SPI1 pins */
    CRU_SetPinAF(CRU_PORT_A, CRU_PIN_8, CRU_PIN_AF_1);     // MSPI1_CSN
    CRU_SetPinAF(CRU_PORT_A, CRU_PIN_9, CRU_PIN_AF_1);     // MSPI1_SCK
    CRU_SetPinAF(CRU_PORT_A, CRU_PIN_10, CRU_PIN_AF_1);    // MSPI1_MOSI
    CRU_SetPinAF(CRU_PORT_A, CRU_PIN_11, CRU_PIN_AF_1);    // MSPI1_MISO

    /* Disable pull down resistors */
    //CRU_SetPinPull(CRU_PORT_A, CRU_PIN_8, CRU_PIN_PULL_NO);
    CRU->IOPDCR0 &= 0xFFFF0000;

    SPI_DeInit(SPI1);

    //Initialize SPI master for Command WRITE_ENABLE
    SPI_InitStruct_TypeDef SPI_InitStruct;
    SPI_StructInit(&SPI_InitStruct);

    SPI_InitStruct.DataFrameSize = SPI_DATA_FRAME_SIZE_32;
    SPI_InitStruct.XferMode = SPI_XFER_TX;

    SPI_Init(SPI1, &SPI_InitStruct);

    SPI_SetSlaveSelect(SPI1, SPI_SSEL_SELECTED);
}

void I2S1_Init (void)
{
   /* Enable GPIO1 clock */
   CRU_APB1_EnableClock(CRU_APB1_PERIPH_GPIO1);

   /* Enable I2S1 clock */
   CRU_APB1_EnableClock(CRU_APB1_PERIPH_I2S1);

    /* Configure alternate function of I2S1 pins */
   //CRU_SetPinAF(CRU_PORT_B, CRU_PIN_10, CRU_PIN_AF_3);    // I2S1_SDO
   CRU_SetPinAF(CRU_PORT_B, CRU_PIN_11, CRU_PIN_AF_3);    // I2S1_SDI
   CRU_SetPinAF(CRU_PORT_B, CRU_PIN_12, CRU_PIN_AF_3);    // I2S1_WS
   CRU_SetPinAF(CRU_PORT_B, CRU_PIN_13, CRU_PIN_AF_3);    // I2S1_SCLK

   if (I2S_DeInit(I2S1) != SUCCESS)
   {
    Error_Handler();
   }

   I2S_InitStruct_TypeDef I2S1_InitStruct;

   I2S_StructInit(&I2S1_InitStruct);
   I2S1_InitStruct.Mode = I2S_MODE_SLAVE_RX;
   I2S1_InitStruct.DataResolution = I2S_DATA_RESOLUTION_16BIT;

   if (I2S_Init(I2S1, &I2S1_InitStruct) != SUCCESS)
   {
    Error_Handler();
   }

    /* Configure I2S interrupts */
    I2S_EnableIT_RXDA(I2S1);
    I2S_EnableIT_RXFO(I2S1);

    /* Configure I2S interrupt in CLIC */
    CLIC_SetCfgNlbits(1U);
    CLIC_SetLevelThreshold(0U);
    CLIC_SetLevel(CLIC_I2S1_IRQn, 1U);
    CLIC_SetVectorMode(CLIC_I2S1_IRQn, CLIC_INTATTR_SHV_VECTORED);
    //CLIC_SetTrigType(CLIC_I2S1_IRQn, CLIC_INTATTR_TRIG_TYPE_LEVEL);
    CLIC_SetTrigType(CLIC_I2S1_IRQn, CLIC_INTATTR_TRIG_TYPE_EDGE);
    CLIC_SetTrigPolarity(CLIC_I2S1_IRQn, CLIC_INTATTR_TRIG_POL_P);
    CLIC_SetPrivMode(CLIC_I2S1_IRQn, CLIC_INTATTR_MODE_MACHINE);
    CLIC_EnableIRQ(CLIC_I2S1_IRQn);
}

void spi_write_reg (uint16_t addr, uint16_t data)
{
    SPI_Disable(SPI1);
    SPI_Enable(SPI1);

    SPI_TransmitData32(SPI1, data | (addr << 16));

    while(!SPI_IsActiveFlag(SPI1, SPI_FLAG_TFE));
    while(SPI_IsActiveFlag(SPI1, SPI_FLAG_BUSY));
}

void spi_audiocodec_init (void)
{
    spi_write_reg(0x2, 0x73);    //set power
    for(int i=0; i<100; i++);

    spi_write_reg(0x4, 0x08);    //set 48kHz 256*fs
    for(int i=0; i<100; i++);

    spi_write_reg(0x6, 0xb0);    //set CHIP_i2s_CTRL set master 16 bits
    for(int i=0; i<100; i++);

    //spi_write_reg(0xA, 0x51);  //set i2s out i2s-Dac   i2s in to i2s out
    spi_write_reg(0xA, 0x10);    //set i2s_dout -> ADC,  dac -> i2s_in, DAP -> ADC, DAP mixer -> ADC
    for(int i=0; i<100; i++);

    spi_write_reg(0xE, 0x00);    //UNmute DAC
    for(int i=0; i<100; i++);

    spi_write_reg(0x22, 0x1818); //set hp 0db
    for(int i=0; i<100; i++);

    spi_write_reg(0x24, 0x00);   //Unmute ADC, ADC -> Microphone,
    for(int i=0; i<100; i++);

    spi_write_reg(0x2A,0x103);  //set power UP
    for(int i=0;i<100;i++);

    spi_write_reg(0x30,0x6AFF); //set power UP
}

int main(void)
{
    /* Init serial interface */
    bsp_serial_init();

    printf("\r\nI2S example start...\r\n");

    /* Init SPI1 for audiocodec*/
    SPI1_Init();

    printf("SPI audiocodec init\r\n");
    spi_audiocodec_init();

    /* Init I2S1 */
    printf("I2S1 init\r\n");
    I2S1_Init();

    /* Start receive data */
    printf("Start receive data \r\n");

    for(;;)
    {
        /* Enable interrupts globally */
        __enable_irq();

        /* 1. Enable I2S receiver */
        I2S_Enable_RX(I2S1);

        /* 2. Wait Available Data */
        while(!i2s_rx_data_available_it_flag);
        i2s_rx_data_available_it_flag = 0;

        /* 3. Save data in buffer */
        uint32_t i2s_rx_buf_idx = 0;
        while (i2s_rx_buf_idx < (sizeof(i2s_rx_buf) / 2))
        {
            /* 4. Get Available Data */
            /* Read bit 0 (RXDA) of the Interrupt Status Register (ISR). */
            /* While bit RXDA is set read data */
            while(!I2S_IsActiveIT_RXDA(I2S1));

            /* 4. Read Available Data */
            i2s_rx_buf[i2s_rx_buf_idx] = I2S_ReceiveDataLeft(I2S1);
            i2s_rx_buf_idx++;
            i2s_rx_buf[i2s_rx_buf_idx] = I2S_ReceiveDataRight(I2S1);
            i2s_rx_buf_idx++;
        }

        /* 4. Stop I2S RX */
        I2S_Disable_RX(I2S1);

        /* 5. Flush I2S RX FIFO buff*/
        I2S_FlushReceiveFIFO(I2S1);

        /* Disable interrupts globally */
        __disable_irq();

        for (int i = 0; i < (sizeof(i2s_rx_buf) / 2); i++)
        {
            printf("%d. 0x%04X\r\n", i, i2s_rx_buf[i]);
        }
    }

	return 0;
}

void __attribute__ ((interrupt)) I2S1_IRQHandler(void)
{
    /* Read status register */
    uint32_t status = READ_REG(I2S1->ISR0);

    if (status & I2S_ISR0_RXFO) // Data Overrun interrupt for the RX channel
    {
        /* Incoming data lost due to a full RX FIFO */

        /* This interrupt is cleared by reading the
           Receive Channel Overrun (RXCHO) bit [0] of the
           Receive Overrun Register (ROR0).
        */
        I2S_ClearIT_RXFO(I2S1);
    }

    if (status & I2S_ISR0_RXDA) // Receive Data Available interrupt
    {
        /* This bit denotes the status of the RX FIFO trigger level.
            RX FIFO trigger level is reached */
        i2s_rx_data_available_it_flag = 1;
    }
}
