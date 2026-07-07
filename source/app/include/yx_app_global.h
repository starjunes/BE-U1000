#ifndef YX_APP_GLOBAL_H
#define YX_APP_GLOBAL_H

#include "os_type.h"

/* Global variables for 1f01 frame counter */
extern INT32U temp_1f01_cnt;
extern INT32U temp_1f01_print_tick;
extern INT32U temp_1f01_last_cnt;
extern INT32U temp_1f01_lost;     /* 丢包计数 */
extern INT32U temp_1f01_last_pak;
extern INT8U  temp_1f01_pak_inited;
extern INT32U temp_1f01_lost;
extern INT32U temp_1f01_lost_last;

#endif