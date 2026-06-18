using mmi_host.Model;

namespace mmi_host.Protocol;

public interface IProtocol
{
    string Name { get; }
    byte[] SyncBytes { get; }   // 帧头字节
    int SyncLen { get; }

    byte[] Build(ushort cmd, byte[] data);
    (ushort cmd, byte[] data, bool ok) Parse(byte[] frame);
    string CommandName(ushort cmd);
    List<CommandInfo> CommandList { get; }
}
