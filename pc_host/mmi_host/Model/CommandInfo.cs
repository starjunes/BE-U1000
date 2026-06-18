namespace mmi_host.Model;

public class CommandInfo
{
    public ushort Cmd { get; set; }
    public string Name { get; set; } = "";
    public string Group { get; set; } = "";
    public string Direction { get; set; } = "UP";  // "UP"(MCU→主机) / "DN"(主机→MCU)
    public bool HasData { get; set; }
    public byte[]? DefaultData { get; set; }
}
