using System;

using System.Collections.Generic;

using System.Drawing;

using System.Drawing.Drawing2D;

using System.IO;

using System.IO.Ports;

using System.Linq;

using System.Net;

using System.Threading.Tasks;

using System.Windows.Forms;



namespace CountdownTool

{

    static class Program

    {

        [STAThread]

        static void Main()
        {
            try
            {
                string oldExe = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "countdown-tool.old.exe");
                if (File.Exists(oldExe)) File.Delete(oldExe);
            }
            catch { }

            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            try
            {
                Application.Run(new MainForm());
            }
            catch (Exception ex)
            {
                MessageBox.Show(
                    "Countdown Device Tool failed to start:\r\n\r\n" + ex.ToString(),
                    "Countdown Device Tool - Startup Error",
                    MessageBoxButtons.OK,
                    MessageBoxIcon.Error
                );
            }
        }

    }



    public partial class MainForm : Form

    {

        private bool isDeveloperMode = false;
        private int activeTabIndex = 0;

        private bool logsExpanded = true;

        private int activeTab = 0; // 0=Flash, 1=Build, 2=Serial

        private string selectedBoard = "waveshare-43c"; // "waveshare-43c" or "aztouch"

        private bool useUsb = false;

        private string workspaceRoot = "";



        private Panel headerPanel;

        private Label lblTitle;

        private Label lblSubtitle;

        private Button btnModeToggle;



        private Panel tabStrip;

        private Button btnTabFlash;

        private Button btnTabBuild;

        private Button btnTabSerial;



        private Panel panelFlash;
        private ProgressBar pbSplash;

        private Panel cardWaveshare;

        private Panel cardAzTouch;

        private Panel cardUsb;

        private Panel cardWifi;




        private ComboBox cmbComPort;

        private ComboBox txtHost;

        private Button btnTargetAction;

        private List<ProbedDevice> discoveredDevices = new List<ProbedDevice>();



        private ComboBox cmbSource;

        private Label lblFirmwareFile;

        private Label lblVersionBadge;



        private ProgressBar progressBar;

        private Button btnInstall;

        private Label lblFlashStatus;



        private Panel panelBuild;

        private ComboBox cmbBuildTarget;

        private Button btnBuildOnly;

        private TextBox txtCommitNote;

        private Button btnPublish;



        private Panel panelSerial;

        private ComboBox cmbSerialPort;

        private Button btnSerialConnect;

        private Button btnSerialCopy;

        private Button btnSerialClear;

        private TextBox txtSerial;



        private Panel panelLogDrawer;

        private Button btnToggleLogs;

        private Button btnCopyLogs;

        private Button btnClearLogs;
        private Button btnMaxLogs;
        private bool logsMaximized = false;

        private TextBox txtLogs;



        private SerialPort serialPort;


        private DateTime cachedGitHubVersionAt = DateTime.MinValue;

        private static readonly Color ColWinBg = Color.FromArgb(243, 243, 243);

        private static readonly Color ColCardBg = Color.White;

        private static readonly Color ColCardSelBg = Color.FromArgb(239, 246, 255);

        private static readonly Color ColBorder = Color.FromArgb(218, 222, 228);

        private static readonly Color ColAccent = Color.FromArgb(0, 103, 192);

        private static readonly Color ColText = Color.FromArgb(28, 32, 38);

        private static readonly Color ColMuted = Color.FromArgb(96, 104, 116);



        private class PortItem {
            public string BoardHint { get; set; }
            public string PortName { get; set; }
            public string Description { get; set; }
            public string Port { get { return PortName; } set { PortName = value; } }
            public string Desc { get { return Description; } set { Description = value; } }
            public override string ToString() {
                return string.IsNullOrEmpty(Description) ? PortName : PortName + " (" + Description + ")";
            }
        }



                private const string GITHUB_RAW_BASE = "https://raw.githubusercontent.com/lowenna/holiday/master/firmware";
        private string discoveredDeviceHost = "";
        private string waveshareHost = "";
        private string waveshareVersion = "";
        private string aztouchHost = "";
        private string aztouchVersion = "";
        private int boardSwitchSeq = 0;
        private string discoveredDeviceBoard = "";
        private string discoveredDeviceVersion = "";
        private string availableFirmwareVersion = "";

        private string GetLocalFirmwarePath(string board) {
            string fn = (board == "aztouch") ? "firmware-aztouch.bin" : "firmware-waveshare-43c.bin";
            string[] candidates = new string[] {
                Path.Combine(workspaceRoot, "firmware", fn),
                Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "firmware", fn),
                Path.Combine(Directory.GetCurrentDirectory(), "firmware", fn)
            };
            foreach (string c in candidates) {
                if (File.Exists(c)) return c;
            }
            return "";
        }

        private string GetLocalFirmwarePath(bool isAzTouch) {
            return GetLocalFirmwarePath(isAzTouch ? "aztouch" : "waveshare-43c");
        }

        private void SetBusy(bool busy) {
            SetBusy(busy, "", -1);
        }
private void RefreshVersionComparison() {
            if (lblVersionBadge == null) return;
            string inst = discoveredDeviceVersion ?? "";
            string avail = availableFirmwareVersion ?? "";
            if (string.IsNullOrEmpty(inst) && string.IsNullOrEmpty(avail)) {
                lblVersionBadge.Visible = false;
                return;
            }
            lblVersionBadge.Visible = true;
            if (!string.IsNullOrEmpty(inst) && !string.IsNullOrEmpty(avail)) {
                if (inst == avail) {
                    lblVersionBadge.Text = "UP TO DATE (" + inst + ")";
                    lblVersionBadge.BackColor = Color.FromArgb(220, 252, 231);
                    lblVersionBadge.ForeColor = Color.FromArgb(22, 101, 52);
                } else {
                    lblVersionBadge.Text = "UPDATE AVAILABLE: " + inst + " -> " + avail;
                    lblVersionBadge.BackColor = Color.FromArgb(254, 243, 199);
                    lblVersionBadge.ForeColor = Color.FromArgb(146, 64, 14);
                }
            } else if (!string.IsNullOrEmpty(avail)) {
                lblVersionBadge.Text = "AVAILABLE: " + avail;
                lblVersionBadge.BackColor = Color.FromArgb(219, 234, 254);
                lblVersionBadge.ForeColor = Color.FromArgb(30, 64, 175);
            } else {
                lblVersionBadge.Text = "INSTALLED: " + inst;
                lblVersionBadge.BackColor = Color.FromArgb(241, 245, 249);
                lblVersionBadge.ForeColor = Color.FromArgb(51, 65, 85);
            }
        }

        public MainForm()

        {
            BuildUi();

            System.Net.ServicePointManager.SecurityProtocol = System.Net.SecurityProtocolType.Tls12;
            AutoScaleMode = AutoScaleMode.None;

            Text = "Countdown Device Tool";

            StartPosition = FormStartPosition.CenterScreen;

            FormBorderStyle = FormBorderStyle.FixedSingle;

            MaximizeBox = false;

            BackColor = ColWinBg;

            Font = new Font("Segoe UI", 9.5f);



            try

            {

            
                Icon exeIcon = Icon.ExtractAssociatedIcon(Application.ExecutablePath);
                if (exeIcon != null) Icon = exeIcon;
            }
            catch { }

            workspaceRoot = FindWorkspaceRoot(); isDeveloperMode = !string.IsNullOrEmpty(workspaceRoot) && File.Exists(Path.Combine(workspaceRoot, "platformio.ini"));
            this.ClientSize = new Size(740, 560);
            SelectBoard("waveshare-43c");
            SelectConnection(false);
            ApplyModeState();
            
            this.Shown += async (s, e) =>
            {
                try
                {
                    await AutoScanOnStartupAsync();
                    UpdateVersionBadge();
                }
                catch { }
            };
        
        }

        private string FindWorkspaceRoot()

        {

            string[] candidates = new string[]

            {

                Environment.CurrentDirectory,

                AppDomain.CurrentDomain.BaseDirectory

            };

            foreach (string c in candidates)

            {

                if (string.IsNullOrEmpty(c)) continue;

                string dir = c.TrimEnd('\\', '/');

                if (File.Exists(Path.Combine(dir, "platformio.ini"))) return dir;

                DirectoryInfo parent = Directory.GetParent(dir);

                if (parent != null && File.Exists(Path.Combine(parent.FullName, "platformio.ini")))

                    return parent.FullName;

            }

            return "";

        }



        private void BuildUi()
        {
            // Full-width top header (740px) with User/Developer Mode toggle on top-right
            headerPanel = new Panel
            {
                Location = new Point(0, 0),
                Size = new Size(740, 74),
                BackColor = Color.White
            };
            headerPanel.Paint += (ps, pe) =>
            {
                using (Pen p = new Pen(ColBorder))
                    pe.Graphics.DrawLine(p, 0, headerPanel.Height - 1, headerPanel.Width, headerPanel.Height - 1);
            };

            lblTitle = new Label
            {
                Text = "Countdown Device Tool",
                Font = new Font("Segoe UI Semibold", 14.5f),
                ForeColor = ColText,
                Location = new Point(22, 12),
                Size = new Size(460, 28)
            };

            lblSubtitle = new Label
            {
                Text = "Install or update device. Vibe coded. John says there are many bugs",
                Font = new Font("Segoe UI", 9f),
                ForeColor = ColMuted,
                Location = new Point(24, 42),
                Size = new Size(460, 20)
            };

            btnModeToggle = new Button
            {
                Text = isDeveloperMode ? "Developer Mode" : "User Mode",
                Font = new Font("Segoe UI", 9.5f, FontStyle.Bold),
                ForeColor = Color.FromArgb(30, 41, 59),
                BackColor = Color.FromArgb(241, 245, 249),
                FlatStyle = FlatStyle.Flat,
                Location = new Point(564, 20),
                Size = new Size(150, 34),
                Cursor = Cursors.Hand
            };
            btnModeToggle.FlatAppearance.BorderColor = Color.FromArgb(203, 213, 225);
            btnModeToggle.Click += (s, e) =>
            {
                isDeveloperMode = !isDeveloperMode;
                if (isDeveloperMode) logsExpanded = true;
                ApplyModeState();
            };

            headerPanel.Controls.Add(lblTitle);
            headerPanel.Controls.Add(lblSubtitle);
            headerPanel.Controls.Add(btnModeToggle);
            this.Controls.Add(headerPanel);

            // Developer tab strip (hidden in User Mode)
            tabStrip = new Panel
            {
                Location = new Point(0, 74),
                Size = new Size(740, 42),
                BackColor = Color.White,
                Visible = isDeveloperMode
            };
            tabStrip.Paint += (ps, pe) =>
            {
                using (Pen p = new Pen(ColBorder))
                    pe.Graphics.DrawLine(p, 0, tabStrip.Height - 1, tabStrip.Width, tabStrip.Height - 1);
            };

            btnTabFlash = MakeTabButton("Flash Firmware", 22, 0);
            btnTabBuild = MakeTabButton("Build && Publish", 168, 1);
            btnTabSerial = MakeTabButton("Serial Monitor", 314, 2); btnTabScreen = MakeTabButton("Live Screen", 460, 3);

            tabStrip.Controls.Add(btnTabFlash);
            tabStrip.Controls.Add(btnTabBuild);
            tabStrip.Controls.Add(btnTabSerial); tabStrip.Controls.Add(btnTabScreen);
            this.Controls.Add(tabStrip);

            int contentTop = isDeveloperMode ? 116 : 74;

            panelFlash = new Panel
            {
                Location = new Point(0, contentTop),
                Size = new Size(740, 388),
                BackColor = Color.FromArgb(248, 250, 252)
            };

            Label lblStep1 = new Label
            {
                Text = "1. Choose Your Device",
                Font = new Font("Segoe UI Semibold", 10.5f),
                ForeColor = ColText,
                Location = new Point(22, 16),
                Size = new Size(300, 24)
            };
            panelFlash.Controls.Add(lblStep1);

            cardWaveshare = BuildChoiceCard(
                new Point(22, 46),
                new Size(338, 72),
                "Waveshare 4.3C (ESP32-S3)",
                "800x480 Widescreen IPS Touch",
                "waveshare",
                () => SelectBoard("waveshare-43c"));

            cardAzTouch = BuildChoiceCard(
                new Point(376, 46),
                new Size(338, 72),
                "AZ-Touch MOD (ESP32)",
                "320x240 Compact Wall Display",
                "aztouch",
                () => SelectBoard("aztouch"));

            panelFlash.Controls.Add(cardWaveshare);
            panelFlash.Controls.Add(cardAzTouch);

            Label lblStep2 = new Label
            {
                Text = "2. Connection && Firmware Source",
                Font = new Font("Segoe UI Semibold", 10.5f),
                ForeColor = ColText,
                Location = new Point(22, 134),
                Size = new Size(340, 24)
            };
            panelFlash.Controls.Add(lblStep2);

            cardUsb = BuildChoiceCard(
                new Point(22, 164),
                new Size(338, 72),
                "USB Cable (COM Port)",
                "Direct flash via USB serial",
                "usb",
                () => SelectConnection(true));

            cardWifi = BuildChoiceCard(
                new Point(376, 164),
                new Size(338, 72),
                "Wi-Fi Update (OTA)",
                "Wireless update over local network",
                "wifi",
                () => SelectConnection(false));

            panelFlash.Controls.Add(cardUsb);
            panelFlash.Controls.Add(cardWifi);

            // Target Host / Port & Firmware Source Box
            Panel boxTarget = new Panel
            {
                Location = new Point(22, 248),
                Size = new Size(692, 86),
                BackColor = Color.White
            };
            boxTarget.Paint += (ps, pe) =>
            {
                using (Pen p = new Pen(ColBorder))
                    pe.Graphics.DrawRectangle(p, 0, 0, boxTarget.Width - 1, boxTarget.Height - 1);
            };

            Label lblTargetCaption = new Label
            {
                Text = "Target Port / Host:",
                Font = new Font("Segoe UI", 9.5f),
                ForeColor = ColMuted,
                Location = new Point(14, 14),
                Size = new Size(124, 22)
            };

            cmbComPort = new ComboBox
            {
                Location = new Point(142, 11),
                Size = new Size(416, 26),
                DropDownStyle = ComboBoxStyle.DropDownList,
                Font = new Font("Segoe UI", 9.5f),
                Visible = false
            };

            txtHost = new ComboBox
            {
                Location = new Point(142, 11),
                Size = new Size(416, 26),
                DropDownStyle = ComboBoxStyle.DropDown,
                Font = new Font("Segoe UI", 9.5f),
                Text = ""
            };
            txtHost.SelectedIndexChanged += (s, e) =>
            {
                var item = txtHost.SelectedItem as ProbedDevice;
                if (item != null)
                {
                    discoveredDeviceHost = item.Host;
                    discoveredDeviceBoard = item.Board;
                    discoveredDeviceVersion = item.Version;
                    UpdateVersionComparisonPill();
                }
            };
            txtHost.Leave += async (s, e) =>
            {
                string h = ExtractCleanHost(txtHost.Text);
                if (!useUsb && !string.IsNullOrEmpty(h))
                {
                    var hit = await ProbeSingleHostAsync(h, 1500);
                    if (hit != null)
                    {
                        UpsertDiscoveredDevice(hit);
                        if (hit.Board != selectedBoard) SelectBoard(hit.Board);
                        else SyncHostDropdownForBoard(selectedBoard, hit.Host);
                        discoveredDeviceHost = hit.Host;
                        discoveredDeviceBoard = hit.Board;
                        discoveredDeviceVersion = hit.Version;
                        UpdateVersionComparisonPill();
                    }
                }
            };

            btnTargetAction = new Button
            {
                Text = "Scan Wi-Fi",
                Font = new Font("Segoe UI", 9f),
                Location = new Point(568, 10),
                Size = new Size(110, 28),
                FlatStyle = FlatStyle.Flat,
                BackColor = Color.FromArgb(248, 250, 252),
                Cursor = Cursors.Hand
            };
            btnTargetAction.FlatAppearance.BorderColor = ColBorder;
            btnTargetAction.Click += async (s, e) =>
            {
                if (cmbComPort.Visible)
                {
                    RefreshComPorts();
                    lblFlashStatus.Text = "Refreshed USB COM ports.";
                }
                else
                {
                    await ScanWifiDevicesAsync();
                }
            };

            Label lblSrcCaption = new Label
            {
                Text = "Firmware Source:",
                Font = new Font("Segoe UI", 9.5f),
                ForeColor = ColMuted,
                Location = new Point(14, 51),
                Size = new Size(124, 22)
            };

            cmbSource = new ComboBox
            {
                Location = new Point(142, 48),
                Size = new Size(158, 26),
                DropDownStyle = ComboBoxStyle.DropDownList,
                Font = new Font("Segoe UI", 9f)
            };
            cmbSource.Items.AddRange(new object[] { "Local firmware/*.bin", "Latest GitHub Release" });
            cmbSource.SelectedIndex = 1;
            cmbSource.SelectedIndexChanged += async (s, e) =>
            {
                await RefreshAvailableVersionAsync();
                UpdateVersionBadge();
            };

            lblFirmwareFile = new Label
            {
                Text = "firmware-waveshare-43c.bin",
                Font = new Font("Segoe UI Semibold", 8.5f),
                ForeColor = Color.FromArgb(22, 163, 74),
                Location = new Point(304, 51),
                Size = new Size(148, 22),
                AutoEllipsis = true
            };

            lblVersionBadge = new Label
            {
                Text = "",
                Font = new Font("Segoe UI Semibold", 7.8f),
                ForeColor = Color.FromArgb(146, 64, 14),
                BackColor = Color.FromArgb(254, 243, 199),
                TextAlign = ContentAlignment.MiddleCenter,
                Location = new Point(454, 48),
                Size = new Size(224, 24),
                AutoEllipsis = true,
                Visible = false
            };

            boxTarget.Controls.Add(lblTargetCaption);
            boxTarget.Controls.Add(cmbComPort);
            boxTarget.Controls.Add(txtHost);
            boxTarget.Controls.Add(btnTargetAction);
            boxTarget.Controls.Add(lblSrcCaption);
            boxTarget.Controls.Add(cmbSource);
            boxTarget.Controls.Add(lblFirmwareFile);
            boxTarget.Controls.Add(lblVersionBadge);
            panelFlash.Controls.Add(boxTarget);

            // Step 3: Install Firmware
            Label lblStep3 = new Label
            {
                Text = "3. Install Firmware",
                Font = new Font("Segoe UI Semibold", 10.5f),
                ForeColor = ColText,
                Location = new Point(22, 346),
                Size = new Size(260, 24)
            };
            panelFlash.Controls.Add(lblStep3);

            progressBar = new ProgressBar
            {
                Location = new Point(22, 376),
                Size = new Size(512, 32),
                Style = ProgressBarStyle.Continuous
            };

            btnInstall = new Button
            {
                Text = "Install Firmware",
                Font = new Font("Segoe UI Semibold", 10f),
                ForeColor = Color.White,
                BackColor = ColAccent,
                FlatStyle = FlatStyle.Flat,
                Location = new Point(548, 374),
                Size = new Size(166, 36),
                Cursor = Cursors.Hand
            };
            btnInstall.FlatAppearance.BorderSize = 0;
            btnInstall.Click += async (s, e) => await InstallFirmwareAsync();

            lblFlashStatus = new Label
            {
                Text = "Ready.",
                Font = new Font("Segoe UI", 9.5f),
                ForeColor = ColMuted,
                Location = new Point(22, 416),
                Size = new Size(692, 22)
            };

            panelFlash.Height = 446;
            panelFlash.Controls.Add(progressBar);
            panelFlash.Controls.Add(btnInstall);
            panelFlash.Controls.Add(lblFlashStatus);
            this.Controls.Add(panelFlash);

            // Activity Logs Drawer at bottom
            panelLogDrawer = new Panel
            {
                Location = new Point(0, contentTop + 446),
                Size = new Size(740, 48),
                BackColor = Color.FromArgb(248, 250, 252)
            };

            btnToggleLogs = new Button
            {
                Text = "Show Activity Logs",
                Font = new Font("Segoe UI", 9f),
                Location = new Point(22, 8),
                Size = new Size(156, 30),
                FlatStyle = FlatStyle.Flat,
                BackColor = Color.White,
                Cursor = Cursors.Hand
            };
            btnToggleLogs.FlatAppearance.BorderColor = ColBorder;
            btnToggleLogs.Click += (s, e) =>
            {
                logsExpanded = !logsExpanded;
                UpdateWindowHeight();
            };

            btnCopyLogs = new Button
            {
                Text = "Copy Logs",
                Font = new Font("Segoe UI", 9f),
                Location = new Point(544, 8),
                Size = new Size(92, 30),
                FlatStyle = FlatStyle.Flat,
                BackColor = Color.White,
                Visible = false,
                Cursor = Cursors.Hand
            };
            btnCopyLogs.FlatAppearance.BorderColor = ColBorder;
            btnCopyLogs.Click += (s, e) =>
            {
                if (!string.IsNullOrEmpty(txtLogs.Text))
                    Clipboard.SetText(txtLogs.Text);
            };

            btnClearLogs = new Button
            {
                Text = "Clear",
                Font = new Font("Segoe UI", 9f),
                Location = new Point(644, 8),
                Size = new Size(70, 30),
                FlatStyle = FlatStyle.Flat,
                BackColor = Color.White,
                Visible = false,
                Cursor = Cursors.Hand
            };
            btnClearLogs.FlatAppearance.BorderColor = ColBorder;
            btnClearLogs.Click += (s, e) => txtLogs.Clear();

            txtLogs = new TextBox
            {
                Location = new Point(22, 46),
                Size = new Size(692, 136),
                Multiline = true,
                ReadOnly = true,
                ScrollBars = ScrollBars.Vertical,
                Font = new Font("Consolas", 10f),
                BackColor = Color.FromArgb(15, 23, 42),
                ForeColor = Color.FromArgb(226, 232, 240),
                Visible = false
            };

            panelLogDrawer.Controls.Add(btnToggleLogs);
            panelLogDrawer.Controls.Add(btnCopyLogs);
            panelLogDrawer.Controls.Add(btnClearLogs);
            btnMaxLogs = new Button { Text = "Maximize Logs", Font = new Font("Segoe UI", 9f), Size = new Size(112, 30), FlatStyle = FlatStyle.Flat, BackColor = Color.White, Visible = false, Cursor = Cursors.Hand };
            btnMaxLogs.FlatAppearance.BorderColor = ColBorder;
            btnMaxLogs.Click += delegate { logsMaximized = !logsMaximized; UpdateWindowHeight(); };
            panelLogDrawer.Controls.Add(btnMaxLogs);
            txtLogs.Visible = true;
            panelLogDrawer.Controls.Add(txtLogs);
            this.Controls.Add(panelLogDrawer);
            Action<Control, Action> wireCardClick = null;
            wireCardClick = (ctrl, act) =>
            {
                if (ctrl == null) return;
                ctrl.Cursor = Cursors.Hand;
                ctrl.Click += (cs, ce) => act();
                foreach (Control child in ctrl.Controls)
                {
                    wireCardClick(child, act);
                }
            };


            BuildDevPanels(); BuildLiveScreenPanel(contentTop);
        }



        private Button MakeTabButton(string text, int x, int idx)

        {

            Button b = new Button

            {

                Text = text,

                Location = new Point(x, 2),

                Size = new Size(132, 34),

                FlatStyle = FlatStyle.Flat,

                BackColor = Color.White,

                ForeColor = ColMuted,

                Font = new Font("Segoe UI Semibold", 9.2f),

                Cursor = Cursors.Hand

            };

            b.FlatAppearance.BorderSize = 0;

            b.Click += (s, e) => SwitchTab(idx);

            return b;

        }



                private Panel BuildChoiceCard(Point loc, Size sz, string title, string subtitle, string iconKey, Action onClick)
        {
            Panel card = new Panel
            {
                Location = loc,
                Size = sz,
                BackColor = Color.White,
                Cursor = Cursors.Hand,
                Tag = false
            };
            card.Paint += (ps, pe) =>
            {
                bool sel = (card.Tag is bool) && (bool)card.Tag;
                Color borderCol = sel ? Color.FromArgb(2, 132, 199) : Color.FromArgb(203, 213, 225);
                int penW = sel ? 2 : 1;
                using (Pen p = new Pen(borderCol, penW))
                {
                    pe.Graphics.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                    pe.Graphics.DrawRectangle(p, penW / 2, penW / 2, card.Width - penW - 1, card.Height - penW - 1);
                }
            };

            PictureBox pic = new PictureBox
            {
                Location = new Point(16, 17),
                Size = new Size(36, 36),
                SizeMode = PictureBoxSizeMode.CenterImage,
                BackColor = Color.Transparent,
                Cursor = Cursors.Hand
            };
            try { pic.Image = CreateCardGlyph(iconKey); } catch { }
            Label lblT = new Label
            {
                Text = title,
                Font = new Font("Segoe UI Semibold", 10.5f),
                ForeColor = Color.FromArgb(15, 23, 42),
                Location = new Point(62, 15),
                Size = new Size(sz.Width - 74, 22),
                BackColor = Color.Transparent,
                Cursor = Cursors.Hand
            };

            Label lblS = new Label
            {
                Text = subtitle,
                Font = new Font("Segoe UI", 8.8f),
                ForeColor = Color.FromArgb(100, 116, 139),
                Location = new Point(62, 38),
                Size = new Size(sz.Width - 74, 20),
                BackColor = Color.Transparent,
                Cursor = Cursors.Hand
            };

            EventHandler clickHandler = (cs, ce) => { if (onClick != null) onClick(); };
            card.Click += clickHandler;
            pic.Click += clickHandler;
            lblT.Click += clickHandler;
            lblS.Click += clickHandler;

            card.Controls.Add(pic);
            card.Controls.Add(lblT);
            card.Controls.Add(lblS);
            return card;
        }



        private void DrawCardIcon(Graphics g, string kind, bool selected)

        {

            g.SmoothingMode = SmoothingMode.AntiAlias;

            Color fg = selected ? ColAccent : Color.FromArgb(85, 96, 112);

            Color fillSoft = selected ? Color.FromArgb(219, 234, 254) : Color.FromArgb(238, 241, 246);



            using (SolidBrush bg = new SolidBrush(fillSoft))

                g.FillEllipse(bg, 1, 1, 34, 34);



            using (Pen pen = new Pen(fg, 1.8f))

            using (SolidBrush br = new SolidBrush(fg))

            {

                if (kind == "waveshare-43c")

                {

                    g.DrawRectangle(pen, 7, 10, 22, 13);

                    g.DrawLine(pen, 14, 23, 12, 27);

                    g.DrawLine(pen, 22, 23, 24, 27);

                    g.DrawLine(pen, 10, 27, 26, 27);

                }

                else if (kind == "aztouch")

                {

                    g.DrawRectangle(pen, 11, 8, 14, 20);

                    g.FillEllipse(br, 17, 24, 2, 2);

                }

                else if (kind == "usb")

                {

                    g.DrawLine(pen, 18, 28, 18, 11);

                    g.FillPolygon(br, new Point[] { new Point(18, 7), new Point(14, 12), new Point(22, 12) });

                    g.DrawLine(pen, 18, 21, 12, 17);

                    g.FillEllipse(br, 10, 14, 4, 4);

                    g.DrawLine(pen, 18, 18, 24, 14);

                    g.FillRectangle(br, 22, 11, 4, 4);

                }

                else if (kind == "wifi")

                {

                    g.DrawArc(pen, 8, 11, 20, 18, 225, 90);

                    g.DrawArc(pen, 12, 15, 12, 12, 225, 90);

                    g.FillEllipse(br, 16, 23, 4, 4);

                }

            }

        }



        private void SetCardSelected(Panel card, bool sel)

        {

            card.Tag = sel;

            card.BackColor = sel ? ColCardSelBg : ColCardBg;

            card.Invalidate();

            foreach (Control c in card.Controls) c.Invalidate();

        }



                private void StyleChoiceCard(Panel card, bool selected)
        {
            if (card == null) return;
            card.Tag = selected;
            card.BackColor = selected ? Color.FromArgb(239, 246, 255) : Color.White;
            foreach (Control c in card.Controls)
            {
                if (c is Label) c.BackColor = card.BackColor;
            }
            card.Invalidate(true);
        }

        
                private void SelectConnection(bool usb)
        {
            useUsb = usb;
            StyleChoiceCard(cardUsb, usb);
            StyleChoiceCard(cardWifi, !usb);

            if (cmbComPort != null) cmbComPort.Visible = usb;
            if (txtHost != null) txtHost.Visible = !usb;
            if (btnTargetAction != null) btnTargetAction.Text = usb ? "Refresh" : "Scan Wi-Fi";
            if (usb) RefreshComPorts();

            if (!usb && txtHost != null)
            {
                string knownHost = (selectedBoard == "waveshare-43c") ? waveshareHost : aztouchHost;
                if (!string.IsNullOrEmpty(knownHost))
                    txtHost.Text = knownHost;
            }
            UpdateVersionBadge();
        }
        private void SelectBoard(string board)
        {
            selectedBoard = board;
            int seq = ++boardSwitchSeq;
            StyleChoiceCard(cardWaveshare, board == "waveshare-43c");
            StyleChoiceCard(cardAzTouch, board == "aztouch");

            SyncHostDropdownForBoard(board, null);

            if (lblFirmwareFile != null)
                lblFirmwareFile.Text = (board == "waveshare-43c") ? "firmware-waveshare-43c.bin" : "firmware-aztouch.bin";

            UpdateVersionComparisonPill();
            var t = RefreshBoardVersionSafeAsync(board, seq);
        }

        private async Task RefreshBoardVersionSafeAsync(string board, int seq)
        {
            await RefreshAvailableVersionAsync();
            if (seq == boardSwitchSeq && selectedBoard == board)
                UpdateVersionComparisonPill();
        }

        



        



                private Panel pnlSplashOverlay;
        private Label lblSplashStatus;

        
        private void AppendLog(string msg)
        {
            if (txtLogs == null) return;
            if (txtLogs.InvokeRequired)
            {
                txtLogs.BeginInvoke(new Action<string>(AppendLog), msg);
                return;
            }
            string line = string.Format("[{0:HH:mm:ss}] {1}", DateTime.Now, msg);
            if (txtLogs.TextLength > 65536) txtLogs.Text = txtLogs.Text.Substring(32768); txtLogs.AppendText(line + Environment.NewLine);
        }

        private void SetBusy(bool busy, string status = null, int progress = -1)
        {
            if (btnInstall != null) btnInstall.Enabled = !busy;
            if (btnTargetAction != null) btnTargetAction.Enabled = !busy;
            if (btnBuildOnly != null) btnBuildOnly.Enabled = !busy;
            if (btnPublish != null) btnPublish.Enabled = !busy;
            if (status != null && lblFlashStatus != null) lblFlashStatus.Text = status;
            if (progress >= 0 && progress <= 100 && progressBar != null) progressBar.Value = progress;
        }

                        private void ApplyModeState()
        {
            if (btnModeToggle != null)
            {
                btnModeToggle.Text = isDeveloperMode ? "Developer Mode" : "User Mode";
                btnModeToggle.BackColor = isDeveloperMode
                    ? Color.FromArgb(224, 242, 254)
                    : Color.FromArgb(241, 245, 249);
                btnModeToggle.ForeColor = isDeveloperMode
                    ? Color.FromArgb(3, 105, 161)
                    : Color.FromArgb(30, 41, 59);
            }

            if (headerPanel != null)
            {
                headerPanel.Location = new Point(0, 0);
                headerPanel.Size = new Size(740, 74);
            }

            if (cmbSource != null && cmbSource.Items.Count > 1) cmbSource.SelectedIndex = isDeveloperMode ? 0 : 1;
            if (tabStrip != null)
            {
                tabStrip.Location = new Point(0, 74);
                tabStrip.Size = new Size(740, 40);
                tabStrip.Visible = isDeveloperMode;
                if (isDeveloperMode) tabStrip.BringToFront();
            }

            int contentTop = isDeveloperMode ? 114 : 74;
            if (panelFlash != null) { panelFlash.Location = new Point(0, contentTop); panelFlash.Size = new Size(740, 412); }
            if (panelBuild != null) { panelBuild.Location = new Point(0, contentTop); panelBuild.Size = new Size(740, 412); }
            if (panelSerial != null) { panelSerial.Location = new Point(0, contentTop); panelSerial.Size = new Size(740, 412); }
            if (panelScreen != null) { panelScreen.Location = new Point(0, contentTop); panelScreen.Size = new Size(740, 412); }

            if (!isDeveloperMode)
            {
                SwitchTab(0);
            }
            else
            {
                SwitchTab(activeTabIndex);
            }
        }

        private void SwitchTab(int idx)
        {
            activeTabIndex = idx;
            if (panelFlash != null) panelFlash.Visible = (idx == 0);
            if (panelBuild != null) panelBuild.Visible = (idx == 1);
            if (panelSerial != null) panelSerial.Visible = (idx == 2); if (panelScreen != null) panelScreen.Visible = (idx == 3);

            Button[] tabs = new Button[] { btnTabFlash, btnTabBuild, btnTabSerial, btnTabScreen };
            for (int i = 0; i < tabs.Length; i++)
            {
                if (tabs[i] == null) continue;
                bool active = (i == idx);
                tabs[i].ForeColor = active ? Color.FromArgb(2, 132, 199) : Color.FromArgb(100, 116, 139);
                tabs[i].Font = new Font("Segoe UI", 9.5f, active ? FontStyle.Bold : FontStyle.Regular);
            }

            if (idx == 1 && panelBuild != null) panelBuild.BringToFront();
            else if (idx == 2 && panelSerial != null) panelSerial.BringToFront(); else if (idx == 3 && panelScreen != null) { panelScreen.BringToFront(); var t = RefreshLiveScreenAsync(true); }
            else if (panelFlash != null) panelFlash.BringToFront();

            if (tabStrip != null && tabStrip.Visible) tabStrip.BringToFront();
            if (headerPanel != null) headerPanel.BringToFront();

            UpdateWindowHeight();
        }

        private void UpdateWindowHeight()
        {
            int baseTop = isDeveloperMode ? 114 : 74;
            if (isDeveloperMode && txtLogs != null) txtLogs.Visible = true;
            bool logsOpen = isDeveloperMode || logsExpanded;
            if (!logsOpen) logsMaximized = false;

            bool isLiveScreen = (isDeveloperMode && activeTabIndex == 3 && !logsMaximized);
            int rawW = (pbLiveScreen != null && pbLiveScreen.Image != null) ? pbLiveScreen.Image.Width : 320;
            int rawH = (pbLiveScreen != null && pbLiveScreen.Image != null) ? pbLiveScreen.Image.Height : 240;
            int scaledW = Math.Max(160, (rawW * screenZoomPct) / 100);
            int scaledH = Math.Max(120, (rawH * screenZoomPct) / 100);

            int frameW = isLiveScreen ? Math.Max(696, scaledW + 24) : 696;
            int frameH = isLiveScreen ? Math.Max(264, scaledH + 24) : 326;
            int winW = isLiveScreen ? (frameW + 44) : 740;
            int contentH = isLiveScreen ? (56 + frameH + 30) : 412;

            if (headerPanel != null) headerPanel.Width = winW;
            if (btnModeToggle != null) btnModeToggle.Location = new Point(winW - 176, 20);
            if (tabStrip != null) tabStrip.Width = winW;

            if (panelScreen != null)
            {
                panelScreen.Location = new Point(0, baseTop);
                panelScreen.Size = new Size(winW, contentH);
            }
            if (pnlScreenToolbar != null)
            {
                pnlScreenToolbar.Width = frameW;
            }
            if (pnlScreenFrame != null)
            {
                pnlScreenFrame.Size = new Size(frameW, frameH);
            }
            if (pbLiveScreen != null && pnlScreenFrame != null)
            {
                pbLiveScreen.SizeMode = PictureBoxSizeMode.Normal;
                pbLiveScreen.Size = new Size(scaledW, scaledH);
                pbLiveScreen.Location = new Point((pnlScreenFrame.Width - scaledW) / 2, (pnlScreenFrame.Height - scaledH) / 2);
            }
            if (lblScreenInfo != null)
            {
                lblScreenInfo.Location = new Point(22, 56 + frameH + 6);
                lblScreenInfo.Width = frameW;
            }

            int drawerY = logsMaximized ? (baseTop + 8) : (baseTop + contentH);
            int drawerH = logsMaximized ? 584 : (logsOpen ? 184 : 36);
            int drawerW = winW - 44;

            if (panelLogDrawer != null)
            {
                panelLogDrawer.Location = new Point(22, drawerY);
                panelLogDrawer.Size = new Size(drawerW, drawerH);
                panelLogDrawer.Visible = true;
                panelLogDrawer.BringToFront();
            }
            if (btnToggleLogs != null)
            {
                btnToggleLogs.Visible = !isDeveloperMode && !logsMaximized;
                btnToggleLogs.Location = new Point(0, 0);
                btnToggleLogs.Text = logsOpen ? "Hide Activity Logs" : "Show Activity Logs";
            }
            int bx = (isDeveloperMode || logsMaximized) ? 0 : 156;
            if (btnCopyLogs != null) { btnCopyLogs.Location = new Point(bx, 0); btnCopyLogs.Visible = logsOpen; }
            if (btnClearLogs != null) { btnClearLogs.Location = new Point(bx + 106, 0); btnClearLogs.Visible = logsOpen; }
            if (btnMaxLogs != null) { btnMaxLogs.Location = new Point(bx + 212, 0); btnMaxLogs.Text = logsMaximized ? "Restore Logs" : "Maximize Logs"; btnMaxLogs.Visible = logsOpen; }
            if (txtLogs != null)
            {
                txtLogs.Visible = logsOpen;
                txtLogs.Location = new Point(0, 36);
                txtLogs.Size = new Size(drawerW - 4, drawerH - 40);
            }
            int targetH = logsMaximized ? (baseTop + 604) : (drawerY + (logsOpen ? 196 : 48));
            this.ClientSize = new Size(winW, targetH);
        }

                private void HideStartupSplash()
        {
            try
            {
                if (pnlSplashOverlay != null)
                {
                    pnlSplashOverlay.Visible = false;
                    pnlSplashOverlay.Enabled = false;
                    pnlSplashOverlay.SendToBack();
                    if (this.Controls.Contains(pnlSplashOverlay))
                        this.Controls.Remove(pnlSplashOverlay);
                    pnlSplashOverlay.Dispose();
                }
            }
            catch { }
            finally
            {
                pnlSplashOverlay = null;
            }
            if (headerPanel != null) { headerPanel.Visible = true; headerPanel.BringToFront(); }
            if (panelFlash != null) { panelFlash.Visible = true; panelFlash.Enabled = true; panelFlash.BringToFront(); }
            if (panelLogDrawer != null) { panelLogDrawer.Visible = true; panelLogDrawer.BringToFront(); }
        }

        private Bitmap CreateCardGlyph(string key)
        {
            Bitmap bmp = new Bitmap(36, 36);
            using (Graphics g = Graphics.FromImage(bmp))
            {
                g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
                g.Clear(Color.Transparent);
                Color accent = Color.FromArgb(2, 132, 199);
                Color dark = Color.FromArgb(51, 65, 85);

                using (Pen pAccent = new Pen(accent, 2.2f))
                using (Pen pDark = new Pen(dark, 2.0f))
                using (SolidBrush bAccent = new SolidBrush(Color.FromArgb(36, 2, 132, 199)))
                using (SolidBrush bSolid = new SolidBrush(accent))
                {
                    if (key == "waveshare-43c" || key == "waveshare")
                    {
                        // Widescreen landscape display
                        Rectangle scr = new Rectangle(3, 7, 30, 18);
                        g.FillRectangle(bAccent, scr);
                        g.DrawRectangle(pDark, scr);
                        g.DrawLine(pAccent, 8, 12, 22, 12);
                        g.DrawLine(pDark, 8, 17, 17, 17);
                        g.DrawLine(pDark, 14, 25, 14, 29);
                        g.DrawLine(pDark, 22, 25, 22, 29);
                        g.DrawLine(pDark, 10, 29, 26, 29);
                    }
                    else if (key == "aztouch")
                    {
                        // Compact wall-mounted portrait display
                        Rectangle body = new Rectangle(8, 3, 20, 30);
                        g.FillRectangle(bAccent, body);
                        g.DrawRectangle(pDark, body);
                        g.DrawRectangle(pAccent, 11, 7, 14, 17);
                        g.FillEllipse(bSolid, 16, 27, 4, 4);
                    }
                    else if (key == "usb")
                    {
                        // USB connector glyph
                        g.DrawLine(pDark, 18, 30, 18, 9);
                        g.FillPolygon(bSolid, new Point[] { new Point(18, 4), new Point(14, 10), new Point(22, 10) });
                        g.DrawLine(pDark, 18, 22, 11, 17);
                        g.DrawLine(pDark, 11, 17, 11, 13);
                        g.FillEllipse(bSolid, 8, 10, 6, 6);
                        g.DrawLine(pDark, 18, 19, 25, 14);
                        g.DrawLine(pDark, 25, 14, 25, 11);
                        g.FillRectangle(bSolid, 22, 7, 6, 6);
                        g.FillEllipse(bSolid, 15, 27, 6, 6);
                    }
                    else
                    {
                        // Wi-Fi signal arcs
                        pAccent.StartCap = System.Drawing.Drawing2D.LineCap.Round;
                        pAccent.EndCap = System.Drawing.Drawing2D.LineCap.Round;
                        g.DrawArc(pAccent, 4, 8, 28, 28, 225, 90);
                        g.DrawArc(pAccent, 9, 13, 18, 18, 225, 90);
                        g.DrawArc(pAccent, 14, 18, 8, 8, 225, 90);
                        g.FillEllipse(bSolid, 16, 26, 4, 4);
                    }
                }
            }
            return bmp;
        }
}
}































