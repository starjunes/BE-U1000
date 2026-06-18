using mmi_host.Model;

namespace mmi_host.Protocol;

/// <summary>
/// 裸Hex协议: 无帧头/校验, 直接收发原始字节
/// </summary>
public class RawProtocol : IProtocol
{
    public string Name => "Raw";
    public byte[] SyncBytes => [];
    public int SyncLen => 0;
    public List<CommandInfo> CommandList => [];

    public byte[] Build(ushort cmd, byte[] data) => data;

    public (ushort cmd, byte[] data, bool ok) Parse(byte[] frame)
    {
        return (0, frame, true);
    }

    public string CommandName(ushort cmd) => $"0x{cmd:X4}";
}
