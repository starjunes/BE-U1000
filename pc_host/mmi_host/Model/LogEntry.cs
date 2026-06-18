namespace mmi_host.Model;

public enum LogLevel
{
    Info,       // 解析后的帧信息
    RawTX,      // 原始发送 hex
    RawRX,      // 原始接收 hex
    Error,      // 错误 (校验失败/帧丢失)
    Warning,    // 警告
    System      // 系统消息 (协议切换/串口状态等)
}

public class LogEntry
{
    public DateTime Time { get; set; }
    public LogLevel Level { get; set; }
    public string Direction { get; set; } = "";  // "TX" / "RX" / ""
    public string RawHex { get; set; } = "";      // 原始 hex 字符串
    public string Decoded { get; set; } = "";     // 解码后的文本描述

    public override string ToString()
    {
        var prefix = Level switch
        {
            LogLevel.RawTX or LogLevel.RawRX => $"[{Direction}]",
            LogLevel.Error => "[ERR]",
            LogLevel.Warning => "[WARN]",
            LogLevel.System => "[SYS]",
            _ => "     "
        };
        var body = Level is LogLevel.RawTX or LogLevel.RawRX ? RawHex : Decoded;
        return $"{Time:HH:mm:ss.fff} {prefix} {body}";
    }
}
