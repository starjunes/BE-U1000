# BE-U1000 CAN 驱动设计文档

## 1. 概述

本文档基于 Autochip 平台 CAN 驱动架构，结合 BE-U1000 硬件特性，设计适用于车载 Tbox 的 CAN FD 驱动层。

### 1.1 参考项目架构
- **源文件**: `D:\workspace\凯翼\autochip\source\hal\driver\c\hal_can_drv.c` (1715行)
- **核心设计**: 双队列分离、发送 ID 管理、BusOff 恢复、循环队列
- **硬件平台**: Autochip AC784x (CAN FD 控制器)

### 1.2 目标平台
- **MCU**: BE-U1000 (RISC-V)
- **CAN 控制器**: 支持 CAN FD (ISO 11898-1:2015)
- **硬件特性**:
  - 32 个 TX Buffer (bmcu_canfd.h:74)
  - 2 个 RX FIFO (FIFO0/FIFO1)
  - 支持标准帧/扩展帧
  - 支持 CAN 2.0B / CAN FD
  - 硬件过滤器 (标准/扩展 ID 独立配置)
  - 自动重传/禁止重传可配置

---

## 2. 数据结构设计

### 2.1 设备控制块 `CAN_DEV_T`

```c
typedef struct {
    INT8U        status;           // 状态标志位
    INT8U        mode;              // 工作模式：CAN_MODE_E
    CAN_DATA_Q_T recv_norm;        // 普通接收队列
    CAN_DATA_Q_T recv_diag;        // 诊断接收队列（UDS/NM）
    CAN_DATA_Q_T send_queue;       // 发送队列
    INT8U        tx_busy_mask;     // TX Buffer 占用位图（0-7）
} CAN_DEV_T;
```

**状态标志位定义**:
```c
#define CAN_STATUS_OPEN       0x80  // 已打开
#define CAN_STATUS_SENDING    0x01  // 正在发送
#define CAN_STATUS_BUSOFF     0x02  // BusOff 状态
#define CAN_STATUS_PASSIVE    0x04  // 错误被动
```

### 2.2 CAN 数据包 `CAN_DATA_T`

```c
typedef struct {
    INT32U id;              // CAN ID (11位标准帧 / 29位扩展帧)
    INT8U  idtype;          // 标准帧(0) / 扩展帧(1)
    INT8U  datatype;        // 数据帧(0) / 远程帧(1)
    INT8U  dlc;             // 数据长度 (0-8: CAN, 12/16/20/24/32/48/64: CAN FD)
    INT8U  data[64];        // 数据缓冲区
    INT8U  encanfd;         // 使能 CAN FD
    INT8U  brs;             // 波特率切换 (CAN FD)
} CAN_DATA_T;
```

### 2.3 循环队列 `CAN_DATA_Q_T`

```c
typedef struct {
    CAN_DATA_T *pmsg;       // 数据缓冲区指针
    INT16U     used;        // 已使用数量
    INT16U     pos;         // 读位置
    INT16U     max;         // 最大容量
} CAN_DATA_Q_T;
```

**队列容量配置**:
```c
#define CAN_SEND_QUEUE_SIZE      50   // 发送队列
#define CAN_RECV_NORM_SIZE       80   // 普通接收队列
#define CAN_RECV_DIAG_SIZE       40   // 诊断接收队列
```

### 2.4 发送 ID 管理 `CAN_SEND_CFG_T`

```c
typedef enum {
    CAN_SEND_DISABLE = 0,       // 禁止发送
    CAN_SEND_ALL,               // 允许所有
    CAN_SEND_UDS,               // 仅 UDS 诊断
    CAN_SEND_NM,                // 仅网络管理
    CAN_SEND_UDS_NM,            // UDS + NM
    CAN_SEND_UDS_APP,           // UDS + 应用（非 NM）
} CAN_SEND_POLICY_E;

typedef struct {
    CAN_SEND_POLICY_E policy;   // 发送策略
    INT32U uds_id;              // UDS 诊断 ID
    INT32U nm_id;               // 网络管理 ID
    INT32U *whitelist;          // 白名单 ID 数组
    INT8U  whitelist_num;       // 白名单数量
} CAN_SEND_CFG_T;
```

---

## 3. 核心 API 接口

### 3.1 初始化接口

```c
/**
 * @brief  CAN 驱动全局初始化
 * @return 无
 */
void BE_CAN_InitDrv(void);

/**
 * @brief  打开 CAN 通道
 * @param  cfg: 配置参数
 * @return TRUE-成功，FALSE-失败
 */
typedef struct {
    INT8U  com;             // 通道号：CAN_COM_0
    INT32U baud;            // 仲裁段波特率：125K/250K/500K/1M
    INT32U fd_baud;         // 数据段波特率：2M/4M/5M (CAN FD)
    INT8U  mode;            // 工作模式：CAN_MODE_E
    BOOLEAN en_canfd;       // 使能 CAN FD
    BOOLEAN en_abr;         // 自动 BusOff 恢复
} CAN_CFG_T;

BOOLEAN BE_CAN_OpenCan(CAN_CFG_T *cfg);

/**
 * @brief  关闭 CAN 通道
 * @param  com: 通道号
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_CloseCan(INT8U com);

/**
 * @brief  检查 CAN 是否已打开
 * @param  com: 通道号
 * @return TRUE-已打开，FALSE-未打开
 */
BOOLEAN BE_CAN_IsOpened(INT8U com);
```

### 3.2 收发接口

```c
/**
 * @brief  发送 CAN 数据（缓冲发送）
 * @param  com: 通道号
 * @param  data: 数据包指针
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_SendData(INT8U com, CAN_DATA_T *data);

/**
 * @brief  直接发送 CAN 数据（绕过队列）
 * @param  com: 通道号
 * @param  data: 数据包指针
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_SendDataDir(INT8U com, CAN_DATA_T *data);

/**
 * @brief  读取普通接收队列
 * @param  com: 通道号
 * @param  data: 数据包指针
 * @return TRUE-有数据，FALSE-队列空
 */
BOOLEAN BE_CAN_ReadData(INT8U com, CAN_DATA_T *data);

/**
 * @brief  读取诊断接收队列
 * @param  com: 通道号
 * @param  data: 数据包指针
 * @return TRUE-有数据，FALSE-队列空
 */
BOOLEAN BE_CAN_ReadDataDiag(INT8U com, CAN_DATA_T *data);

/**
 * @brief  获取接收队列数据量
 * @param  com: 通道号
 * @return 队列中的数据包数量
 */
INT16U BE_CAN_GetRecvCount(INT8U com);
INT16U BE_CAN_GetRecvDiagCount(INT8U com);
```

### 3.3 过滤器配置

```c
/**
 * @brief  配置过滤器（列表模式）
 * @param  com: 通道号
 * @param  idtype: 标准帧(0) / 扩展帧(1)
 * @param  idnum: ID 数量
 * @param  pfilterid: ID 数组
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_SetFilterList(INT8U com, INT8U idtype, INT8U idnum, INT32U *pfilterid);

/**
 * @brief  配置过滤器（掩码模式）
 * @param  com: 通道号
 * @param  idtype: 标准帧(0) / 扩展帧(1)
 * @param  idnum: ID 数量
 * @param  pfilterid: ID 数组
 * @param  pmaskid: 掩码数组
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_SetFilterMask(INT8U com, INT8U idtype, INT8U idnum, 
                              INT32U *pfilterid, INT32U *pmaskid);

/**
 * @brief  单个过滤器配置
 * @param  com: 通道号
 * @param  index: 过滤器索引 (0-31)
 * @param  idtype: 标准帧(0) / 扩展帧(1)
 * @param  filterid: 过滤 ID
 * @param  maskid: 掩码
 * @param  enable: 使能/禁用
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_SetFilterSingle(INT8U com, INT8U index, INT8U idtype, 
                                INT32U filterid, INT32U maskid, BOOLEAN enable);
```

### 3.4 控制接口

```c
/**
 * @brief  配置发送策略
 * @param  com: 通道号
 * @param  cfg: 发送配置
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_SetSendPolicy(INT8U com, CAN_SEND_CFG_T *cfg);

/**
 * @brief  BusOff 恢复
 * @param  com: 通道号
 * @return TRUE-成功，FALSE-失败
 */
BOOLEAN BE_CAN_BusoffRecovery(INT8U com);

/**
 * @brief  获取 CAN 状态
 * @param  com: 通道号
 * @param  status: 状态结构体指针
 * @return TRUE-成功，FALSE-失败
 */
typedef struct {
    INT8U  rec;             // 接收错误计数
    INT8U  tec;             // 发送错误计数
    BOOLEAN busoff;         // BusOff 标志
    BOOLEAN passive;        // 错误被动标志
    BOOLEAN warning;        // 错误警告标志
} CAN_STATUS_T;

BOOLEAN BE_CAN_GetStatus(INT8U com, CAN_STATUS_T *status);

/**
 * @brief  注册发送回调（用于上报发送数据）
 * @param  callback: 回调函数
 * @return 无
 */
typedef void (*CanSendCallback)(INT8U com, CAN_DATA_T *data);
void BE_CAN_RegisterSendCallback(CanSendCallback callback);
```

---

## 4. 中断处理机制

### 4.1 中断回调注册

```c
/**
 * @brief  CAN 中断回调（由 CLIC 调用）
 * @param  com: 通道号
 * @return 无
 */
void __attribute__((interrupt)) CAN_IRQHandler(void);

// 内部处理函数
static void _can_rx_handler(INT8U com);      // RX FIFO 中断
static void _can_tx_handler(INT8U com);      // TX 完成中断
static void _can_err_handler(INT8U com);     // 错误中断
```

### 4.2 RX 中断处理流程

```c
static void _can_rx_handler(INT8U com) {
    CANFD_RxMsg_TypeDef rx_msg;
    CAN_DATA_T rx_data;
    
    // 循环读取 RX FIFO 直到空
    while (CANFD_GetRxFIFOFillLevel(CANFD0, CANFD_RX_FIFO0) > 0) {
        CANFD_ReadRxFIFO(CANFD0, CANFD_RX_FIFO0, &rx_msg);
        
        // 转换为内部格式
        rx_data.id = (rx_msg.IDE == CANFD_IDE_STD) ? rx_msg.StdId : rx_msg.ExtId;
        rx_data.idtype = rx_msg.IDE;
        rx_data.dlc = _dlc_to_bytes(rx_msg.DLC);
        memcpy(rx_data.data, rx_msg.Data, rx_data.dlc);
        
        // 诊断 ID 分流（可配置）
        if (_is_diag_id(com, rx_data.id)) {
            WriteLoopData_INT(&s_can[com].recv_diag, &rx_data);
        } else {
            WriteLoopData_INT(&s_can[com].recv_norm, &rx_data);
        }
    }
}
```

**关键设计**:
- 诊断 ID 配置化：不硬编码 0x74C/0x7df，通过 `BE_CAN_SetDiagIds()` 配置
- 中断内使用无临界区保护的 `WriteLoopData_INT`

### 4.3 TX 中断处理流程

```c
static void _can_tx_handler(INT8U com) {
    INT8U tx_buf;
    CAN_DATA_T tx_data;
    
    // 清除发送标志（硬件自动清除 TX Buffer）
    s_can[com].status &= ~CAN_STATUS_SENDING;
    
    // 从发送队列取下一帧
    if (ReadLoopData_INT(&s_can[com].send_queue, &tx_data)) {
        tx_buf = _find_free_tx_buffer(com);
        if (tx_buf != CANFD_TX_NO_BUFFER) {
            _start_can_send(com, tx_buf, &tx_data);
        }
    }
}
```

### 4.4 错误中断处理流程

```c
static void _can_err_handler(INT8U com) {
    uint32_t isr = CANFD_GetITStatus(CANFD0);
    
    // BusOff 中断
    if (isr & CANFD_IT_BSOFF) {
        s_can[com].status |= CAN_STATUS_BUSOFF;
        CANFD_ClearITPendingBit(CANFD0, CANFD_IT_BSOFF);
        
        // 触发 BusOff 恢复（如果使能自动恢复）
        if (s_can_cfg[com].en_abr) {
            CANFD_SetOpMode(CANFD0, CANFD_OPMODE_BR);  // 进入 BusOff 恢复模式
        }
    }
    
    // 错误被动
    if (isr & CANFD_IT_ERROR) {
        if (CANFD_GetFlag(CANFD0, CANFD_FLAG_ERRWRN)) {
            s_can[com].status |= CAN_STATUS_PASSIVE;
        }
    }
}
```

---

## 5. 波特率配置

### 5.1 时序参数计算

**BE-U1000 CAN 时钟**: 80MHz (假设)

**仲裁段波特率配置表**:
```c
typedef struct {
    INT16U prescaler;   // 预分频
    INT8U  sjw;         // 同步跳转宽度
    INT16U ts1;         // 时间段1
    INT8U  ts2;         // 时间段2
} CAN_BITRATE_CFG_T;

static const CAN_BITRATE_CFG_T s_can_bitrate[] = {
    // prescaler, sjw, ts1, ts2
    {80,  1, 7, 2},     // 1M:   80MHz / 80 / (1+7+2) = 100kHz → 1MHz (采样点80%)
    {100, 1, 7, 2},     // 800K: 80MHz / 100 / 10 = 800kHz
    {160, 1, 7, 2},     // 500K: 80MHz / 160 / 10 = 500kHz
    {320, 1, 7, 2},     // 250K: 80MHz / 320 / 10 = 250kHz
    {640, 1, 7, 2},     // 125K: 80MHz / 640 / 10 = 125kHz
};
```

**数据段波特率配置表** (CAN FD):
```c
static const CAN_BITRATE_CFG_T s_canfd_bitrate[] = {
    // prescaler, sjw, ts1, ts2
    {40, 1, 7, 2},      // 2M: 80MHz / 40 / 10 = 2MHz
    {20, 1, 7, 2},      // 4M: 80MHz / 20 / 10 = 4MHz
    {16, 1, 7, 2},      // 5M: 80MHz / 16 / 10 = 5MHz
};
```

### 5.2 波特率配置接口

```c
/**
 * @brief  设置 CAN 波特率
 * @param  com: 通道号
 * @param  baud: 仲裁段波特率 (枚举值)
 * @param  fd_baud: 数据段波特率 (枚举值)
 * @return TRUE-成功，FALSE-失败
 */
typedef enum {
    CAN_BAUD_125K = 0,
    CAN_BAUD_250K,
    CAN_BAUD_500K,
    CAN_BAUD_800K,
    CAN_BAUD_1M,
} CAN_BAUD_E;

typedef enum {
    CANFD_BAUD_2M = 0,
    CANFD_BAUD_4M,
    CANFD_BAUD_5M,
} CANFD_BAUD_E;

BOOLEAN BE_CAN_SetBaudrate(INT8U com, CAN_BAUD_E baud, CANFD_BAUD_E fd_baud);
```

---

## 6. 硬件抽象层封装

### 6.1 BE-U1000 HAL 接口映射

| Autochip 接口 | BE-U1000 接口 (bmcu_canfd.h) | 说明 |
|--------------|----------------------------|------|
| `CAN_DRV_Init()` | `CANFD_Init()` | 初始化 |
| `CAN_DRV_Send()` | `CANFD_Transmit()` | 发送 |
| `CAN_DRV_Receive()` | `CANFD_ReadRxFIFO()` | 接收 |
| `CAN_DRV_SetFilter()` | `CANFD_SetFilter()` | 过滤器配置 |
| `CAN_DRV_GetRbufStatus()` | `CANFD_GetRxFIFOFillLevel()` | FIFO 状态 |
| `CAN_DRV_IsTransmitBusy()` | `CANFD_GetTxStatus()` | TX Buffer 状态 |
| `CAN_IsBusOff()` | `CANFD_GetFlag(CANFD_FLAG_BSFR)` | BusOff 检测 |
| `CAN_ExitBusOff()` | `CANFD_SetOpMode(CANFD_OPMODE_BR)` | BusOff 恢复 |

### 6.2 初始化流程

```c
BOOLEAN BE_CAN_OpenCan(CAN_CFG_T *cfg) {
    CANFD_InitStruct_TypeDef init;
    const CAN_BITRATE_CFG_T *ap_cfg, *dp_cfg;
    
    // 1. 参数检查
    if (cfg->com >= CAN_COM_MAX) return FALSE;
    
    // 2. 查表获取波特率配置
    ap_cfg = &s_can_bitrate[cfg->baud];
    dp_cfg = &s_canfd_bitrate[cfg->fd_baud];
    
    // 3. 配置初始化结构体
    init.Mode = _mode_convert(cfg->mode);
    init.AP_Prescaler = ap_cfg->prescaler;
    init.AP_SJW = ap_cfg->sjw;
    init.AP_TS1 = ap_cfg->ts1;
    init.AP_TS2 = ap_cfg->ts2;
    init.DP_Prescaler = dp_cfg->prescaler;
    init.DP_SJW = dp_cfg->sjw;
    init.DP_TS1 = dp_cfg->ts1;
    init.DP_TS2 = dp_cfg->ts2;
    init.DP_TDC = (cfg->fd_baud >= CANFD_BAUD_2M) ? ENABLE : DISABLE;
    init.DP_TDCOFF = 0;
    init.BRSD = DISABLE;
    init.DAR = DISABLE;     // 使能自动重传
    init.DPEE = DISABLE;
    init.ABR = cfg->en_abr ? ENABLE : DISABLE;
    
    // 4. GPIO 复用配置
    _can_gpio_init(cfg->com);
    
    // 5. 初始化硬件
    CANFD_Init(CANFD0, &init);
    
    // 6. 配置中断
    CANFD_ITConfig(CANFD0, CANFD_IT_RXOK | CANFD_IT_TXOK | CANFD_IT_ERROR | CANFD_IT_BSOFF, ENABLE);
    CLIC_SetPriority(CANFD_IRQn, 2);
    CLIC_EnableIRQ(CANFD_IRQn);
    
    // 7. 初始化队列
    InitLoopData(&s_can[cfg->com].recv_norm, ...);
    InitLoopData(&s_can[cfg->com].recv_diag, ...);
    InitLoopData(&s_can[cfg->com].send_queue, ...);
    
    // 8. 启动 CAN
    CANFD_SetOpMode(CANFD0, CANFD_OPMODE_NORMAL);
    s_can[cfg->com].status = CAN_STATUS_OPEN;
    
    return TRUE;
}
```

---

## 7. 注册表配置

### 7.1 CAN 注册表 `BE_can_reg.def`

```c
// CAN_DEF(com, can_instance, tx_pin_port, tx_pin_num, rx_pin_port, rx_pin_num)
CAN_DEF(CAN_COM_0, CANFD0, CRU_PORT_A, 12, CRU_PORT_A, 13)
```

### 7.2 注册表头文件 `BE_can_reg.h`

```c
#ifndef BE_CAN_REG_H
#define BE_CAN_REG_H

typedef enum {
    #define CAN_DEF(com, ...) com,
    #include "BE_can_reg.def"
    #undef CAN_DEF
    CAN_COM_MAX
} CAN_COM_E;

typedef struct {
    CANFD_TypeDef *can_base;    // CAN 基地址
    INT8U         tx_port;      // TX 引脚端口
    INT8U         tx_pin;       // TX 引脚编号
    INT8U         rx_port;      // RX 引脚端口
    INT8U         rx_pin;       // RX 引脚编号
} CAN_REG_T;

const CAN_REG_T* BE_CAN_GetRegInfo(INT8U com);

#endif
```

---

## 8. 移植关键点

### 8.1 保留的设计
✅ **双队列分离**: 普通/诊断队列分离，保证诊断优先级  
✅ **发送 ID 管理**: 灵活的白名单/策略配置  
✅ **循环队列**: 临界区保护清晰  
✅ **状态机驱动发送**: 中断驱动队列消费  

### 8.2 需要改进的设计
❌ **硬编码诊断 ID**: 改为可配置 `BE_CAN_SetDiagIds()`  
❌ **BusOff 恢复禁用**: 改为可选，默认使能自动恢复  
❌ **发送超时处理**: 当前被禁用，建议保留并默认使能  
❌ **STB 控制**: BE-U1000 可能不需要外部 STB 引脚  

### 8.3 待确认的硬件细节
⚠️ **时钟频率**: 假设 80MHz，需查阅数据手册  
⚠️ **TX Buffer 数量**: bmcu_canfd.h 显示 32 个，需确认实际可用数量  
⚠️ **中断优先级**: 需与其他外设协调  
⚠️ **GPIO 复用**: 需查阅引脚复用表  

---

## 9. 实现优先级

### Phase 1: 基础驱动 (P0)
- [ ] 数据结构定义
- [ ] 初始化/打开/关闭接口
- [ ] 基础收发接口（缓冲发送/读取）
- [ ] 中断处理（RX/TX/ERR）
- [ ] 循环队列实现

### Phase 2: 高级功能 (P1)
- [ ] 过滤器配置（列表/掩码模式）
- [ ] 发送 ID 管理
- [ ] 诊断队列分离
- [ ] BusOff 恢复

### Phase 3: 测试验证 (P2)
- [ ] 回环模式测试
- [ ] 发送接收压力测试
- [ ] 错误恢复测试
- [ ] 与上层 MMI 集成测试

---

## 10. 参考文件清单

**Autochip 参考**:
- `D:\workspace\凯翼\autochip\source\hal\driver\c\hal_can_drv.c` (1715行)
- `D:\workspace\凯翼\autochip\source\hal\driver\h\hal_can_drv.h`
- `D:\workspace\凯翼\autochip\source\hal\driver\h\hal_can_reg.h`
- `can_hw.h` (硬件驱动接口)

**BE-U1000 SDK**:
- `Drivers/HAL/Inc/bmcu_canfd.h` (硬件抽象层)
- `Drivers/HAL/Src/bmcu_canfd.c`
- BE-U1000 用户手册（波特率计算、中断配置）

---

**文档版本**: v1.0  
**创建日期**: 2026-06-18  
**作者**: 刘俊  
