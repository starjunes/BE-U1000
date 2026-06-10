/**
 *****************************************************************************
 *  @file       source/hal/kernal/c/os_bsp.c
 *  @brief      BE-U1000 BSP abstraction (port from ARM to RISC-V)
 *
 *              Replaces ARM SysTick with BE-U1000 1MHz CCLK timer
 *****************************************************************************
 */
#include "os_include.h"
#include "os_timer.h"

/* __delay_ms() is defined in SDK's basis_core_riscv.h (inlined via bsp.h) */
/* g_systicks is defined in os_timer.c (GLOBALS_TIMER) */

#define TICK_FUN_MAX    6
static void (*s_tick_fun[TICK_FUN_MAX])(void);

void OS_SysTickHandler(void)
{
    INT8U i;
    for (i = 0; i < TICK_FUN_MAX; i++) {
        if (s_tick_fun[i]) {
            (*s_tick_fun[i])();
        }
    }
    g_systicks++;
}

void OS_SysTickStartup(void)
{
    INT32U i;
    for (i = 0; i < TICK_FUN_MAX; i++) {
        s_tick_fun[i] = 0;
    }
    g_systicks = 0;
    /* TODO: Configure RISC-V machine timer for 1ms periodic interrupt
     * For now, tick is driven by OS_TmrTskEntry polling in main loop */
}

INT32U OS_GetSysTick(INT32U *count)
{
    if (count != 0) {
        count[0] = g_systicks;
    }
    return g_systicks;
}

void OS_DelayMs(INT32U period)
{
    __delay_ms(period);
}

INT8U OS_InstallTickFun(void (*fun)(void))
{
    INT8U i;
    if (!fun) {
        return 0;
    }
    for (i = 0; i < TICK_FUN_MAX; i++) {
        if (s_tick_fun[i] == 0) {
            s_tick_fun[i] = fun;
            return 1;
        }
    }
    return 0;
}

INT8U OS_UnInstallTickFun(void (*fun)(void))
{
    INT8U i;
    for (i = 0; i < TICK_FUN_MAX; i++) {
        if (s_tick_fun[i] == fun) {
            s_tick_fun[i] = 0;
            return 1;
        }
    }
    return 0;
}

void ClearWatchdog(void)
{
    /* BE-U1000: IWDG not configured yet, stub for compatibility */
}

/* ====== Stubs for ported functions from os_reg.c ====== */

void NVIC_SystemReset(void)
{
    /* BE-U1000: software reset */
    while (1);  /* TODO: use CRU reset */
}

INT8U OS_GetRegTskMax(void)
{
    return 0;  /* No tasks registered in this demo */
}

OS_TSK_TBL_T *OS_GetRegTskInfo(INT16U tskid)
{
    (void)tskid;
    return 0;  /* No task info available */
}
