# 蓝牙通信模块重构计划书

## 1. 重构背景与目标

当前蓝牙模块 (`yx_bluetooth.c`) 是一个典型的"上帝对象 (God Object)"，集成了硬件驱动、协议栈、车控业务、LIN网关等多种功能，代码量大且耦合度高，不利于新协议的开发和维护。

**本次重构目标：**
1.  **分层解耦**：将代码拆分为链路层、协议层、业务层，每层职能单一。
2.  **提升可维护性**：使新协议（如新蓝牙钥匙协议）的开发只需修改业务层，无需改动底层。
3.  **增强稳定性**：引入环形缓冲、状态机优化等机制，提升通信鲁棒性。

---

## 2. 总体架构设计

我们将原有的单体文件拆分为三个独立的子模块：

| 层次 | 模块名 | 核心职责 | 依赖关系 |
| :--- | :--- | :--- | :--- |
| **L3 业务层** | `yx_bt_mmn` | 对接App业务（车控、升级、参数），管理LIN网关 | 依赖 L2, L1 |
| **L2 协议层** | `yx_bt_core` | 负责协议封包/解包、握手保活、命令分发 | 依赖 L1 |
| **L1 链路层** | `yx_bt_link` | 负责UART/GPIO驱动、电源管理、字节流收发 | 无依赖 (仅HAL) |

---

## 3. 详细重构方案

### 3.1 第一阶段：文件拆分与结构迁移

**目标**：将所有全局变量、结构体定义、函数按职责物理分离到新文件。

#### 3.1.1 链路层 `yx_bt_link.c/.h`
**迁移内容**：
- **结构体**：
  - `BT_PWR_STEP_E` / `BT_POWMAN_T` (电源状态机)
  - `RCB_T` (接收缓冲区控制块)
  - `LIN_SND_LOOP_T` (LIN 物理发送队列)
- **函数**：
  - `BT_UartOpen` / `BT_UartClose`
  - `BT_PowerManProc` / `BT_PowerReset`
  - `RecvHandle` (UART中断接收)
  - `YX_BLUETOOTH_DirSend` (仅保留底层Write寄存器逻辑，去除组包逻辑)
  - `BT_LinSendLoopHdl` (LIN底层发送任务)

#### 3.1.2 协议层 `yx_bt_core.c/.h`
**迁移内容**：
- **结构体**：
  - `BT_PROTOL_E` (协议指令枚举)
  - `STRCMD` (指令分发表)
  - `BLUE_CB_T` (协议解析状态机)
- **函数**：
  - `HandleFrame` / `FindFrameHead` (解包逻辑)
  - `BT_CommandHdl` (指令分发器)
  - `BT_LinkProc` (链路逻辑状态机)
  - `BT_SendSetupLinkCommand` / `BT_SendBeatCommand` (握手与心跳)

#### 3.1.3 业务层 `yx_bt_mmn.c/.h`
**迁移内容**：
- **结构体**：
  - `BLE_TCB_T` (业务主控)
  - `BT_POS_MSG_...` (位置业务)
  - `BT_NODE_CFG_T` (LIN自动标定)
  - `LIN_REQ_T` / `LIN_DATA_REQ_T` (LIN业务队列)
- **函数**：
  - `BT_ReportCarCtrlResultLog` (车控上报)
  - `BT_BtPosMsgHdl` (位置防抖与鉴权)
  - `BT_ReqLinData...` (LIN网关调度)
  - `YX_BT_SetBtPara` / `GetBtPara` (参数管理)

---

### 3.2 第二阶段：接口标准化与解耦

**目标**：切断全局变量的直接访问，改为通过 API 通信。

#### 3.2.1 链路层接口 (L1 API)
```c
// 初始化
void BT_Link_Init(void);
// 任务 (放在OS 10ms任务中)
void BT_Link_PowerTask(void);
// 发送字节流 (供L2调用)
BOOLEAN BT_Link_SendBytes(INT8U* data, INT16U len);
// 读取接收缓冲区 (供L2调用)
INT16U BT_Link_ReadRingBuf(INT8U* buf, INT16U max_len);
// 硬件复位
void BT_Link_HardReset(void);
```

#### 3.2.2 协议层接口 (L2 API)
```c
// 核心任务
void BT_Core_Task(void);
// 注册业务回调 (关键解耦点)
typedef void (*BtCmdCb)(INT8U* data, INT16U len);
void BT_Core_RegisterCmd(INT8U cmd_id, BtCmdCb cb);
// 发送协议指令 (供L3调用)
void BT_Core_SendCmd(INT8U cmd_id, INT8U* payload, INT16U len);
// 查询连接状态
BOOLEAN BT_Core_IsConnected(void);
```

#### 3.2.3 业务层实现 (L3 Implementation)
```c
// 在初始化时注册关系
void YX_BT_MMN_Init(void) {
    BT_Core_RegisterCmd(BT_CMD_CAR_CTRL,  BT_HdlCarCtrl);
    BT_Core_RegisterCmd(BT_CMD_LIN_REQ,   BT_HdlLinReq);
    // ...
}
```

---

### 3.3 第三阶段：关键逻辑优化

**目标**：在重构过程中修复旧架构的隐患。

1.  **接收缓冲 RingBuffer 化**：
    *   **旧**：`rbuf[1024]` 线性缓冲，状态机直接操作。
    *   **新**：引入通用 `RingBuffer`，UART中断只负责 `Push`，协议层任务负责 `Pop` 和解析。彻底解决高速收发并发冲突。
2.  **超时机制时间戳化**：
    *   **旧**：`if (++wait >= 10)` (依赖任务周期)。
    *   **新**：`if (OS_TimeDiff(start_tick) >= 100)` (依赖真实时间)。
3.  **LIN 调度队列独立化**：
    *   将 `LIN_REQ_T` 相关逻辑封装成独立的 `LinGateway` 子模块，与蓝牙业务完全解耦。

---

## 4. 实施步骤

1.  **准备环境**：备份当前代码，建立新的文件夹 `source/app/bluetooth_new/`。
2.  **创建文件**：新建上述 6 个头文件 (.c/.h)，暂时为空。
3.  **搬运L1**：将驱动层代码剪切到 `yx_bt_link.c`，修复编译错误（头文件引用）。
4.  **搬运L2**：将协议层代码剪切到 `yx_bt_core.c`，并调用 L1 的新接口。
5.  **搬运L3**：剩余代码整理在 `yx_bt_mmn.c`，并使用注册机制关联 L2。
6.  **单元测试**：
    *   测试 UART 收发是否正常 (Loopback Test)。
    *   测试 握手/心跳 是否成功。
    *   测试 车控指令 是否能触发回调。
7.  **替换上线**：修改 `Makefile` 或工程配置，替换旧文件。

## 5. 预期收益

*   **开发效率**：新项目只需复制 L1/L2，重写 L3，开发周期从 3天 缩短至 0.5天。
*   **代码质量**：模块间通过标准 API 交互，极大降低因全局变量滥用导致的 Bug。
*   **可测试性**：L2 协议层可以在 PC 上模拟运行测试，无需依赖硬件环境。
