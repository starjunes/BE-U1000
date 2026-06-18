using System.IO.Ports;

namespace mmi_host.Model;

public class SerialCfg
{
    public string Port { get; set; } = "COM3";
    public int BaudRate { get; set; } = 115200;
    public int DataBits { get; set; } = 8;
    public StopBits StopBits { get; set; } = StopBits.One;
    public Parity Parity { get; set; } = Parity.None;

    public override string ToString()
    {
        var parity = Parity switch
        {
            Parity.None => "N",
            Parity.Odd => "O",
            Parity.Even => "E",
            _ => "?"
        };
        return $"{Port} {BaudRate} {DataBits}{parity}{StopBits switch { StopBits.One => 1, StopBits.Two => 2, _ => 0 }}";
    }
}
