# BE-U1000 CAN 驱动快速使用指南

## 快速开始

### 1. 集成到项目

#### 方法 A: 添加到现有工程
1. 将驱动文件添加到工程：
   ```
   source/hal/driver/c/BE_can_drv.c
   source/hal/driver/c/BE_can_reg.c
   source/hal/driver/h/BE_can_drv.h
   source/hal/driver/h/BE_can_reg.h
   source/hal/driver/h/BE_can_reg.def
   ```

2. 添加头文件路径：
   ```
   source/hal/driver/h/
   ```

3. 在应用代码中包含头文件：
   ```c
   #include "BE_can_drv.h"
   ```

#### 方法 B: 运行测试程序
1. 添加测试文件到工程：
   ```
   source/hal/driver/test/BE_can_test.c
   source/hal/driver/test/BE_can_test_main.c
   ```

2. 编译并烧录

3. 通过串口查看测试结果

---

## 基础使用示例

### 示例 1: 基础收发 (回环模式)

```c
#include "BE_can_drv.h"

void can_loopback_test(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;
    INT8U i;

    /* 1. 初始化驱动 */
    BE_CAN_InitDrv();

    /* 2. 配置并打开 CAN */
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;          // 500K 波特率
    cfg.fd_baud = CANFD_BAUD_2M;       // CAN FD 数据段 2M
    cfg.mode = CAN_MODE_LOOPBACK;      // 回环模式
    cfg.en_canfd = FALSE;              // 使用标准 CAN
    cfg.en_abr = TRUE;                 // 使能自动 BusOff 恢复

    if (!BE_CAN_OpenCan(&cfg)) {
        printf("CAN 打开失败\n");
        return;
    }

    /* 3. 准备发送数据 */
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x123;                // CAN ID
    tx_data.idtype = 0;                // 标准帧
    tx_data.datatype = 0;              // 数据帧
    tx_data.dlc = 8;                   // 数据长度
    for (i = 0; i < 8; i++) {
        tx_data.data[i] = i + 0x10;
    }

    /* 4. 发送数据 */
    if (BE_CAN_SendData(CAN_COM_0, &tx_data)) {
        printf("发送成功\n");
    }

    /* 5. 等待接收 */
    delay_ms(10);

    /* 6. 读取数据 */
    if (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
        printf("接收成功: ID=0x%03X, DLC=%d\n", rx_data.id, rx_data.dlc);
        for (i = 0; i < rx_data.dlc; i++) {
            printf("  Data[%d] = 0x%02X\n", i, rx_data.data[i]);
        }
    }

    /* 7. 关闭 CAN */
    BE_CAN_CloseCan(CAN_COM_0);
}
```

---

### 示例 2: 正常模式收发

```c
void can_normal_test(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data, rx_data;

    BE_CAN_InitDrv();

    /* 配置为正常模式 */
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_NORMAL;        // 正常模式
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;

    BE_CAN_OpenCan(&cfg);

    /* 周期性发送 */
    while (1) {
        /* 发送数据 */
        memset(&tx_data, 0, sizeof(tx_data));
        tx_data.id = 0x100;
        tx_data.dlc = 8;
        tx_data.data[0] = 0xAA;
        BE_CAN_SendData(CAN_COM_0, &tx_data);

        /* 检查接收 */
        if (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
            printf("收到: ID=0x%03X\n", rx_data.id);
        }

        delay_ms(100);
    }
}
```

---

### 示例 3: 配置过滤器

```c
void can_filter_setup(void)
{
    CAN_CFG_T cfg;
    INT32U filter_ids[4] = {0x100, 0x200, 0x300, 0x400};

    BE_CAN_InitDrv();

    /* 打开 CAN */
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_NORMAL;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;
    BE_CAN_OpenCan(&cfg);

    /* 方法 1: 列表模式 (精确匹配) */
    BE_CAN_SetFilterList(CAN_COM_0, 0, 4, filter_ids);

    /* 方法 2: 掩码模式 (范围匹配) */
    INT32U filter_id = 0x100;
    INT32U mask_id = 0x7F0;  // 匹配 0x100-0x10F
    BE_CAN_SetFilterSingle(CAN_COM_0, 0, 0, filter_id, mask_id, TRUE);

    /* 现在只能接收配置的 ID */
}
```

---

### 示例 4: CAN FD 64 字节传输

```c
void can_fd_test(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T tx_data;
    INT8U i;

    BE_CAN_InitDrv();

    /* 配置 CAN FD */
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;          // 仲裁段 500K
    cfg.fd_baud = CANFD_BAUD_2M;       // 数据段 2M
    cfg.mode = CAN_MODE_LOOPBACK;
    cfg.en_canfd = TRUE;               // 使能 CAN FD
    cfg.en_abr = TRUE;

    BE_CAN_OpenCan(&cfg);

    /* 发送 64 字节 CAN FD 帧 */
    memset(&tx_data, 0, sizeof(tx_data));
    tx_data.id = 0x200;
    tx_data.idtype = 0;
    tx_data.dlc = 64;                  // 64 字节
    tx_data.encanfd = 1;               // CAN FD 帧
    tx_data.brs = 1;                   // 波特率切换

    for (i = 0; i < 64; i++) {
        tx_data.data[i] = i;
    }

    BE_CAN_SendData(CAN_COM_0, &tx_data);
}
```

---

### 示例 5: 诊断队列使用

```c
void can_diag_queue(void)
{
    CAN_CFG_T cfg;
    CAN_DATA_T rx_data;
    INT32U diag_ids[2] = {0x74C, 0x7DF};

    BE_CAN_InitDrv();
    
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_NORMAL;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;
    BE_CAN_OpenCan(&cfg);

    /* 配置诊断 ID */
    BE_CAN_SetDiagIds(CAN_COM_0, 2, diag_ids);

    /* 主循环 */
    while (1) {
        /* 处理普通数据 */
        while (BE_CAN_ReadData(CAN_COM_0, &rx_data)) {
            printf("普通: ID=0x%03X\n", rx_data.id);
        }

        /* 处理诊断数据 (优先处理) */
        while (BE_CAN_ReadDataDiag(CAN_COM_0, &rx_data)) {
            printf("诊断: ID=0x%03X\n", rx_data.id);
            // 调用 UDS 协议栈处理
        }

        delay_ms(10);
    }
}
```

---

### 示例 6: 发送策略控制

```c
void can_send_policy(void)
{
    CAN_CFG_T cfg;
    CAN_SEND_CFG_T send_cfg;

    BE_CAN_InitDrv();
    
    memset(&cfg, 0, sizeof(cfg));
    cfg.com = CAN_COM_0;
    cfg.baud = CAN_BAUD_500K;
    cfg.mode = CAN_MODE_NORMAL;
    cfg.en_canfd = FALSE;
    cfg.en_abr = TRUE;
    BE_CAN_OpenCan(&cfg);

    /* 配置发送策略: 只允许 UDS 诊断和应用数据 */
    memset(&send_cfg, 0, sizeof(send_cfg));
    send_cfg.policy = CAN_SEND_UDS_APP;
    send_cfg.uds_id = 0x74C;
    send_cfg.nm_id = 0x600;
    BE_CAN_SetSendPolicy(CAN_COM_0, &send_cfg);

    /* 现在只能发送 UDS (0x74C) 和非 NM (非 0x600) 的帧 */
}
```

---

### 示例 7: 状态监控

```c
void can_status_monitor(void)
{
    CAN_STATUS_T status;

    while (1) {
        /* 获取状态 */
        if (BE_CAN_GetStatus(CAN_COM_0, &status)) {
            printf("REC: %d, TEC: %d\n", status.rec, status.tec);

            /* 检查 BusOff */
            if (status.busoff) {
                printf("检测到 BusOff，正在恢复...\n");
                BE_CAN_BusoffRecovery(CAN_COM_0);
            }

            /* 检查错误被动 */
            if (status.passive) {
                printf("警告: 进入错误被动状态\n");
            }
        }

        delay_ms(1000);
    }
}
```

---

## 常用配置

### 波特率配置表

| 应用场景 | 仲裁段 | 数据段 | 配置 |
|---------|-------|--------|------|
| 标准汽车 CAN | 500K | - | `cfg.baud = CAN_BAUD_500K` |
| 低速 CAN | 125K | - | `cfg.baud = CAN_BAUD_125K` |
| 高速 CAN | 1M | - | `cfg.baud = CAN_BAUD_1M` |
| CAN FD 标准 | 500K | 2M | `cfg.baud = CAN_BAUD_500K; cfg.fd_baud = CANFD_BAUD_2M` |
| CAN FD 高速 | 1M | 5M | `cfg.baud = CAN_BAUD_1M; cfg.fd_baud = CANFD_BAUD_5M` |

### 发送策略说明

| 策略 | 说明 | 使用场景 |
|-----|------|---------|
| `CAN_SEND_DISABLE` | 禁止所有发送 | 测试/调试 |
| `CAN_SEND_ALL` | 允许所有 ID | 正常应用 |
| `CAN_SEND_UDS` | 仅 UDS 诊断 | 刷写模式 |
| `CAN_SEND_NM` | 仅网络管理 | NM 唤醒 |
| `CAN_SEND_UDS_NM` | UDS + NM | 诊断模式 |
| `CAN_SEND_UDS_APP` | UDS + 应用 | 在线诊断 |

---

## API 快速参考

### 初始化
```c
void BE_CAN_InitDrv(void);                      // 驱动初始化
BOOLEAN BE_CAN_OpenCan(CAN_CFG_T *cfg);         // 打开通道
BOOLEAN BE_CAN_CloseCan(INT8U com);             // 关闭通道
BOOLEAN BE_CAN_IsOpened(INT8U com);             // 检查状态
```

### 收发
```c
BOOLEAN BE_CAN_SendData(INT8U com, CAN_DATA_T *data);      // 缓冲发送
BOOLEAN BE_CAN_SendDataDir(INT8U com, CAN_DATA_T *data);   // 直接发送
BOOLEAN BE_CAN_ReadData(INT8U com, CAN_DATA_T *data);      // 读普通队列
BOOLEAN BE_CAN_ReadDataDiag(INT8U com, CAN_DATA_T *data);  // 读诊断队列
INT16U BE_CAN_GetRecvCount(INT8U com);                      // 获取队列数量
```

### 配置
```c
BOOLEAN BE_CAN_SetFilterList(...);             // 配置过滤器列表
BOOLEAN BE_CAN_SetFilterMask(...);             // 配置过滤器掩码
BOOLEAN BE_CAN_SetFilterSingle(...);           // 配置单个过滤器
BOOLEAN BE_CAN_SetDiagIds(...);                // 配置诊断 ID
BOOLEAN BE_CAN_SetSendPolicy(...);             // 配置发送策略
```

### 控制
```c
BOOLEAN BE_CAN_BusoffRecovery(INT8U com);      // BusOff 恢复
BOOLEAN BE_CAN_GetStatus(...);                 // 获取状态
void BE_CAN_RegisterSendCallback(...);         // 注册发送回调
```

---

**版本**: v1.0  
**日期**: 2026-06-18
