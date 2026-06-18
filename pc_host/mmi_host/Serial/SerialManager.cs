using mmi_host.Log;
using mmi_host.Model;
using mmi_host.Protocol;
using System.IO.Ports;

namespace mmi_host.Serial;

/// <summary>
/// 串口管理 + 帧同步: 从字节流中提取完整帧
/// </summary>
public class SerialManager
{
    private SerialPort? _port;
    private SerialCfg _cfg = new();
    private byte[] _rxRing = new byte[8192];
    private int _rxCount;

    private readonly ProtocolManager _protoMgr;
    private readonly LogManager _logMgr;

    public bool IsOpen => _port?.IsOpen ?? false;
    public SerialCfg Cfg => _cfg;

    public SerialManager(ProtocolManager protoMgr, LogManager logMgr)
    {
        _protoMgr = protoMgr;
        _logMgr = logMgr;
    }

    public string[] ListPorts()
    {
        try { return SerialPort.GetPortNames(); }
        catch { return []; }
    }

    public void Open(SerialCfg cfg)
    {
        if (IsOpen) Close();

        _cfg = cfg;

        _port = new SerialPort(cfg.Port, cfg.BaudRate, cfg.Parity, cfg.DataBits, cfg.StopBits)
        {
            ReadTimeout = 50,
            WriteTimeout = 100,
            ReadBufferSize = 4096,
            WriteBufferSize = 4096
        };

        _port.DataReceived += OnDataReceived;
        _port.Open();
        _port.DiscardInBuffer();
        _rxCount = 0;

        _logMgr.Add(new LogEntry
        {
            Time = DateTime.Now,
            Level = LogLevel.System,
            Decoded = $"串口已打开: {cfg}"
        });
    }

    public void Close()
    {
        if (_port == null) return;

        try
        {
            if (_port.IsOpen)
            {
                _port.DataReceived -= OnDataReceived;
                _port.Close();
            }
            _port.Dispose();
        }
        catch { }

        _port = null;
        _rxCount = 0;

        _logMgr.Add(new LogEntry
        {
            Time = DateTime.Now,
            Level = LogLevel.System,
            Decoded = "串口已关闭"
        });
    }

    public void Write(byte[] data)
    {
        if (_port == null || !_port.IsOpen) return;

        try
        {
            _port.Write(data, 0, data.Length);

            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.RawTX,
                Direction = "TX",
                RawHex = BitConverter.ToString(data).Replace("-", " ")
            });

            // 尝试解析发送帧
            var (cmd, _, ok) = _protoMgr.Active.Parse(data);
            if (ok)
            {
                _logMgr.Add(new LogEntry
                {
                    Time = DateTime.Now,
                    Level = LogLevel.Info,
                    Decoded = $"→ {_protoMgr.Active.CommandName(cmd)} (0x{cmd:X4})"
                });
                _logMgr.IncrementTx();
            }
        }
        catch (Exception ex)
        {
            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.Error,
                Decoded = $"发送失败: {ex.Message}"
            });
        }
    }

    // ═══════════════════════════════════════════
    //  帧同步状态机
    // ═══════════════════════════════════════════

    private void OnDataReceived(object sender, SerialDataReceivedEventArgs e)
    {
        if (_port == null) return;

        try
        {
            int available = _port.BytesToRead;
            if (available <= 0) return;

            // 确保环形缓冲区够用
            int free = _rxRing.Length - _rxCount;
            if (available > free)
            {
                // 缓冲区满, 丢弃旧数据
                _rxCount = 0;
            }

            int n = _port.Read(_rxRing, _rxCount, available);
            _rxCount += n;

            // 尝试提取完整帧
            var proto = _protoMgr.Active;
            var sync = proto.SyncBytes;
            bool hasSync = sync.Length >= 2;

            while (_rxCount > 0)
            {
                if (hasSync)
                {
                    // 搜索帧头
                    int headPos = FindSync(_rxRing, _rxCount, sync);
                    if (headPos < 0) break;  // 没找到帧头, 等待更多数据

                    // 丢弃帧头之前的无效字节
                    if (headPos > 0)
                    {
                        _logMgr.Add(new LogEntry
                        {
                            Time = DateTime.Now,
                            Level = LogLevel.Warning,
                            Decoded = $"丢弃 {headPos} 字节 (同步丢失)"
                        });
                        _rxCount -= headPos;
                        Array.Copy(_rxRing, headPos, _rxRing, 0, _rxCount);
                    }

                    // 至少需要 headLen + 7 bytes (外设类型+版本+命令+长度) 才能解析长度
                    int headLen = sync.Length;
                    if (_rxCount < headLen + 7) break;

                    // 解析数据长度 (大端, 位置在 head+5, head+6)
                    int lenPos = headLen + 5;
                    int dataLen = (_rxRing[lenPos] << 8) | _rxRing[lenPos + 1];
                    int totalFrameLen = headLen + 7 + dataLen;  // head(2) + xorsum(1) + pe(1) + ver(1) + cmd(2) + len(2) + data

                    // 透传帧多2字节子命令
                    int rawCmd = (_rxRing[headLen + 3] << 8) | _rxRing[headLen + 4];
                    if (rawCmd == 0xFFF0)
                        totalFrameLen += 2;

                    if (_rxCount < totalFrameLen) break;  // 帧不完整, 等待更多数据

                    // 提取完整帧
                    var frame = new byte[totalFrameLen];
                    Array.Copy(_rxRing, 0, frame, 0, totalFrameLen);

                    // 处理接收日志
                    ProcessRxFrame(frame);

                    // 移除已处理的数据
                    _rxCount -= totalFrameLen;
                    if (_rxCount > 0)
                        Array.Copy(_rxRing, totalFrameLen, _rxRing, 0, _rxCount);
                }
                else
                {
                    // Raw 模式: 全部视为接收数据
                    var frame = new byte[_rxCount];
                    Array.Copy(_rxRing, 0, frame, 0, _rxCount);
                    ProcessRxFrame(frame);
                    _rxCount = 0;
                }
            }
        }
        catch (Exception ex)
        {
            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.Error,
                Decoded = $"接收异常: {ex.Message}"
            });
        }
    }

    private void ProcessRxFrame(byte[] frame)
    {
        _logMgr.Add(new LogEntry
        {
            Time = DateTime.Now,
            Level = LogLevel.RawRX,
            Direction = "RX",
            RawHex = BitConverter.ToString(frame).Replace("-", " ")
        });

        var (cmd, data, ok) = _protoMgr.Active.Parse(frame);
        if (ok)
        {
            string decoded = cmd != 0
                ? $"← {_protoMgr.Active.CommandName(cmd)} (0x{cmd:X4})"
                : $"← RAW {frame.Length}B";
            if (data.Length > 0)
                decoded += $" data[{data.Length}]={BitConverter.ToString(data).Replace("-", " ")}";

            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.Info,
                Decoded = decoded
            });
            _logMgr.IncrementRx();
        }
        else
        {
            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.Error,
                Decoded = $"CRC/格式校验失败 ({frame.Length}B)"
            });
            _logMgr.IncrementError();
        }
    }

    private static int FindSync(byte[] buf, int count, byte[] sync)
    {
        for (int i = 0; i <= count - sync.Length; i++)
        {
            bool match = true;
            for (int j = 0; j < sync.Length; j++)
            {
                if (buf[i + j] != sync[j])
                { match = false; break; }
            }
            if (match) return i;
        }
        return -1;
    }
}
