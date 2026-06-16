/**
 *****************************************************************************
 *  @file       source/hal/driver/c/BE_uart_reg.c
 *  @brief      BE-U1000 UART register table
 *****************************************************************************
 */
#include "hal_include.h"
#include "BE_uart_reg.h"

/* ====== Build the UART config table from .def ====== */
#ifdef BEGIN_UART_CFG
#undef BEGIN_UART_CFG
#endif
#ifdef END_UART_CFG
#undef END_UART_CFG
#endif
#ifdef UART_DEF
#undef UART_DEF
#endif

#define BEGIN_UART_CFG
#define UART_DEF(_COM_, _ENABLE, _UART, _PORT, _PIN_TX, _AF_TX, _PIN_RX, _AF_RX, _DMA_INST, _DMA_TX, _DMA_RX) \
    {(INT8U)_COM_, _ENABLE, (void *)_UART, (INT32U)_PORT, (INT32U)_PIN_TX, (INT8U)_AF_TX, \
     (INT32U)_PIN_RX, (INT8U)_AF_RX, (INT32U)_DMA_INST, (INT32U)_DMA_TX, (INT32U)_DMA_RX},
#define END_UART_CFG

static const UART_TBL_T s_uart_tbl[] = {
    #include "BE_uart_reg.def"
    {0}
};

/**
 * @brief   获取指定串口的寄存器表信息
 * @param   com: 串口编号 (0 ~ UART_COM_MAX-1)
 * @return  指向 UART_TBL_T 结构体的指针，参数无效时返回 NULL
 */
const UART_TBL_T *BE_UART_GetRegTblInfo(INT8U com)
{
    if (com >= UART_COM_MAX) return 0;
    return &s_uart_tbl[com];
}

INT8U BE_UART_GetCfgTblMax(void)
{
    return UART_COM_MAX;
}
