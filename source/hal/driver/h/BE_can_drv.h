/******************************************************************************
**
** Filename:     BE_can_drv.h
** Copyright:
** Description:  CAN 驱动头文件
**
*******************************************************************************
**             Revision history
**-----------------------------------------------------------------------------
**| 2026/06/18 | 刘俊 |  创建文件
*******************************************************************************/
#ifndef BE_CAN_DRV_H
#define BE_CAN_DRV_H

#include "os_type.h"
#include "BE_can_reg.h"

/*
********************************************************************************
* 宏定义
********************************************************************************
*/
#define CAN_SEND_QUEUE_SIZE      50   /* 发送队列 */
#define CAN_RECV_NORM_SIZE       80   /* 普通接收队列 */
#define CAN_RECV_DIAG_SIZE       40   /* 诊断接收队列 */

/* 状态标志位 */
#define CAN_STATUS_OPEN          0x80  /* 已打开 */
#define CAN_STATUS_SENDING       0x01  /* 正在发送 */
#define CAN_STATUS_BUSOFF        0x02  /* BusOff 状态 */
#define CAN_STATUS_PASSIVE       0x04  /* 错误被动 */

/*
********************************************************************************
* 枚举定义
********************************************************************************
*/

/* 工作模式 */
typedef enum {
    CAN_MODE_NORMAL = 0,        /* 正常模式 */
    CAN_MODE_LOOPBACK,          /* 回环模式 */
    CAN_MODE_SILENT,            /* 静默模式 */
    CAN_MODE_SILENT_LOOPBACK,   /* 静默回环模式 */
} CAN_MODE_E;

/* 仲裁段波特率 */
typedef enum {
    CAN_BAUD_125K = 0,
    CAN_BAUD_250K,
    CAN_BAUD_500K,
    CAN_BAUD_800K,
    CAN_BAUD_1M,
    CAN_BAUD_MAX
} CAN_BAUD_E;

/* 数据段波特率 (CAN FD) */
typedef enum {
    CANFD_BAUD_2M = 0,
    CANFD_BAUD_4M,
    CANFD_BAUD_5M,
    CANFD_BAUD_MAX
} CANFD_BAUD_E;

/* 发送策略 */
typedef enum {
    CAN_SEND_DISABLE = 0,       /* 禁止发送 */
    CAN_SEND_ALL,               /* 允许所有 */
    CAN_SEND_UDS,               /* 仅 UDS 诊断 */
    CAN_SEND_NM,                /* 仅网络管理 */
    CAN_SEND_UDS_NM,            /* UDS + NM */
    CAN_SEND_UDS_APP,           /* UDS + 应用（非 NM）*/
} CAN_SEND_POLICY_E;

/*
********************************************************************************
* 结构体定义
********************************************************************************
*/

/* CAN 数据包 */
typedef struct {
    INT32U id;              /* CAN ID (11位标准帧 / 29位扩展帧) */
    INT8U  idtype;          /* 标准帧(0) / 扩展帧(1) */
    INT8U  datatype;        /* 数据帧(0) / 远程帧(1) */
    INT8U  dlc;             /* 数据长度 (0-8: CAN, 12/16/20/24/32/48/64: CAN FD) */
    INT8U  data[64];        /* 数据缓冲区 */
    INT8U  encanfd;         /* 使能 CAN FD */
    INT8U  brs;             /* 波特率切换 (CAN FD) */
} CAN_DATA_T;

/* CAN 配置 */
typedef struct {
    INT8U   com;            /* 通道号 */
    INT8U   baud;           /* 仲裁段波特率：CAN_BAUD_E */
    INT8U   fd_baud;        /* 数据段波特率：CANFD_BAUD_E */
    INT8U   mode;           /* 工作模式：CAN_MODE_E */
    BOOLEAN en_canfd;       /* 使能 CAN FD */
    BOOLEAN en_abr;         /* 自动 BusOff 恢复 */
} CAN_CFG_T;

/* CAN 状态 */
typedef struct {
    INT8U   rec;            /* 接收错误计数 */
    INT8U   tec;            /* 发送错误计数 */
    BOOLEAN busoff;         /* BusOff 标志 */
    BOOLEAN passive;        /* 错误被动标志 */
    BOOLEAN warning;        /* 错误警告标志 */
} CAN_STATUS_T;

/* 发送配置 */
typedef struct {
    CAN_SEND_POLICY_E policy;   /* 发送策略 */
    INT32U uds_id;              /* UDS 诊断 ID */
    INT32U nm_id;               /* 网络管理 ID */
} CAN_SEND_CFG_T;

/*
********************************************************************************
* 函数声明
********************************************************************************
*/

/* 初始化接口 */
void BE_CAN_InitDrv(void);
BOOLEAN BE_CAN_OpenCan(CAN_CFG_T *cfg);
BOOLEAN BE_CAN_CloseCan(INT8U com);
BOOLEAN BE_CAN_IsOpened(INT8U com);

/* 收发接口 */
BOOLEAN BE_CAN_SendData(INT8U com, CAN_DATA_T *data);
BOOLEAN BE_CAN_SendDataDir(INT8U com, CAN_DATA_T *data);
BOOLEAN BE_CAN_ReadData(INT8U com, CAN_DATA_T *data);
BOOLEAN BE_CAN_ReadDataDiag(INT8U com, CAN_DATA_T *data);
INT16U BE_CAN_GetRecvCount(INT8U com);
INT16U BE_CAN_GetRecvDiagCount(INT8U com);

/* 过滤器配置 */
BOOLEAN BE_CAN_SetFilterList(INT8U com, INT8U idtype, INT8U idnum, INT32U *pfilterid);
BOOLEAN BE_CAN_SetFilterMask(INT8U com, INT8U idtype, INT8U idnum,
                              INT32U *pfilterid, INT32U *pmaskid);
BOOLEAN BE_CAN_SetFilterSingle(INT8U com, INT8U index, INT8U idtype,
                                INT32U filterid, INT32U maskid, BOOLEAN enable);

/* 控制接口 */
BOOLEAN BE_CAN_SetDiagIds(INT8U com, INT8U idnum, INT32U *pdiagids);
BOOLEAN BE_CAN_SetSendPolicy(INT8U com, CAN_SEND_CFG_T *cfg);
BOOLEAN BE_CAN_BusoffRecovery(INT8U com);
BOOLEAN BE_CAN_GetStatus(INT8U com, CAN_STATUS_T *status);

/* 回调注册 */
typedef void (*CanSendCallback)(INT8U com, CAN_DATA_T *data);
void BE_CAN_RegisterSendCallback(CanSendCallback callback);

#endif /* BE_CAN_DRV_H */
