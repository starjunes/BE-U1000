/**
 *****************************************************************************
 *  @file       source/hal/kernal/h/os_include.h
 *  @brief      BE-U1000 unified include (replaces ARM AutoChips headers)
 *****************************************************************************
 */
#ifndef OS_INCLUDE_H
#define OS_INCLUDE_H

/* ====== BE-U1000 SDK headers ====== */
#include "bmcu_common.h"
#include "bmcu_cru.h"
#include "bmcu_uart.h"
#include "bmcu_gpio.h"
#include "bmcu_dma.h"
#include "bmcu_eflash.h"

#include "bsp.h"

/* ====== User kernel headers ====== */
#include "os_type.h"
#include "os_struct.h"
#include "os_config.h"
#include "os_timer.h"
#include "os_errman.h"
#include "os_qmsg.h"
#include "os_bsp.h"
#include "os_reg.h"

/* ====== Hal config ====== */
#include "clock_config.h"
#include "hal_config.h"

#endif /* OS_INCLUDE_H */
