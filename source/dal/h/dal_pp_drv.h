/* Stub header for dal_pp_drv.h */
#ifndef DAL_PP_DRV_H
#define DAL_PP_DRV_H

#include "os_type.h"

/* Stub functions */
#define PP_RESET_ 0
#define PP_ID_LOG 1

typedef struct {
    INT8U flag;
} LOG_FLAG_T;

static inline void DAL_PP_ReadParaByID(INT8U id, INT8U *buf, INT16U len) { (void)id; (void)buf; (void)len; }
static inline void DAL_PP_StoreParaByID(INT8U id, INT8U *buf, INT16U len) { (void)id; (void)buf; (void)len; }

#endif /* DAL_PP_DRV_H */
