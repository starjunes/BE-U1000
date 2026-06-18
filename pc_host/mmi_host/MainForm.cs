using mmi_host.Log;
using mmi_host.Model;
using mmi_host.Protocol;
using mmi_host.Serial;
using System.IO.Ports;

namespace mmi_host;

public class MainForm : Form
{
    // ── Core ──
    private readonly ProtocolManager _protoMgr = new();
    private readonly LogManager _logMgr = new(5000);
    private readonly SerialManager _serial;

    // ── UI Controls ──
    private ComboBox _cmbPort = null!;
    private ComboBox _cmbBaud = null!;
    private ComboBox _cmbDataBits = null!;
    private ComboBox _cmbStopBits = null!;
    private ComboBox _cmbParity = null!;
    private Button _btnOpen = null!;
    private Label _lblStatus = null!;
    private Panel _pnlStatusLed = null!;

    private RadioButton _rbMmi = null!;
    private RadioButton _rbRaw = null!;

    private TabControl _tabCommands = null!;
    private SplitContainer _splitter = null!;
    private RichTextBox _rtbLog = null!;

    private TextBox _txtCustomCmd = null!;
    private TextBox _txtCustomData = null!;
    private Button _btnCustomSend = null!;
    private Button _btnCustomSendAck = null!;
    private Panel _pnlCommands = null!;

    private ToolStrip _toolStrip = null!;
    private ToolStripButton _btnClear = null!;
    private ToolStripButton _btnPause = null!;
    private ToolStripButton _btnSave = null!;
    private ToolStripStatusLabel _lblStatPort = null!;
    private ToolStripStatusLabel _lblStatFrames = null!;

    private readonly System.Windows.Forms.Timer _portScanTimer;
    private bool _paused;

    // ── Dark theme colors ──
    private static readonly Color C_BG = Color.FromArgb(0x1E, 0x1E, 0x2E);
    private static readonly Color C_PANEL = Color.FromArgb(0x28, 0x28, 0x40);
    private static readonly Color C_LOG_BG = Color.FromArgb(0x12, 0x12, 0x20);
    private static readonly Color C_FG = Color.FromArgb(0xE0, 0xE0, 0xE0);
    private static readonly Color C_UP = Color.FromArgb(0x5B, 0x5B, 0xFF);
    private static readonly Color C_DN = Color.FromArgb(0x2E, 0xD5, 0x73);

    public MainForm()
    {
        _serial = new SerialManager(_protoMgr, _logMgr);

        Text = "MMI Host v1.0";
        Size = new Size(1250, 780);
        MinimumSize = new Size(800, 500);
        BackColor = C_BG;
        ForeColor = C_FG;
        Font = new Font("Consolas", 9.75f);

        _portScanTimer = new System.Windows.Forms.Timer { Interval = 2000 };
        _portScanTimer.Tick += OnPortScanTick;

        BuildUI();
        BuildStatusBar();

        _logMgr.OnNewEntry += OnLogEntry;
        _portScanTimer.Start();
        BuildCommandButtons();
        UpdateSerialUI();

        FormClosing += (_, _) => { _serial.Close(); _portScanTimer.Stop(); };
    }

    // ═══════════════════════════════════════════════════
    //  UI Build
    // ═══════════════════════════════════════════════════

    private void BuildUI()
    {
        // ToolStrip (top)
        _btnClear = new ToolStripButton("清空") { BackColor = C_PANEL, ForeColor = C_FG };
        _btnClear.Click += (_, _) => _logMgr.Clear();
        _btnPause = new ToolStripButton("暂停") { BackColor = C_PANEL, ForeColor = C_FG };
        _btnPause.Click += (_, _) => { _paused = !_paused; _btnPause.Text = _paused ? "继续" : "暂停"; };
        _btnSave = new ToolStripButton("保存日志...") { BackColor = C_PANEL, ForeColor = C_FG };
        _btnSave.Click += OnSaveLog;

        _toolStrip = new ToolStrip
        {
            BackColor = C_PANEL,
            ForeColor = C_FG,
            Renderer = new DarkToolStripRenderer(),
            GripStyle = ToolStripGripStyle.Hidden
        };
        _toolStrip.Items.Add(_btnClear);
        _toolStrip.Items.Add(_btnPause);
        _toolStrip.Items.Add(_btnSave);

        // SplitContainer
        _splitter = new SplitContainer
        {
            Dock = DockStyle.Fill,
            SplitterDistance = 380,
            FixedPanel = FixedPanel.Panel1,
            BackColor = C_BG
        };

        // ── Left Panel ──
        var leftPanel = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            BackColor = C_BG,
            ColumnCount = 1,
            Padding = new Padding(4),
            RowCount = 5
        };
        leftPanel.RowStyles.Add(new RowStyle(SizeType.AutoSize));  // 串口
        leftPanel.RowStyles.Add(new RowStyle(SizeType.AutoSize));  // 协议
        leftPanel.RowStyles.Add(new RowStyle(SizeType.Absolute, 8)); // spacer
        leftPanel.RowStyles.Add(new RowStyle(SizeType.Percent, 100)); // 命令
        leftPanel.RowStyles.Add(new RowStyle(SizeType.AutoSize));  // 自定义

        leftPanel.Controls.Add(BuildSerialPanel(), 0, 0);
        leftPanel.Controls.Add(BuildProtocolPanel(), 0, 1);
        leftPanel.Controls.Add(BuildCommandPanel(), 0, 3);
        leftPanel.Controls.Add(BuildCustomPanel(), 0, 4);

        // ── Right Panel: RichTextBox Log ──
        _rtbLog = new RichTextBox
        {
            Dock = DockStyle.Fill,
            BackColor = C_LOG_BG,
            ForeColor = C_FG,
            ReadOnly = true,
            WordWrap = false,
            Font = new Font("Consolas", 9f)
        };

        _splitter.Panel1.Controls.Add(leftPanel);
        _splitter.Panel2.Controls.Add(_rtbLog);

        Controls.Add(_splitter);
        Controls.Add(_toolStrip);
    }

    // ── Serial Panel ──
    private GroupBox BuildSerialPanel()
    {
        var grp = new GroupBox { Text = "串口设置", ForeColor = C_FG, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink };
        var tbl = new TableLayoutPanel { ColumnCount = 2, AutoSize = true, Padding = new Padding(4), BackColor = C_BG };

        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));

        _cmbPort = AddRow(tbl, "端口:", new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, Width = 160 });
        _cmbBaud = AddRow(tbl, "波特率:", new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, Width = 160 });
        _cmbDataBits = AddRow(tbl, "数据位:", new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, Width = 160 });
        _cmbStopBits = AddRow(tbl, "停止位:", new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, Width = 160 });
        _cmbParity = AddRow(tbl, "校验位:", new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, FlatStyle = FlatStyle.Flat, Width = 160 });

        _cmbBaud.Items.AddRange(new object[] { 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600 });
        _cmbBaud.SelectedIndex = 4; // 115200
        _cmbDataBits.Items.AddRange(new object[] { 5, 6, 7, 8 });
        _cmbDataBits.SelectedIndex = 3;
        _cmbStopBits.Items.AddRange(new object[] { "1", "2" });
        _cmbStopBits.SelectedIndex = 0;
        _cmbParity.Items.AddRange(new object[] { "无", "奇", "偶" });
        _cmbParity.SelectedIndex = 0;

        // Open/Close button + status
        var btnPanel = new FlowLayoutPanel { AutoSize = true, Padding = new Padding(0, 4, 0, 0), BackColor = C_BG };
        _btnOpen = new Button { Text = "打开串口", FlatStyle = FlatStyle.Flat, BackColor = C_DN, ForeColor = Color.Black, Width = 100 };
        _btnOpen.Click += OnToggleSerial;

        _pnlStatusLed = new Panel { Size = new Size(12, 12), BackColor = Color.Red };
        _lblStatus = new Label { Text = "未连接", ForeColor = C_FG, AutoSize = true };

        btnPanel.Controls.Add(_btnOpen);
        btnPanel.Controls.Add(_pnlStatusLed);
        btnPanel.Controls.Add(_lblStatus);

        tbl.Controls.Add(btnPanel, 1, 5);

        foreach (Control c in tbl.Controls)
            if (c is Label l) { l.ForeColor = C_FG; l.BackColor = C_BG; }
            else if (c is ComboBox cb) { cb.BackColor = C_PANEL; cb.ForeColor = C_FG; cb.FlatStyle = FlatStyle.Flat; }

        grp.Controls.Add(tbl);
        return grp;
    }

    // ── Protocol Panel ──
    private GroupBox BuildProtocolPanel()
    {
        var grp = new GroupBox { Text = "协议", ForeColor = C_FG, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink };
        var panel = new FlowLayoutPanel { AutoSize = true, Padding = new Padding(4), BackColor = C_BG };

        _rbMmi = new RadioButton { Text = "MMI (核间通信)", Checked = true, ForeColor = C_FG, BackColor = C_BG, AutoSize = true };
        _rbRaw = new RadioButton { Text = "自定义 (Raw)", ForeColor = C_FG, BackColor = C_BG, AutoSize = true };

        _rbMmi.CheckedChanged += OnProtocolChanged;
        _rbRaw.CheckedChanged += OnProtocolChanged;

        panel.Controls.Add(_rbMmi);
        panel.Controls.Add(_rbRaw);
        grp.Controls.Add(panel);
        return grp;
    }

    // ── Command Panel (TabControl) ──
    private Panel BuildCommandPanel()
    {
        _tabCommands = new TabControl { Dock = DockStyle.Fill, BackColor = C_PANEL };
        _pnlCommands = new Panel { BackColor = C_BG };
        _pnlCommands.Controls.Add(_tabCommands);
        return _pnlCommands;
    }

    // ── Custom Send Panel ──
    private GroupBox BuildCustomPanel()
    {
        var grp = new GroupBox { Text = "自定义发送", ForeColor = C_FG, AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink };
        var tbl = new TableLayoutPanel { ColumnCount = 2, AutoSize = true, Padding = new Padding(4), BackColor = C_BG };

        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        tbl.RowStyles.Add(new RowStyle(SizeType.AutoSize));

        _txtCustomCmd = AddRow(tbl, "命令:", new TextBox { Width = 120, BackColor = C_PANEL, ForeColor = C_FG, BorderStyle = BorderStyle.FixedSingle });
        _txtCustomCmd.Text = "0001";
        _txtCustomData = AddRow(tbl, "数据(hex):", new TextBox { Width = 120, BackColor = C_PANEL, ForeColor = C_FG, BorderStyle = BorderStyle.FixedSingle });

        var btnPanel = new FlowLayoutPanel { AutoSize = true, Padding = new Padding(0, 2, 0, 0), BackColor = C_BG };
        _btnCustomSend = new Button { Text = "发送", FlatStyle = FlatStyle.Flat, BackColor = C_DN, ForeColor = Color.Black, Width = 80 };
        _btnCustomSend.Click += OnCustomSend;
        _btnCustomSendAck = new Button { Text = "发送并等ACK", FlatStyle = FlatStyle.Flat, BackColor = C_DN, ForeColor = Color.Black, Width = 110 };
        _btnCustomSendAck.Click += OnCustomSendAck;

        btnPanel.Controls.Add(_btnCustomSend);
        btnPanel.Controls.Add(_btnCustomSendAck);
        tbl.Controls.Add(btnPanel, 1, 2);

        foreach (Control c in tbl.Controls)
            if (c is Label l) { l.ForeColor = C_FG; l.BackColor = C_BG; }

        grp.Controls.Add(tbl);
        return grp;
    }

    // ── Status Bar ──
    private void BuildStatusBar()
    {
        _lblStatPort = new ToolStripStatusLabel("COM3 • 115200 8N1") { ForeColor = C_FG };
        _lblStatFrames = new ToolStripStatusLabel("TX:0 RX:0 ERR:0") { ForeColor = C_FG, Margin = new Padding(16, 0, 8, 0) };

        var status = new StatusStrip { BackColor = C_PANEL, ForeColor = C_FG };
        status.Items.Add(_lblStatPort);
        status.Items.Add(_lblStatFrames);
        Controls.Add(status);

        // Update stats periodically
        System.Windows.Forms.Timer statTimer = new() { Interval = 500 };
        statTimer.Tick += (_, _) =>
        {
            _lblStatPort.Text = $"{_serial.Cfg}";
            _lblStatFrames.Text = $"TX:{_logMgr.FrameTxCount} RX:{_logMgr.FrameRxCount} ERR:{_logMgr.ErrorCount}";
        };
        statTimer.Start();
    }

    // ── Helper: add label+control row ──
    private static T AddRow<T>(TableLayoutPanel tbl, string label, T control) where T : Control
    {
        int row = tbl.RowCount;
        tbl.RowCount++;
        tbl.RowStyles.Insert(row, new RowStyle(SizeType.AutoSize));

        var lbl = new Label { Text = label, AutoSize = true, Margin = new Padding(0, 4, 8, 0) };
        control.Margin = new Padding(0, 2, 0, 2);
        tbl.Controls.Add(lbl, 0, row);
        tbl.Controls.Add(control, 1, row);
        return control;
    }

    // ═══════════════════════════════════════════════════
    //  Command Buttons
    // ═══════════════════════════════════════════════════

    private void BuildCommandButtons()
    {
        _tabCommands.TabPages.Clear();

        var groups = _protoMgr.Active.CommandList
            .GroupBy(c => c.Group)
            .OrderBy(g => g.Key);

        foreach (var group in groups)
        {
            var tab = new TabPage(group.Key) { BackColor = C_BG };
            var flow = new FlowLayoutPanel
            {
                Dock = DockStyle.Fill,
                AutoScroll = true,
                Padding = new Padding(4),
                BackColor = C_BG
            };

            foreach (var cmd in group)
            {
                var btn = new Button
                {
                    Text = $"{cmd.Name}\n0x{cmd.Cmd:X4}",
                    Size = new Size(115, 46),
                    FlatStyle = FlatStyle.Flat,
                    BackColor = cmd.Direction == "UP" ? C_UP : C_DN,
                    ForeColor = Color.White,
                    Font = new Font("Microsoft YaHei UI", 8f),
                    Tag = cmd,
                    Margin = new Padding(2)
                };
                btn.Click += OnCommandButtonClick;
                flow.Controls.Add(btn);
            }

            tab.Controls.Add(flow);
            _tabCommands.TabPages.Add(tab);
        }
    }

    // ═══════════════════════════════════════════════════
    //  Event Handlers
    // ═══════════════════════════════════════════════════

    private void OnToggleSerial(object? sender, EventArgs e)
    {
        if (_serial.IsOpen)
        {
            _serial.Close();
            UpdateSerialUI();
            return;
        }

        var cfg = new SerialCfg
        {
            Port = (string?)_cmbPort.SelectedItem ?? "COM3",
            BaudRate = (int?)_cmbBaud.SelectedItem ?? 115200,
            DataBits = (int?)_cmbDataBits.SelectedItem ?? 8,
            StopBits = _cmbStopBits.SelectedIndex == 1 ? StopBits.Two : StopBits.One,
            Parity = _cmbParity.SelectedIndex switch { 1 => Parity.Odd, 2 => Parity.Even, _ => Parity.None }
        };

        try
        {
            _serial.Open(cfg);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"打开串口失败: {ex.Message}", "错误", MessageBoxButtons.OK, MessageBoxIcon.Error);
            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.Error,
                Decoded = $"打开串口失败: {ex.Message}"
            });
        }

        UpdateSerialUI();
    }

    private void UpdateSerialUI()
    {
        if (_serial.IsOpen)
        {
            _btnOpen.Text = "关闭串口";
            _btnOpen.BackColor = Color.FromArgb(0xFF, 0x47, 0x57);
            _btnOpen.ForeColor = Color.White;
            _pnlStatusLed.BackColor = Color.FromArgb(0x00, 0xFF, 0x88);
            _lblStatus.Text = $"已连接 {_serial.Cfg}";
            _cmbPort.Enabled = _cmbBaud.Enabled = _cmbDataBits.Enabled = _cmbStopBits.Enabled = _cmbParity.Enabled = false;
        }
        else
        {
            _btnOpen.Text = "打开串口";
            _btnOpen.BackColor = C_DN;
            _btnOpen.ForeColor = Color.Black;
            _pnlStatusLed.BackColor = Color.Red;
            _lblStatus.Text = "未连接";
            _cmbPort.Enabled = _cmbBaud.Enabled = _cmbDataBits.Enabled = _cmbStopBits.Enabled = _cmbParity.Enabled = true;
        }
    }

    private void OnProtocolChanged(object? sender, EventArgs e)
    {
        if (_rbMmi.Checked) _protoMgr.Switch("MMI");
        else if (_rbRaw.Checked) _protoMgr.Switch("Raw");

        _pnlCommands.Visible = _rbMmi.Checked;
        BuildCommandButtons();

        _logMgr.Add(new LogEntry
        {
            Time = DateTime.Now,
            Level = LogLevel.System,
            Decoded = $"协议切换至: {_protoMgr.Active.Name}"
        });
    }

    private void OnCommandButtonClick(object? sender, EventArgs e)
    {
        if (sender is not Button btn || btn.Tag is not CommandInfo cmd) return;

        byte[] data = [];
        if (cmd.HasData)
        {
            var input = Microsoft.VisualBasic.Interaction.InputBox(
                $"输入数据 (hex):", cmd.Name, "");
            if (string.IsNullOrWhiteSpace(input)) return;
            try { data = HexToBytes(input); }
            catch { MessageBox.Show("无效的 hex 数据", "错误"); return; }
        }

        var frame = _protoMgr.Active.Build(cmd.Cmd, data);
        _serial.Write(frame);
    }

    private void OnCustomSend(object? sender, EventArgs e)
    {
        try
        {
            ushort cmd = Convert.ToUInt16(_txtCustomCmd.Text.Trim().Replace("0x", "").Replace("0X", ""), 16);
            byte[] data = string.IsNullOrWhiteSpace(_txtCustomData.Text) ? [] : HexToBytes(_txtCustomData.Text);

            var frame = _protoMgr.Active.Build(cmd, data);
            _serial.Write(frame);
        }
        catch (Exception ex)
        {
            MessageBox.Show($"数据格式错误: {ex.Message}", "错误");
        }
    }

    private void OnCustomSendAck(object? sender, EventArgs e)
    {
        OnCustomSend(sender, e);
        // TODO: wait for ACK with timeout
    }

    private void OnLogEntry(LogEntry entry)
    {
        if (_paused) return;

        if (InvokeRequired)
        {
            Invoke(() => AppendLog(entry));
        }
        else
        {
            AppendLog(entry);
        }
    }

    private void AppendLog(LogEntry entry)
    {
        _rtbLog.SelectionStart = _rtbLog.TextLength;
        _rtbLog.SelectionLength = 0;

        Color color = entry.Level switch
        {
            LogLevel.RawTX => Color.FromArgb(0x00, 0xD2, 0xFF),
            LogLevel.RawRX => Color.FromArgb(0x00, 0xFF, 0x88),
            LogLevel.Error => Color.FromArgb(0xFF, 0x47, 0x57),
            LogLevel.Warning => Color.FromArgb(0xFF, 0xA5, 0x02),
            LogLevel.System => Color.FromArgb(0x80, 0x80, 0x80),
            _ => Color.FromArgb(0xE0, 0xE0, 0xE0)
        };

        _rtbLog.SelectionColor = color;
        _rtbLog.AppendText(entry.ToString() + Environment.NewLine);

        // Limit visible lines
        if (_rtbLog.Lines.Length > 2000)
        {
            var lines = _rtbLog.Lines;
            var keep = lines.Skip(lines.Length - 1000).ToArray();
            _rtbLog.Text = string.Join(Environment.NewLine, keep) + Environment.NewLine;
        }

        _rtbLog.ScrollToCaret();
    }

    private void OnPortScanTick(object? sender, EventArgs e)
    {
        var ports = _serial.ListPorts();
        // Update port list if changed
        var current = _cmbPort.Items.Cast<string>().ToArray();
        if (!ports.SequenceEqual(current))
        {
            _cmbPort.Items.Clear();
            foreach (var p in ports) _cmbPort.Items.Add(p);
            if (_cmbPort.Items.Count > 0 && _cmbPort.SelectedIndex < 0)
                _cmbPort.SelectedIndex = 0;
        }
    }

    private void OnSaveLog(object? sender, EventArgs e)
    {
        using var dlg = new SaveFileDialog
        {
            Filter = "日志文件|*.txt|所有文件|*.*",
            DefaultExt = "txt",
            FileName = $"mmi_log_{DateTime.Now:yyyyMMdd_HHmmss}.txt"
        };
        if (dlg.ShowDialog() == DialogResult.OK)
        {
            File.WriteAllText(dlg.FileName, _rtbLog.Text, System.Text.Encoding.UTF8);
            _logMgr.Add(new LogEntry
            {
                Time = DateTime.Now,
                Level = LogLevel.System,
                Decoded = $"日志已保存至: {Path.GetFileName(dlg.FileName)}"
            });
        }
    }

    // ── Helpers ──
    private static byte[] HexToBytes(string hex)
    {
        hex = hex.Replace(" ", "").Replace("-", "");
        var bytes = new byte[hex.Length / 2];
        for (int i = 0; i < bytes.Length; i++)
            bytes[i] = Convert.ToByte(hex.Substring(i * 2, 2), 16);
        return bytes;
    }
}

/// <summary>
/// Dark theme for ToolStrip
/// </summary>
public class DarkToolStripRenderer : ToolStripProfessionalRenderer
{
    public DarkToolStripRenderer() : base(new DarkColorTable()) { }
}

public class DarkColorTable : ProfessionalColorTable
{
    public override Color ToolStripGradientBegin => Color.FromArgb(0x28, 0x28, 0x40);
    public override Color ToolStripGradientMiddle => Color.FromArgb(0x28, 0x28, 0x40);
    public override Color ToolStripGradientEnd => Color.FromArgb(0x28, 0x28, 0x40);
    public override Color MenuStripGradientBegin => Color.FromArgb(0x28, 0x28, 0x40);
    public override Color MenuStripGradientEnd => Color.FromArgb(0x28, 0x28, 0x40);
}
