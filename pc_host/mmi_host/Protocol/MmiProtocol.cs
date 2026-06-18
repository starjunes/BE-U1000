using mmi_host.Model;

namespace mmi_host.Protocol;

/// <summary>
/// MMI 核间通信协议: 帧头 0x55 0xEA, XOR 校验, 支持透传
/// </summary>
public class MmiProtocol : IProtocol
{
    public string Name => "MMI";

    public byte[] SyncBytes => [0x55, 0xEA];
    public int SyncLen => 2;

    private const byte PE_TYPE = 0x0E;
    private const byte COM_VER = 0x03;
    private const ushort CMD_TRANSPARENT = 0xFFF0;

    // ── Transparent 命令范围 ──
    private static readonly HashSet<ushort> TransparentCmds = new()
    {
        0x0046, 0x0047, 0x0048, 0x0049,  // 参数读写
        0x0918, 0x0919,                    // DTC
        0x0050,                            // 实时状态
        0xFFF0,                            // 通讯透传
        0x0069, 0x006A,                    // 陀螺仪
        0x091A, 0x091B,                    // 车控透传
        0xFFF3,                            // 日志
        0x0F01,                            // 工装
        0x1001, 0x1002, 0x1003,           // 蓝牙透传
        0x0093, 0x0094, 0x0095, 0x0096,   // eCall
    };

    public List<CommandInfo> CommandList { get; } = BuildCommandList();

    public byte[] Build(ushort cmd, byte[] data)
    {
        bool isTransparent = TransparentCmds.Contains(cmd);
        int dataLen = data.Length;
        int totalLen, chkLen;

        if (isTransparent)
        {
            totalLen = 11 + dataLen;
            chkLen = dataLen + 6;
        }
        else
        {
            totalLen = 9 + dataLen;
            chkLen = dataLen + 4;
        }

        var frame = new byte[totalLen];
        frame[0] = 0x55;
        frame[1] = 0xEA;
        frame[3] = PE_TYPE;
        frame[4] = COM_VER;

        if (isTransparent)
        {
            // 外层命令 = 透传
            frame[5] = (byte)(CMD_TRANSPARENT >> 8);
            frame[6] = unchecked((byte)CMD_TRANSPARENT);
            // 长度 = data + 2 (子命令)
            ushort outerLen = (ushort)(dataLen + 2);
            frame[7] = (byte)(outerLen >> 8);
            frame[8] = (byte)outerLen;
            // 子命令
            frame[9] = (byte)(cmd >> 8);
            frame[10] = (byte)cmd;
            // 数据
            Array.Copy(data, 0, frame, 11, dataLen);
            // 校验: 从 [5] 开始, 覆盖 len+6
            frame[2] = XorChecksum(frame, 5, chkLen);
        }
        else
        {
            frame[5] = (byte)(cmd >> 8);
            frame[6] = (byte)cmd;
            frame[7] = (byte)(dataLen >> 8);
            frame[8] = (byte)dataLen;
            Array.Copy(data, 0, frame, 9, dataLen);
            frame[2] = XorChecksum(frame, 5, chkLen);
        }

        return frame;
    }

    public (ushort cmd, byte[] data, bool ok) Parse(byte[] frame)
    {
        if (frame.Length < 9) return (0, [], false);

        byte peType = frame[3];
        byte comVer = frame[4];
        ushort cmd = (ushort)((frame[5] << 8) | frame[6]);
        ushort dataLen = (ushort)((frame[7] << 8) | frame[8]);

        // 版本及类型校验
        if (peType != PE_TYPE || comVer != COM_VER)
            return (cmd, [], false);

        // 长度校验
        if (frame.Length != 9 + dataLen && frame.Length != 11 + dataLen)
            return (cmd, [], false);

        // XOR 校验: 普通帧 chkLen = datalen+4, 透传帧 chkLen = datalen+6
        int chkLen = (cmd == CMD_TRANSPARENT) ? dataLen + 4 : dataLen + 4;
        byte expectedCrc = XorChecksum(frame, 5, chkLen);
        if (frame[2] != expectedCrc)
            return (cmd, [], false);

        // 透传: 解析子命令
        int dataOffset;
        if (cmd == CMD_TRANSPARENT)
        {
            if (frame.Length < 11) return (cmd, [], false);
            cmd = (ushort)((frame[9] << 8) | frame[10]);
            dataOffset = 11;
            dataLen -= 2;  // 去掉子命令的2字节
        }
        else
        {
            dataOffset = 9;
        }

        var data = new byte[dataLen];
        Array.Copy(frame, dataOffset, data, 0, dataLen);
        return (cmd, data, true);
    }

    public string CommandName(ushort cmd)
    {
        return CommandDict.TryGetValue(cmd, out var info) ? info.Name : $"0x{cmd:X4}";
    }

    private static byte XorChecksum(byte[] buf, int offset, int len)
    {
        byte crc = 0;
        for (int i = offset; i < offset + len && i < buf.Length; i++)
            crc ^= buf[i];
        return crc;
    }

    // ── 命令字典 ──
    private static readonly Dictionary<ushort, (string Name, string Group, string Dir)> CommandDict = new()
    {
        // 通用管理
        { 0x0001, ("上电指示", "通用管理", "UP") },
        { 0x0002, ("心跳/链路维护", "通用管理", "UP") },
        { 0x0004, ("版本查询", "通用管理", "DN") },
        { 0x0005, ("主机复位通知", "通用管理", "DN") },
        { 0x0006, ("外设复位通知", "通用管理", "UP") },
        { 0x0007, ("复位重启", "通用管理", "DN") },
        { 0x0008, ("关闭/重启主机通知", "通用管理", "UP") },
        { 0x0009, ("复位记录查询", "通用管理", "DN") },
        { 0x000A, ("主机状态上报(新)", "通用管理", "UP") },

        // 基础业务
        { 0x0041, ("控制GPIO", "基础业务", "DN") },
        { 0x0042, ("看门狗喂狗", "基础业务", "DN") },
        { 0x0043, ("设置RTC", "基础业务", "DN") },
        { 0x0044, ("上报RTC", "基础业务", "DN") },
        { 0x0045, ("读取RTC", "基础业务", "DN") },
        { 0x0046, ("设置通用参数", "基础业务", "DN") },
        { 0x0047, ("查询通用参数(UP)", "基础业务", "UP") },
        { 0x0048, ("功能控制", "基础业务", "DN") },
        { 0x0049, ("主机查询参数", "基础业务", "DN") },
        { 0x004B, ("开启/关闭日志", "基础业务", "DN") },
        { 0x0050, ("实时状态下发/上报", "基础业务", "DN") },

        // 传感器
        { 0x0069, ("陀螺仪开关", "传感器", "DN") },
        { 0x006A, ("陀螺仪上报", "传感器", "UP") },
        { 0x0071, ("GPIO传感器状态上报", "传感器", "UP") },
        { 0x0072, ("GPIO滤波参数设置", "传感器", "DN") },
        { 0x0073, ("GPIO传感器参数设置", "传感器", "DN") },
        { 0x0074, ("里程脉冲上报", "传感器", "UP") },
        { 0x0075, ("里程脉冲参数设置", "传感器", "DN") },
        { 0x0078, ("AD采集参数设置", "传感器", "DN") },
        { 0x0079, ("获取AD值", "传感器", "DN") },
        { 0x007A, ("AD值上报", "传感器", "UP") },
        { 0x007B, ("按键值上报", "传感器", "UP") },

        // 扩展串口
        { 0x0081, ("设置扩展串口参数", "扩展串口", "DN") },
        { 0x0082, ("获取扩展串口参数", "扩展串口", "DN") },
        { 0x0083, ("控制扩展串口电源", "扩展串口", "DN") },
        { 0x0084, ("UART数据上行透传", "扩展串口", "UP") },
        { 0x0085, ("UART数据下行透传", "扩展串口", "DN") },

        // CAN
        { 0x0901, ("CAN参数设置", "CAN", "DN") },
        { 0x0902, ("CAN关闭", "CAN", "DN") },
        { 0x0903, ("CAN总线复位", "CAN", "DN") },
        { 0x0904, ("CAN滤波ID(列表)", "CAN", "DN") },
        { 0x0905, ("CAN滤波ID(掩码)", "CAN", "DN") },
        { 0x0906, ("CAN软件滤波方式", "CAN", "DN") },
        { 0x0908, ("CAN数据上报", "CAN", "UP") },
        { 0x0909, ("CAN数据发送", "CAN", "DN") },
        { 0x090A, ("CAN总线状态上报", "CAN", "UP") },
        { 0x090B, ("CAN周期发送", "CAN", "DN") },
        { 0x090D, ("CAN软件滤波ID参数", "CAN", "DN") },
        { 0x0910, ("UDS规则配置", "CAN", "DN") },
        { 0x0912, ("UDS数据查询(MPU)", "CAN", "DN") },
        { 0x0913, ("UDS数据查询(MCU)", "CAN", "UP") },
        { 0x0914, ("UDS数据同步(MPU)", "CAN", "DN") },
        { 0x0915, ("UDS数据同步(MCU)", "CAN", "UP") },
        { 0x0918, ("DTC故障码注册", "CAN", "DN") },
        { 0x0919, ("DTC故障码状态", "CAN", "DN") },
        { 0x091A, ("车控请求(透传)", "CAN", "DN") },
        { 0x091B, ("车控结果上报(透传)", "CAN", "UP") },

        // 蓝牙
        { 0x1001, ("蓝牙操作请求", "蓝牙", "DN") },
        { 0x1002, ("蓝牙数据下行", "蓝牙", "DN") },
        { 0x1003, ("蓝牙数据上行", "蓝牙", "UP") },

        // eCall
        { 0x0093, ("安全气囊状态上报", "eCall", "UP") },
        { 0x0094, ("eCall按键上报", "eCall", "UP") },
        { 0x0095, ("DVP数据上报", "eCall", "UP") },
        { 0x0096, ("蜂鸣器", "eCall", "UP") },

        // 升级
        { 0x00E1, ("从机请求固件升级", "固件升级", "UP") },
        { 0x00E2, ("主机下发固件升级", "固件升级", "DN") },
        { 0x00E3, ("从机请求固件数据", "固件升级", "UP") },
        { 0x00E4, ("固件更新结果通知", "固件升级", "UP") },

        // 碰撞
        { 0x00A1, ("启动碰撞标定", "碰撞检测", "DN") },
        { 0x00A2, ("停止碰撞标定", "碰撞检测", "DN") },
        { 0x00A3, ("碰撞参数设置", "碰撞检测", "DN") },
        { 0x00A4, ("碰撞信号上报", "碰撞检测", "UP") },

        // 工装/扩展
        { 0x0F01, ("工装检测", "工装", "DN") },
        { 0xFFF0, ("通讯业务透传", "透传", "DN") },
        { 0xFFF1, ("客户扩展上行", "扩展", "UP") },
        { 0xFFF2, ("客户扩展下行", "扩展", "DN") },
        { 0xFFF3, ("日志上行", "扩展", "UP") },
    };

    private static List<CommandInfo> BuildCommandList()
    {
        return CommandDict.Select(kv => new CommandInfo
        {
            Cmd = kv.Key,
            Name = kv.Value.Name,
            Group = kv.Value.Group,
            Direction = kv.Value.Dir,
            HasData = false
        }).ToList();
    }
}
