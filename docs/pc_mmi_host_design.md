# PC MMI Host 上位机设计方案

## 1. 概述

### 1.1 目标

开发一个 Windows 上位机工具，通过串口与 BE-U1000 MCU 通信，支持 MMI 核间通信协议，提供原生 Windows 桌面 GUI 界面进行协议交互。

### 1.2 技术选型

| 项目 | 选择 | 理由 |
|------|------|------|
| 语言 | C# (.NET 8) | Windows 桌面开发首选，编译后单文件 |
| UI 框架 | **WinForms** | 内置控件齐全，可视化设计器拖拽布局 |
| 串口 | `System.IO.Ports.SerialPort` | .NET 内置，无需第三方库 |
| IDE | Visual Studio 2022 Community | 免费，WinForms 设计器最成熟 |
| 发布 | 单文件部署 | `dotnet publish` → 一个 exe |

### 1.3 最终交付

```
dotnet publish -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true
# 输出: mmi_host.exe (~60MB，自包含运行时)
```

```
dotnet publish -c Release -r win-x64 -p:PublishSingleFile=true  (依赖运行时)
# 输出: mmi_host.exe (~500KB，需安装.NET 8桌面运行时)
```

---

## 2. 系统架构

```
┌──────────────────────────────────────────────┐
│         mmi_host.exe (WinForms 单窗口)        │
│                                               │
│  ┌──────────────────────────────────────────┐ │
│  │          MainForm                        │ │
│  │  ┌─────────────┬──────────────────────┐  │ │
│  │  │ 左侧面板     │   右侧日志区          │  │ │
│  │  │             │                      │  │ │
│  │  │ [串口设置]  │  RichTextBox(只读)    │  │ │
│  │  │ [协议切换]  │  ┌──────────────────┐ │  │ │
│  │  │ [命令按钮]  │  │ 实时收发日志      │ │  │ │
│  │  │ [自定义发送]│  └──────────────────┘ │  │ │
│  │  │             │                      │  │ │
│  │  └─────────────┴──────────────────────┘  │ │
│  └──────────────────────────────────────────┘ │
│                                               │
│  SerialPort (DataReceived 事件)               │
│       │                                       │
│       ├── 帧同步 → 协议解析 → UI 更新          │
│       └── 主线程 Invoke 安全更新控件            │
└───────────────────────────────────────────────┘
         │ RS232/UART 串口
 ┌───────┴───────┐
 │ MCU (BE-U1000) │
 └───────────────┘
```

---

## 3. 项目结构

```
pc_host/
├── mmi_host.csproj          # 项目文件
├── Program.cs                # 入口
├── MainForm.cs               # 主窗口 (WinForms Designer)
├── MainForm.Designer.cs      # 设计器生成代码
├── MainForm.resx             # 资源
├── Protocol/                 # 协议层
│   ├── IProtocol.cs           # 协议接口
│   ├── MmiProtocol.cs         # MMI协议实现
│   ├── RawProtocol.cs         # 裸hex协议
│   └── ProtocolManager.cs     # 协议管理器
├── Serial/                   # 串口层
│   └── SerialManager.cs       # 串口封装 + 帧同步
├── Log/                      # 日志层
│   └── LogManager.cs          # 环形缓冲 + 统计
└── Model/                    # 数据模型
    ├── SerialCfg.cs            # 串口配置
    ├── CommandInfo.cs          # 命令定义
    └── LogEntry.cs             # 日志条目
```

---

## 4. 模块设计

### 4.1 协议接口 `IProtocol.cs`

```csharp
public interface IProtocol
{
    string Name { get; }

    // 帧编解码
    byte[] Build(ushort cmd, byte[] data);      // 数据 -> 完整帧
    (ushort cmd, byte[] data, bool ok) Parse(byte[] frame); // 帧 -> 解析结果

    // 帧同步参数
    byte[] SyncBytes { get; }   // 帧头 如 [0x55, 0xEA]
    int SyncLen { get; }

    // UI 用
    string CommandName(ushort cmd);
    List<CommandInfo> CommandList { get; }
}

public class CommandInfo
{
    public ushort Cmd { get; set; }
    public string Name { get; set; }
    public string Group { get; set; }
    public string Direction { get; set; }  // "UP" / "DN"
    public bool HasData { get; set; }
}
```

### 4.2 串口管理 `SerialManager.cs`

```csharp
public class SerialManager
{
    private SerialPort _port;

    // 事件: 收到完整帧时触发
    public event Action<byte[]> OnFrameReceived;

    // 配置
    public string PortName { get; set; }
    public int BaudRate { get; set; } = 115200;
    public int DataBits { get; set; } = 8;
    public StopBits StopBits { get; set; } = StopBits.One;
    public Parity Parity { get; set; } = Parity.None;

    public bool IsOpen => _port?.IsOpen ?? false;
    public string[] ListPorts() => SerialPort.GetPortNames();

    public void Open();
    public void Close();
    public void Write(byte[] data);
}
```

**帧同步**（`SerialManager` 内部，`DataReceived` 事件处理）：

```
环形接收缓冲区 (4096字节)
       │
       ▼
状态机:
  IDLE   ──匹配帧头[0]──> SYNC1
  SYNC1  ──匹配帧头[1]──> 读取帧头[3]=len_low, [4]=len_high
                          -> datalen = [3] + ([4] << 8)   // 假定BigEndian
                          -> 累积 >= 9 + datalen -> 提取完整帧
                          -> 触发 OnFrameReceived 事件
  ...    ──超时/不匹配──> IDLE (丢弃)
```

### 4.3 协议管理器 `ProtocolManager.cs`

```csharp
public class ProtocolManager
{
    private List<IProtocol> _protocols = new();
    private IProtocol _active;

    public IProtocol Active { get; }
    public IReadOnlyList<IProtocol> List { get; }

    public void Register(IProtocol proto);
    public void Switch(string name);        // 切换活跃协议
    public byte[] BuildFrame(ushort cmd, byte[] data);  // 用当前协议构建帧
    public (ushort cmd, byte[] data, bool ok) ParseFrame(byte[] frame);
}
```

### 4.4 日志管理 `LogManager.cs`

```csharp
public enum LogLevel { Info, RawTX, RawRX, Error, Warning, System }

public class LogEntry
{
    public DateTime Time;
    public LogLevel Level;
    public string Direction;  // "TX" / "RX" / ""
    public string RawHex;
    public string Decoded;
}

public class LogManager
{
    private CircularBuffer<LogEntry> _buffer = new(10000);  // 最多10000条

    public void Add(LogEntry entry);
    public IEnumerable<LogEntry> GetAll();
    public void Clear();

    // 事件: 新日志通知 UI
    public event Action<LogEntry> OnNewEntry;

    // 统计
    public int FrameTxCount;
    public int FrameRxCount;
    public int ErrorCount;
}
```

### 4.5 主窗口 `MainForm.cs`

**布局**（TableLayoutPanel 栅格）：

```
          col0(380px)              col1(fill)
┌──────────────────────────────┬─────────────────────┐
│  row0  [ToolStrip: 清空 暂停  保存]                 │
├──────────────────────────────┼─────────────────────┤
│  row1                        │  row1               │
│  ┌─串口设置──────────────┐   │  RichTextBox        │
│  │ 端口: [ComboBox]       │   │  (只读, 深色背景)    │
│  │ 波特: [ComboBox]       │   │                     │
│  │ 数据位/停止位/校验     │   │ 实时收发日志         │
│  │ [打开]  ● 已连接       │   │ 带颜色标记          │
│  └────────────────────────┘   │                     │
│                                │                     │
│  ┌─协议────────────────────┐   │                     │
│  │ ○ MMI   ○ Raw           │   │                     │
│  └──────────────────────────┘   │                     │
│                                │                     │
│  ┌─命令 (TabControl)─────────┐ │                     │
│  │ [通用] [CAN] [传感器] ... │ │                     │
│  │ ┌────────────────────────┐ │ │                     │
│  │ │ FlowLayoutPanel        │ │ │                     │
│  │ │ [上电指示] [心跳]      │ │ │                     │
│  │ │ [版本查询] [复位通知]  │ │ │                     │
│  │ │ ...                    │ │ │                     │
│  │ └────────────────────────┘ │ │                     │
│  └────────────────────────────┘ │                     │
│                                │                     │
│  ┌─自定义──────────────────┐   │                     │
│  │ 命令: [TextBox]          │   │                     │
│  │ 数据: [TextBox](hex)     │   │                     │
│  │ [发送] [发送并等ACK]     │   │                     │
│  └──────────────────────────┘   │                     │
└──────────────────────────────┴─────────────────────┘
│  row2  [StatusStrip: 端口状态 | 帧数统计 | 时间]     │
└──────────────────────────────────────────────────────┘
```

---

## 5. 数据流

### 5.1 发送

```
用户点击按钮 → 按钮Click事件
       │
       ▼ 取出 Tag 中的 CommandInfo
  ProtocolManager.BuildFrame(cmd, data)
       │
       ▼
  SerialManager.Write(frame)
       │
       ├── LogManager.Add(RawTX, hex)
       └── Invoke → RichTextBox 追加 TX 行
```

### 5.2 接收

```
SerialPort.DataReceived 事件 (后台线程)
       │
       ▼
  帧同步状态机 → 完整帧
       │
       ├── LogManager.Add(RawRX, hex)
       ├── ProtocolManager.ParseFrame(frame)
       │       ├── 成功: LogManager.Add(Info, 解码文本)
       │       └── 失败: LogManager.Add(Error, "CRC ERROR")
       │
       ▼  Invoke (回到UI线程)
  RichTextBox 追加 RX 行 + 统计更新
```

---

## 6. WinForms 控件清单

| 控件 | 用途 |
|------|------|
| `ComboBox` | 串口端口选择、波特率选择 |
| `Button` | 打开/关闭串口、命令发送按钮 |
| `RadioButton` | 协议切换 (MMI / Raw) |
| `TabControl` | 命令分类标签页 (通用/CAN/传感器...) |
| `FlowLayoutPanel` | 命令按钮自动排列 |
| `RichTextBox` | 日志显示 (只读，带颜色标记) |
| `ToolStrip` | 顶部工具栏 (清空/暂停/保存) |
| `StatusStrip` | 底部状态栏 (连接状态/帧数) |
| `TableLayoutPanel` | 整体布局 (左侧面板/右侧日志) |
| `SplitContainer` | 可拖动分栏 |
| `TextBox` | 自定义命令输入、hex 数据输入 |
| `Timer` | 定时刷新串口列表 |

---

## 7. UI 配色

深色主题（WinForms 默认是浅色，需代码设置控件颜色）：

| 元素 | 颜色 |
|------|------|
| 窗体背景 | `#1E1E2E` |
| 面板背景 | `#282840` |
| RichTextBox 背景 | `#121220` |
| RichTextBox TX 行 | `#00D2FF` (青) |
| RichTextBox RX 行 | `#00FF88` (绿) |
| RichTextBox 错误行 | `#FF4757` (红) |
| RichTextBox 系统行 | `#808080` (灰) |
| UP 按钮 | FlatStyle, BackColor `#5B5BFF` |
| DN 按钮 | FlatStyle, BackColor `#2ED573` |
| 前景文字 | `#E0E0E0` |

---

## 8. 关键实现细节

### 8.1 RichTextBox 彩色日志

```csharp
private void AppendLog(LogEntry entry)
{
    rtbLog.SelectionStart = rtbLog.TextLength;
    rtbLog.SelectionColor = GetColor(entry.Level);
    rtbLog.AppendText(FormatLogLine(entry));
    rtbLog.ScrollToCaret();
}
```

### 8.2 帧同步缓冲区

```csharp
private byte[] _rxBuffer = new byte[4096];
private int _rxCount = 0;

private void OnDataReceived(object sender, SerialDataReceivedEventArgs e)
{
    int n = _port.BytesToRead;
    int bytesRead = _port.Read(_rxBuffer, _rxCount, n);
    _rxCount += bytesRead;

    // 帧同步
    while (TryExtractFrame(_rxBuffer, ref _rxCount, out byte[] frame))
    {
        OnFrameReceived?.Invoke(frame);
    }

    // 缓冲区满或无效数据超限，清理
    if (_rxCount >= _rxBuffer.Length)
        _rxCount = 0;
}
```

### 8.3 命令按钮动态生成

```csharp
private void BuildCommandButtons()
{
    foreach (var group in _protocol.Active.CommandList.GroupBy(c => c.Group))
    {
        var tab = new TabPage(group.Key);
        var panel = new FlowLayoutPanel { Dock = DockStyle.Fill };
        foreach (var cmd in group)
        {
            var btn = new Button
            {
                Text = $"{cmd.Name}\n0x{cmd.Cmd:X4}",
                Tag = cmd,
                BackColor = cmd.Direction == "UP" ? Color.FromArgb(0x5B, 0x5B, 0xFF)
                                                  : Color.FromArgb(0x2E, 0xD5, 0x73),
                Size = new Size(100, 48),
            };
            btn.Click += OnCommandButtonClick;
            panel.Controls.Add(btn);
        }
        tabControlCommands.TabPages.Add(tab);
    }
}
```

### 8.4 串口枚举定时刷新

```csharp
_timer = new Timer { Interval = 1000 };
_timer.Tick += (s, e) =>
{
    var current = _activeProtocolMode == ... ? ... : ...;
    var ports = SerialPort.GetPortNames();
    if (!ports.SequenceEqual(current))
        UpdatePortList(ports);
};
_timer.Start();
```

---

## 9. 文件清单

| 文件 | 预估行数 | 说明 |
|------|----------|------|
| `Program.cs` | ~10 | `Application.Run(new MainForm())` |
| `MainForm.cs` | ~400 | UI 构建 + 事件处理 |
| `MainForm.Designer.cs` | ~200 | 设计器生成 |
| `Protocol/IProtocol.cs` | ~30 | 接口定义 |
| `Protocol/MmiProtocol.cs` | ~200 | MMI 协议编码解码 |
| `Protocol/RawProtocol.cs` | ~50 | 裸 hex 协议 |
| `Protocol/ProtocolManager.cs` | ~60 | 协议管理 |
| `Serial/SerialManager.cs` | ~200 | 串口封装 + 帧同步 |
| `Log/LogManager.cs` | ~100 | 环形缓冲日志 |
| `Model/*.cs` | ~80 | 数据模型 |
| 合计 | ~1330 | |

编译后：**~500KB**（框架依赖模式）或 **~60MB**（自包含模式，无需安装 .NET）。

---

## 10. 开发环境搭建

### 10.1 安装 .NET 8 SDK

```
下载: https://dotnet.microsoft.com/zh-cn/download/dotnet/8.0
选择: .NET 8.0 SDK (Windows x64)
安装: 一键安装，约 200MB
验证: dotnet --version  →  8.0.x
```

### 10.2 创建项目

```bash
mkdir pc_host && cd pc_host
dotnet new winforms -n mmi_host
dotnet add package System.IO.Ports    # 串口（如需要）
```

### 10.3 编译与发布

```bash
# 开发运行
dotnet run

# 发布 (依赖 .NET 8 Desktop Runtime 已安装)
dotnet publish -c Release -r win-x64 -p:PublishSingleFile=true

# 发布 (自包含，无需安装 .NET)
dotnet publish -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true
```

### 10.4 IDE

Visual Studio 2022 Community（免费），双击 `mmi_host.sln` 打开，WinForms 设计器可视化编辑界面。
