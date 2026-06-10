# 微控制器 BE-U1000 调试板 EVU-BA-2.5 技术说明

**文档编号**: BE-U-TD-RU#1734
**版本**: 2.5.3 | **日期**: 2026.05.26

© 2025 股份公司「BAIKAL ELECTRONICS」

---

## 目录

1. [引言](#1-引言)
2. [术语与缩略语](#2-术语与缩略语)
3. [功能描述](#3-功能描述)
4. [使用准备](#4-使用准备)
5. [技术支持](#5-技术支持)
6. [附录](#6-附录)

---

## 1 引言

EVU-BA-2.5 是一款调试板（开发板），用于快速上手 **BE-U1000 微控制器**，可独立使用或配合扩展板用于：

- 评估 BE-U1000 的主要功能特性和性能
- BE-U1000 编程与程序调试
- 构建电子设备原型

本文档包含 EVU-BA-2.5 的主要功能和技术特性，以及开发电子设备项目时的使用说明。

---

## 2 术语与缩略语

### 2.1 符号说明

| 符号 | 说明 |
|------|------|
| 文本 | 标准或文档名称 |
| *文本* | 内部/外部超链接 |
| `文本` | 程序代码 / 信号名称 |

### 2.2 缩略语与定义

| 缩略语 | 全称/定义 |
|--------|-----------|
| **АЦП (ADC)** | 模数转换器 — BE-U1000 内置模拟信号转数字代码转换器 |
| **ОС (OS)** | 操作系统 — 管理硬件资源和已安装第三方程序的软件组件集合 |
| **ПК (PC)** | 个人计算机 |
| **BootROM CLI** | BE-U1000 初始引导加载器命令行接口 |
| **CAN FD** | Controller Area Network Flexible Data-Rate — 高可靠性串行工业网络接口 |
| **CDC** | Communication Device Class — 通过 USB 模拟 COM 端口连接 BE-U1000 到 PC 的协议 |
| **DFU** | Device Firmware Update — 通过 USB 接口更新 BE-U1000 软件的协议 |
| **EEPROM** | 电可擦可编程只读存储器 — 板上调试器的配置数据非易失存储器 |
| **eFlash** | Embedded Flash Memory — BE-U1000 内置非易失闪存，用于存储数据和软件 |
| **GPIO** | General Purpose Input-Output — 软件可控的通用输入/输出引脚 |
| **I²C** | Inter-Integrated Circuit — 两线串行同步双向数据交换接口 |
| **I²S** | Inter-IC Sound — 数字音频设备标准接口 |
| **JTAG** | Join Test Action Group — 标准编程和程序调试接口 |
| **OTG** | On-The-Go — USB 标准扩展，支持设备在 Host 和 Device 模式工作 |
| **PIB** | Pin Interface Block — 传输 BE-U1000 硬件和软件状态信息的引脚 |
| **PIO** | Programmable Input/Output — 逻辑可编程模块输出引脚 |
| **PWM** | Pulse Width Modulation — 脉宽调制，通过改变占空比控制信号功率 |
| **PWMA** | Advanced Control PWM — 独立高级定时器，用于生成单次信号和 PWM 脉冲 |
| **PWMG** | General-purpose PWM — 通用定时器，用于生成和测量数字间隔 PWM 脉冲 |
| **QSPI** | Quad Serial Peripheral Interface — SPI 高速版本，使用 4 条并行数据线 |
| **QSPI flash** | 板上通过 QSPI 接口连接到 BE-U1000 的存储器芯片 |
| **SPI** | Serial Peripheral Interface — 同步串行高速双向数据交换接口 |
| **TCM** | Tightly Coupled Memory — BE-U1000 内部高速静态内存 |
| **TIM** | Timer — 可编程时钟脉冲计数器，用于计时、信号生成和事件处理 |
| **UART** | Universal Asynchronous Receiver-Transmitter — 异步串行双向数据交换接口 |
| **USB** | Universal Serial Bus — 通用串行接口，用于双向数据交换和为外设供电 |

---

## 3 功能描述

### 3.1 功能特性

EVU-BA-2.5 提供以下功能：

- **32 位三核 RISC-V 架构微控制器 BE-U1000**
- **硬件可选电源**：
  - 外部 5V 和 10~48V 电源接口
  - USB 5V 供电接口
- **外设接口**：UART、JTAG、USB OTG
- **Arduino UNO 扩展板支持**
- **硬件可选引导参数**
- **三种编程、调试和代码执行方式**：
  - 板上 JTAG/UART 调试器
  - BE-U1000 内置调试器
  - 外部 JTAG 调试器
- **支持通过 JTAG 调试外部芯片**
- **三个代码存储与执行区域**：
  - TCM RAM（160KB）
  - eFlash 非易失存储器（256KB）
  - QSPI flash 非易失存储器（16MB）
- **LED 指示灯**：电源指示灯、可编程指示灯
- **按键**：复位按键、可编程按键

> 完整电气原理图见附录。

### 3.2 结构参数

PCB 尺寸：**82.50 × 80.00 × 1.54 mm**

> 外形尺寸含已安装的排针跳线帽。

### 3.3 外观

（见图 3-1：EVU-BA-2.5 外观图）

### 3.4 结构框图

（见图 3-2：EVU-BA-2.5 结构框图）

### 3.5 用户接口

#### 按键

| 位号 | 功能 |
|------|------|
| **SB1** | 可编程按键，连接到 BE-U1000 的 PC13 端口 |
| **SB2** | BE-U1000 和 QSPI flash 存储芯片的复位按键 |

#### LED 指示灯

| 位号 | 功能 |
|------|------|
| **LD1** | 可编程指示灯，通过 BE-U1000 PC0 端口控制（绿色） |
| **LD2** | 3.3V 电源指示灯（白色） |

#### 排针

| 位号 | 功能 |
|------|------|
| **XP1** | BE-U1000 初始引导模式选择 |
| **XP11** | 板级电源选择 |

#### 接口连接器

| 位号 | 功能 |
|------|------|
| **XP5** | 外部设备连接 BE-U1000 UART0 接口 |
| **XP6** | 外部 JTAG 调试器连接；外部设备连接板上调试器 JTAG |
| **XP7** | 公共地线输出 |
| **XP8** | 外部电源输入（5V、10~48V）；外部设备电源输出（3.3V）；BE-U1000 引脚输出（ADC VIN0~VIN7、GPIO PC0~PC15、NRESET） |
| **XP9** | BE-U1000 引脚输出（ADC VREF+、GPIO PA0~PA15） |
| **XP10** | 外部设备供电（3.3V）；BE-U1000 引脚输出（GPIO PB0~PB15） |
| **XS1** | 5V 供电 + USB 2.0 OTG 外设连接 |
| **XS2** | 5V 供电 + 板上调试器编程调试 |
| **XS3** | Arduino UNO 扩展板：3.3V、5V、10~48V 供电，RESET |
| **XS4** | Arduino UNO 扩展板：ADC A0~A5 |
| **XS5** | Arduino UNO 扩展板：GPIO 8~13、AREF |
| **XS6** | Arduino UNO 扩展板：GPIO 0~7 |

### 3.6 电源系统

EVU-BA-2.5 可通过以下方式供电：

- 外部电源 5V、10~48V（通过 XP8 连接器）
- PC USB 接口（通过 XS1「MCU USB」或 XS2「JTAG UART0」）

**电源选择**：通过 XP11（PWR SEL）跳线帽位置选择：

| 跳线位置 | 电压 | 电源来源 |
|----------|------|----------|
| **VIN** | 10~48V | XP8 连接器 |
| **EXT5V** | 5V | XP8 连接器 |
| **USB** | 5V | XS1、XS2 连接器 |

- 使用 10~48V 电源时，通过 DC/DC 转换器 DD12 降压至 5V
- 电路保护：1.5A 保险丝 FU1 提供过流保护
- USB 供电电路通过肖特基二极管 D6、D7 防止反向电流
- BE-U1000 核心电压 3.3V 由 LDO 转换器 DD12 从 5V 产生
- QSPI flash 存储器 3.3V 通过独立 LDO DD2 从 5V 产生
- BE-U1000 内部子系统还需：1.7V、1.2V（由 MCU 内部转换器产生）、1.0V（由外部 LDO DD6 从 3.3V 产生）
- 板上调试器 DD7 和 EEPROM DD8 的 3.3V 通过独立 LDO DD11 从 XS2 的 5V 产生

### 3.7 复位系统

复位信号均为 **低电平有效**。

BE-U1000 和 QSPI flash 的复位信号 `RST_MCU` 由四通道逻辑与门芯片 DD10 产生，以下任一信号触发：

| 信号 | 来源 |
|------|------|
| **RES_BUT** | 按下复位按键 SB2（RESET） |
| **nRST_U** | 外部设备通过 XP8 |
| **nRST_ALL** | 外部设备通过 XP8（经 DD9 监督器 200ms 延迟，同时复位 DD5、DD1 及板上调试器 DD7） |
| **nSRST** | 板上调试器 DD7 或外部调试器（通过 XP6） |
| **DTR_RESET** | 板上调试器 DD7 |

### 3.8 时钟系统

BE-U1000 时钟源由 XP1 上 **CLK** 引脚跳线帽位置决定：

| 跳线帽状态 | 时钟源 |
|-----------|--------|
| **已安装** | BE-U1000 内部 RC 振荡器（12~32MHz） |
| **已移除** | 外部晶振 G1（25MHz），连接到 CLKI 引脚 |

板上调试器时钟：12MHz 石英谐振器 Q1。

### 3.9 引脚与接口

#### 3.9.1 扩展连接器 XP8~XP10

可访问以下 BE-U1000 外设资源：

| 资源 | 数量 |
|------|------|
| GPIO | 最多 48 个 |
| PIO | 最多 16 个 |
| ADC 通道 | 最多 8 个 |
| Master SPI | 最多 2 个 |
| Master QSPI / Slave SPI | 最多 2 个 |
| UART | 最多 7 个（含 1 个带硬件流控 RTS/CTS） |
| I²C | 最多 4 个 |
| TIM 定时器（4 PWM 通道） | 最多 2 个 |
| PWMA 定时器 | 最多 3 个 |
| PWMG 定时器 | 最多 2 个 |
| CAN FD | 最多 2 个 |
| I²S | 最多 2 个 |
| JTAG | 1 个 |
| PIB | 1 个 |

详细引脚排列见：
- **图 3-6**：XP9 引脚图（PA 端口，含复用功能）
- **图 3-7**：XP10 引脚图（PB 端口，含复用功能）
- **图 3-8**：XP8 引脚图（PC 端口、ADC、电源引脚）

#### 3.9.2 Arduino UNO 接口

（见图 3-9：Arduino UNO 连接器 XS3~XS6 引脚图及对应的 BE-U1000 端口/功能）

#### 3.9.3 USB

外部设备通过 **XS1（MCU USB）** 连接到 BE-U1000 的 USB 2.0 OTG 接口。

OTG 控制器 DD3 可配置以下模式：

- **Host**（主机）
- **Device**（设备）
- **Dual role**（双角色，默认模式）

### 3.10 初始引导

引导参数通过 **XP1 排针上的跳线帽** 设置。

> 0 = 跳线帽未安装，1 = 跳线帽已安装

| 引导模式 | XP1 跳线 (DBG-M2-M1-M0) | 说明 |
|----------|------------------------|------|
| **EFLASH** | 0000 | 从 eFlash 执行已加载的程序 |
| **UART** | 0001 | 通过 UART0 进入 BootROM CLI |
| **QSPI** | 0010 | 从 QSPI1 接口连接的 QSPI flash 执行程序 |
| **USB** | 0011 | 通过 USB DFU 烧写程序镜像，或通过 USB CDC 进入 BootROM CLI |
| **JTAG EXT** | 0100 | 使用板上 JTAG 调试器或外部 JTAG 调试器 |
| **PYTH UART** | 0101 | 通过 UART0 使用内置 MicroPython 解释器 |
| **MULTI** | 0110 | 依次尝试：EFLASH → QSPI → USB CDC → UART |
| **FACT RST** | 0111 | 将 BE-U1000 存储器参数恢复至出厂设置 |
| **USB/UART** | 1001 | 依次尝试：USB → UART |
| **JTAG INT** | 1100 | 使用 BE-U1000 内置 JTAG 调试器 |
| **PYTH USB** | 1101 | 通过 USB CDC 使用内置 MicroPython 解释器 |

---

## 4 使用准备

EVU-BA-2.5 可通过以下接口进行调试和编程：

- **UART**（X-Modem 协议）
- **USB**（DFU 和 CDC 协议）
- **JTAG**

### 4.1 通过 UART 接口准备使用

> ⚠️ 开始前请断开板卡电源！

1. 将 XP11（PWR SEL）跳线设为 **"USB"** 位置（USB 供电）
2. 将 XP1 跳线设为 **UART 模式**：
   - M0 = 安装跳线
   - M1、M2、DBG、CLK = 不安装跳线
3. 用 USB Type-C 线连接 **XS2（JTAG UART0）**
4. USB 另一端连接 PC；上电后白色 LED LD2（PWR）点亮

### 4.2 通过 USB 接口准备使用

> ⚠️ 开始前请断开板卡电源！

1. 将 XP11（PWR SEL）跳线设为 **"USB"** 位置
2. 将 XP1 跳线设为 **USB 模式**：
   - M0、M1 = 安装跳线
   - M2、DBG、CLK = 不安装跳线
3. 用 USB Type-C 线连接 **XS1（MCU USB）**
4. USB 另一端连接 PC；上电后白色 LED LD2（PWR）点亮

### 4.3 通过 JTAG 接口准备使用

#### 4.3.1 使用板上 JTAG 调试器

> ⚠️ 开始前请断开板卡电源！

1. 将 XP11 跳线设为 **"USB"** 位置
2. 将 XP1 跳线设为 **JTAG EXT 模式**：
   - M2 = 安装跳线
   - M0、M1、DBG、CLK = 不安装跳线
3. 用 USB Type-C 线连接 **XS2（JTAG UART0）**
4. USB 另一端连接 PC；上电后白色 LED LD2（PWR）点亮

#### 4.3.2 使用外部 JTAG 调试器

> 本节以 Olimex ARM-USB-OCD-H 调试器 + Olimex ARM-JTAG-20-10 适配器为例。

> ⚠️ 开始前请断开板卡电源！

1. 将适配器连接到外部调试器
2. USB 线连接外部调试器到 PC
3. 在 XP11 设置跳线并连接电源（**除 XS2 外**的任何电源均可，图例中使用 XS1 MCU USB）
4. 将 XP1 跳线设为 **JTAG EXT 模式**（同 4.3.1 第 2 步）
5. 上电（白色 LED LD2 点亮）
6. 将适配器排线连接到 **XP6**

#### 4.3.3 使用 BE-U1000 内置 JTAG 调试器

> ⚠️ 开始前请断开板卡电源！

1. 将 XP11 跳线设为 **"USB"** 位置
2. 将 XP1 跳线设为 **JTAG INT 模式**：
   - M2、DBG = 安装跳线
   - M0、M1、CLK = 不安装跳线
3. 用 USB Type-C 线连接 **XS1（MCU USB）**
4. USB 另一端连接 PC；上电后白色 LED LD2（PWR）点亮

---

## 5 技术支持

更多文档和资料请访问：**mcu.baikalelectronics.ru**

## 6 附录

- 外形尺寸和安装尺寸图（1 页）
- 电气原理图（5 页）

---

## 修订历史

| 版本 | 日期 | 说明 |
|------|------|------|
| 2.3.1 | 2025.12.30 | 文档初版 |
| 2.5.1 | 2026.03.31 | 更新适配 2.5 版硬件 |
| 2.5.2 | 2026.05.21 | 修正 BE-U1000 ADC 信号方向（图 3-2）；优化文本措辞 |
| 2.5.3 | 2026.05.26 | 图 4-1 至 4-5 添加标注 |

---

## 联系方式

- **官网**: www.baikalelectronics.ru
- **总部**: www.baikalelectronics.ru/contacts
- **邮箱**: info@baikalelectronics.ru
- **电话**: +7 495 221-39-47

---

> ⚠️ 原理图（第 23-28 页）为电路图及 BOM 清单，未包含在本译文内。详细原理图请参阅原始 PDF 文档。
