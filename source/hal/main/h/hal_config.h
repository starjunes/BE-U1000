/******************************************************************************
**
** filename:     hal_config.h
** copyright:    
** description:  该模块主要实现功能配置
**
-------------------------------------------------------------------------------
**             Revision history
**-----------------------------------------------------------------------------
**| 2014/03/09 | 叶德焰 |  创建文件
*******************************************************************************/
#ifndef HAL_CONFIG_H
#define HAL_CONFIG_H         1


/*
********************************************************************************
* define config parameters
********************************************************************************
*/
#define EN_I2C_SIMU          0

#define EN_DEBUG             1
#define EN_GZ_TEST           1
#define UART_COM_DEBUG       UART_COM_1
#define UART_COM_BT          UART_COM_2

#define BT_BAUD              115200
#define BT_TX_BUF_SIZE       1024
#define BT_RX_BUF_SIZE       512


#if EN_DEBUG > 0
#define DEBUG_SYS            1
#define DEBUG_ERR            1
#define DEBUG_I2C            1                   /* i2c功能调试 */
#define DEBUG_GZ_TEST        1
#define DEBUG_ADC_MAINPWR    1

#else
#define DEBUG_SYS            0
#define DEBUG_ERR            0
#define DEBUG_I2C            0                   /* i2c功能调试 */
#define DEBUG_BT             0
#endif


#endif

/*****END OF FILE****/
