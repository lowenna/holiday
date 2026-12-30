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

        private bool logsExpanded = false;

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

        private TextBox txtHost;

        private Button btnTargetAction;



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

            workspaceRoot = FindWorkspaceRoot();
            this.ClientSize = new Size(740, 560);
            ApplyModeState();
            BuildStartupSplash();
            this.Shown += async (s, e) =>
            {
                var sw = System.Diagnostics.Stopwatch.StartNew();
                try
                {
                    await Task.Delay(80);
                    await RefreshAvailableVersionAsync();
                    RefreshComPorts();
                    await ScanWifiDevicesAsync();
                    UpdateVersionBadge();
                }
                catch { }
                int rem = 1050 - (int)sw.ElapsedMilliseconds;
                if (rem > 0) await Task.Delay(rem);
                HideStartupSplash();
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
                Text = "Install or update firmware on your display",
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
            btnTabBuild = MakeTabButton("Build & Publish", 168, 1);
            btnTabSerial = MakeTabButton("Serial Monitor", 314, 2);

            tabStrip.Controls.Add(btnTabFlash);
            tabStrip.Controls.Add(btnTabBuild);
            tabStrip.Controls.Add(btnTabSerial);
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

            txtHost = new TextBox
            {
                Location = new Point(142, 12),
                Size = new Size(416, 25),
                Font = new Font("Segoe UI", 9.5f),
                Text = "countdown-9420.local"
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
            cmbSource.SelectedIndex = 0;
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
                Location = new Point(306, 51),
                Size = new Size(182, 22),
                AutoEllipsis = true
            };

            lblVersionBadge = new Label
            {
                Text = "",
                Font = new Font("Segoe UI Semibold", 8f),
                ForeColor = Color.FromArgb(146, 64, 14),
                BackColor = Color.FromArgb(254, 243, 199),
                TextAlign = ContentAlignment.MiddleCenter,
                Location = new Point(494, 48),
                Size = new Size(184, 24),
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
                if (txtLogs != null) txtLogs.Visible = !txtLogs.Visible;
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
            wireCardClick(cardWaveshare, () => SelectBoard("waveshare-43c"));
            wireCardClick(cardAzTouch, () => SelectBoard("aztouch"));
            wireCardClick(cardUsb, () => SelectConnection(true));
            wireCardClick(cardWifi, () => SelectConnection(false));

            BuildDevPanels();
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

            if (!usb && txtHost != null)
            {
                string cur = txtHost.Text.Trim();
                if (string.IsNullOrEmpty(cur))
                    txtHost.Text = (selectedBoard == "waveshare-43c") ? "countdown-9420.local" : "countdown-3811.local";
            }
            UpdateVersionBadge();
        }
        private void SelectBoard(string board)
        {
            selectedBoard = board;
            int seq = ++boardSwitchSeq;
            StyleChoiceCard(cardWaveshare, board == "waveshare-43c");
            StyleChoiceCard(cardAzTouch, board == "aztouch");

            if (!useUsb && txtHost != null)
            {
                string knownHost = (board == "waveshare-43c") ? waveshareHost : aztouchHost;
                if (!string.IsNullOrEmpty(knownHost))
                {
                    txtHost.Text = knownHost;
                }
                else
                {
                    string cur = txtHost.Text.Trim().ToLowerInvariant();
                    if (string.IsNullOrEmpty(cur) || cur == "countdown-9420.local" || cur == "countdown-3811.local")
                        txtHost.Text = (board == "waveshare-43c") ? "countdown-9420.local" : "countdown-3811.local";
                }
            }

            discoveredDeviceHost = (board == "waveshare-43c") ? waveshareHost : aztouchHost;
            discoveredDeviceBoard = board;
            discoveredDeviceVersion = (board == "waveshare-43c") ? waveshareVersion : aztouchVersion;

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
            txtLogs.AppendText(line + Environment.NewLine);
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
            if (panelSerial != null) panelSerial.Visible = (idx == 2);

            Button[] tabs = new Button[] { btnTabFlash, btnTabBuild, btnTabSerial };
            for (int i = 0; i < tabs.Length; i++)
            {
                if (tabs[i] == null) continue;
                bool active = (i == idx);
                tabs[i].ForeColor = active ? Color.FromArgb(2, 132, 199) : Color.FromArgb(100, 116, 139);
                tabs[i].Font = new Font("Segoe UI", 9.5f, active ? FontStyle.Bold : FontStyle.Regular);
            }

            if (idx == 1 && panelBuild != null) panelBuild.BringToFront();
            else if (idx == 2 && panelSerial != null) panelSerial.BringToFront();
            else if (panelFlash != null) panelFlash.BringToFront();

            if (tabStrip != null && tabStrip.Visible) tabStrip.BringToFront();
            if (headerPanel != null) headerPanel.BringToFront();

            UpdateWindowHeight();
        }

        private void UpdateWindowHeight() { int baseTop = isDeveloperMode ? 114 : 74; int drawerY = baseTop + 412; if (isDeveloperMode && txtLogs != null) txtLogs.Visible = true; bool logsOpen = isDeveloperMode || (txtLogs != null && txtLogs.Visible); if (panelLogDrawer != null) { panelLogDrawer.Location = new Point(22, drawerY); panelLogDrawer.Size = new Size(696, logsOpen ? 184 : 36); panelLogDrawer.Visible = true; panelLogDrawer.BringToFront(); } if (btnToggleLogs != null) { btnToggleLogs.Visible = !isDeveloperMode; btnToggleLogs.Location = new Point(0, 0); btnToggleLogs.Text = logsOpen ? "Hide Activity Logs" : "Show Activity Logs"; } if (btnCopyLogs != null) { btnCopyLogs.Location = new Point(isDeveloperMode ? 0 : 156, 0); btnCopyLogs.Visible = logsOpen; } if (btnClearLogs != null) { btnClearLogs.Location = new Point(isDeveloperMode ? 106 : 262, 0); btnClearLogs.Visible = logsOpen; } if (txtLogs != null) { txtLogs.Visible = logsOpen; txtLogs.Location = new Point(0, 36); txtLogs.Size = new Size(692, 144); } int targetH = drawerY + (logsOpen ? 196 : 48); this.ClientSize = new Size(740, targetH); }

                
private void BuildStartupSplash()
        {
            if (pnlSplashOverlay != null) return;
            pnlSplashOverlay = new Panel
            {
                Location = new Point(0, 0),
                Size = new Size(Math.Max(740, this.ClientSize.Width), Math.Max(556, this.ClientSize.Height)),
                BackColor = Color.FromArgb(245, 247, 250),
                Anchor = AnchorStyles.Top | AnchorStyles.Bottom | AnchorStyles.Left | AnchorStyles.Right
            };

            var card = new Panel
            {
                Size = new Size(430, 195),
                BackColor = Color.White
            };
            card.Paint += (ps, pe) =>
            {
                using (var pen = new Pen(Color.FromArgb(215, 222, 232), 1))
                {
                    pe.Graphics.DrawRectangle(pen, 0, 0, card.Width - 1, card.Height - 1);
                }
            };

            var pic = new PictureBox
            {
                Size = new Size(48, 48),
                Location = new Point(191, 20),
                SizeMode = PictureBoxSizeMode.Zoom
            };
            try
            {
                if (this.Icon != null) pic.Image = this.Icon.ToBitmap();
            }
            catch { }

            var lblT = new Label
            {
                Text = "Countdown Device Tool",
                Font = new Font("Segoe UI", 13.5f, FontStyle.Bold),
                ForeColor = Color.FromArgb(24, 32, 44),
                TextAlign = ContentAlignment.MiddleCenter,
                Location = new Point(20, 76),
                Size = new Size(390, 28)
            };

            lblSplashStatus = new Label
            {
                Text = "Scanning USB ports and local network for displays...",
                Font = new Font("Segoe UI", 9.5f, FontStyle.Regular),
                ForeColor = Color.FromArgb(90, 102, 118),
                TextAlign = ContentAlignment.MiddleCenter,
                Location = new Point(20, 108),
                Size = new Size(390, 22)
            };

            pbSplash = new ProgressBar
            {
                Style = ProgressBarStyle.Marquee,
                MarqueeAnimationSpeed = 24,
                Location = new Point(55, 144),
                Size = new Size(320, 14)
            };

            card.Controls.Add(pic);
            card.Controls.Add(lblT);
            card.Controls.Add(lblSplashStatus);
            card.Controls.Add(pbSplash);
            pnlSplashOverlay.Controls.Add(card);

            Action centerCard = () =>
            {
                card.Location = new Point(
                    Math.Max(12, (pnlSplashOverlay.Width - card.Width) / 2),
                    Math.Max(12, (pnlSplashOverlay.Height - card.Height) / 2)
                );
            };
            centerCard();
            pnlSplashOverlay.Resize += (rs, re) => centerCard();

            this.Controls.Add(pnlSplashOverlay);
            pnlSplashOverlay.BringToFront();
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





















