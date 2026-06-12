/**
 *****************************************************************************
 *  @file       source/hal/kernal/c/os_bsp.c
 *  @brief      BE-U1000 BSP abstraction
 *
 *              CLINT mtime as SysTick replacement:
 *              - mtime: RISC-V 64-bit free-running counter
 *              - mtimecmp: compare register, triggers IRQ #7 (CLIC_MT_IRQn)
 *              - Equivalent to ARM SysTick_IRQn
 *              - Timer_IRQHandler: advances mtimecmp by 1ms, calls OS_SysTickHandler
 *****************************************************************************
 */
#include "os_include.h"
#include "os_timer.h"
#include "be_u1000.h"
#include "bmcu_cru.h"

/* g_systicks is defined in os_timer.c (GLOBALS_TIMER) */

#define TICK_FUN_MAX    6
static void (*s_tick_fun[TICK_FUN_MAX])(void);
static uint32_t mtime_ticks_per_ms;

/**
 * RISC-V Machine Timer interrupt handler (IRQ #7 = CLIC_MT_IRQn).
 * Equivalent to ARM SysTick_Handler.
 *
 * NOTE: __attribute__((interrupt)) is MANDATORY on RISC-V.
 * It generates 'mret' instead of 'ret', which restores mstatus.MIE
 * so subsequent interrupts can fire.
 */
void __attribute__((interrupt)) Timer_IRQHandler(void)
{
    volatile uint32_t msb, lsb, msb2;
    uint64_t now, cmp;

    /* Read mtime atomically */
    do {
        msb  = *(volatile uint32_t *)CLINT_MTIMEH;
        lsb  = *(volatile uint32_t *)CLINT_MTIMEL;
        msb2 = *(volatile uint32_t *)CLINT_MTIMEH;
    } while (msb != msb2);
    now = (((uint64_t)msb) << 32) | lsb;

    cmp = now + mtime_ticks_per_ms;

    /* Write new mtimecmp */
    msb = (uint32_t)((cmp >> 32) & 0xFFFFFFFFUL);
    lsb = (uint32_t)(cmp & 0xFFFFFFFFUL);
    *(volatile uint32_t *)CLINT_MTIMECMP0L = 0xFFFFFFFFUL;
    *(volatile uint32_t *)CLINT_MTIMECMP0H = msb;
    *(volatile uint32_t *)CLINT_MTIMECMP0L = lsb;

    OS_SysTickHandler();
}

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

static void _MTIME_SysTick_Init(void)
{
    /* Calibrate mtime frequency at runtime (CCLK≠mtime clock on BE-U1000).
     * Read mtime, delay 1ms via CCLK 1MHz timer, measure difference. */
    uint32_t start = *(volatile uint32_t *)CLINT_MTIMEL;
    __delay_ms(1);
    uint32_t end   = *(volatile uint32_t *)CLINT_MTIMEL;
    mtime_ticks_per_ms = end - start;
    /* mtime runs at ~1MHz on BE-U1000 (CCLK/100), measured ~1000 ticks/ms.
     * If calibration fails (0), default to 1000 so we get a ~1ms tick. */
    if (mtime_ticks_per_ms == 0) mtime_ticks_per_ms = 1000;

    /* Configure CLIC for machine timer interrupt */
    CLIC_ConfigIRQ(CLIC_MT_IRQn,                    /* IRQ #7 = SysTick equivalent */
                   CLIC_INTATTR_MODE_MACHINE,
                   1U, 1U,
                   CLIC_INTATTR_SHV_VECTORED,
                   CLIC_INTATTR_TRIG_TYPE_LEVEL,
                   CLIC_INTATTR_TRIG_POL_P);
    CLIC_EnableIRQ(CLIC_MT_IRQn);

    /* RISC-V also requires mie.MTIE at CPU core level */
    CSR_SET(CSR_MIE, (1UL << CLIC_MT_IRQn));
}

void OS_SysTickStartup(void)
{
    INT32U i;
    for (i = 0; i < TICK_FUN_MAX; i++) {
        s_tick_fun[i] = 0;
    }
    g_systicks = 0;

    _MTIME_SysTick_Init();

    /* Set first mtimecmp = now + 1ms */
    volatile uint32_t msb, lsb, msb2;
    uint64_t now;
    do {
        msb  = *(volatile uint32_t *)CLINT_MTIMEH;
        lsb  = *(volatile uint32_t *)CLINT_MTIMEL;
        msb2 = *(volatile uint32_t *)CLINT_MTIMEH;
    } while (msb != msb2);
    now = (((uint64_t)msb) << 32) | lsb;

    uint64_t next = now + mtime_ticks_per_ms;
    msb = (uint32_t)((next >> 32) & 0xFFFFFFFFUL);
    lsb = (uint32_t)(next & 0xFFFFFFFFUL);
    *(volatile uint32_t *)CLINT_MTIMECMP0L = 0xFFFFFFFFUL;
    *(volatile uint32_t *)CLINT_MTIMECMP0H = msb;
    *(volatile uint32_t *)CLINT_MTIMECMP0L = lsb;
}

INT32U OS_GetSysTick(INT32U *count)
{
    if (count != 0) { count[0] = g_systicks; }
    return g_systicks;
}

void OS_DelayMs(INT32U period)
{
    __delay_ms(period);
}

INT8U OS_InstallTickFun(void (*fun)(void))
{
    INT8U i;
    if (!fun) return 0;
    for (i = 0; i < TICK_FUN_MAX; i++) {
        if (s_tick_fun[i] == 0) { s_tick_fun[i] = fun; return 1; }
    }
    return 0;
}

INT8U OS_UnInstallTickFun(void (*fun)(void))
{
    INT8U i;
    for (i = 0; i < TICK_FUN_MAX; i++) {
        if (s_tick_fun[i] == fun) { s_tick_fun[i] = 0; return 1; }
    }
    return 0;
}

void ClearWatchdog(void)  { WDT0->CRR = 0x76U; }

void SystemReset(void)    { __disable_irq(); WDT0->TORR = 0x0U; WDT0->CR = 0x1U; while (1); }

