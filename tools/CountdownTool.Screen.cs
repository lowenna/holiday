using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Net;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CountdownTool
{
    public partial class MainForm
    {
        private Panel panelScreen;
        private Panel pnlScreenToolbar;
        private Panel pnlScreenFrame;
        private Button btnTabScreen;
        private ComboBox cmbScreenHost;
        private CheckBox chkScreenAuto;
        private TrackBar trkScreenZoom;
        private Label lblScreenZoom;
        private PictureBox pbLiveScreen;
        private Label lblScreenInfo;
        private Timer tmrScreen;
        private bool screenFetchBusy = false;
        private Point screenDownPt = Point.Empty;
        private int screenZoomPct = 75;
        private int zoomWavesharePct = 75;
        private int zoomAzTouchPct = 140;
        private string activeScreenBoard = "waveshare-43c";

        private string GetZoomPrefsPath()
        {
            string dir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "CountdownTool");
            Directory.CreateDirectory(dir);
            return Path.Combine(dir, "zoom.cfg");
        }

        private void LoadPerDeviceZoomPrefs()
        {
            try
            {
                string path = GetZoomPrefsPath();
                if (!File.Exists(path)) return;
                foreach (string line in File.ReadAllLines(path))
                {
                    var parts = line.Split('=');
                    if (parts.Length != 2) continue;
                    int val;
                    if (!int.TryParse(parts[1].Trim(), out val)) continue;
                    val = Math.Max(50, Math.Min(200, val));
                    if (parts[0].Trim() == "waveshare-43c") zoomWavesharePct = val;
                    else if (parts[0].Trim() == "aztouch") zoomAzTouchPct = val;
                }
            }
            catch { }
        }

        private void SavePerDeviceZoomPrefs()
        {
            try
            {
                string path = GetZoomPrefsPath();
                File.WriteAllText(path, string.Format("waveshare-43c={0}\r\naztouch={1}\r\n", zoomWavesharePct, zoomAzTouchPct));
            }
            catch { }
        }

        private string GetBoardForScreenHost(string host)
        {
            if (!string.IsNullOrEmpty(host))
            {
                foreach (var d in discoveredDevices)
                {
                    if (string.Equals(d.Host, host, StringComparison.OrdinalIgnoreCase) && !string.IsNullOrEmpty(d.Board))
                        return d.Board;
                }
            }
            if (cmbScreenHost != null && cmbScreenHost.Text.StartsWith("[AZ-Touch]", StringComparison.OrdinalIgnoreCase))
                return "aztouch";
            if (pbLiveScreen != null && pbLiveScreen.Image != null)
                return (pbLiveScreen.Image.Width >= 600) ? "waveshare-43c" : "aztouch";
            return selectedBoard;
        }

        private void ApplyZoomForBoard(string board)
        {
            activeScreenBoard = (board == "aztouch") ? "aztouch" : "waveshare-43c";
            screenZoomPct = (activeScreenBoard == "aztouch") ? zoomAzTouchPct : zoomWavesharePct;
            if (trkScreenZoom != null && trkScreenZoom.Value != screenZoomPct)
                trkScreenZoom.Value = screenZoomPct;
            if (lblScreenZoom != null)
                lblScreenZoom.Text = screenZoomPct + "%";
        }

        private void BuildLiveScreenPanel(int contentTop)
        {
            LoadPerDeviceZoomPrefs();
            screenZoomPct = zoomWavesharePct;

            panelScreen = new Panel
            {
                Location = new Point(0, contentTop),
                Size = new Size(740, 412),
                BackColor = Color.FromArgb(248, 250, 252),
                Visible = false
            };

            pnlScreenToolbar = new Panel
            {
                Location = new Point(22, 8),
                Size = new Size(696, 40),
                BackColor = Color.White,
                BorderStyle = BorderStyle.FixedSingle,
                Visible = true
            };

            Label lh = new Label
            {
                Text = "Device:",
                Location = new Point(10, 10),
                Size = new Size(48, 20),
                Font = new Font("Segoe UI", 9f),
                ForeColor = ColText
            };

            cmbScreenHost = new ComboBox
            {
                Location = new Point(60, 8),
                Size = new Size(210, 24),
                Font = new Font("Segoe UI", 9f)
            };
            cmbScreenHost.SelectedIndexChanged += async (s, e) =>
            {
                string host = GetActiveScreenHost();
                ApplyZoomForBoard(GetBoardForScreenHost(host));
                UpdateWindowHeight();
                if (pbLiveScreen != null) pbLiveScreen.Invalidate();
                if (isDeveloperMode && activeTabIndex == 3)
                    await RefreshLiveScreenAsync(true);
            };

            Button bsc = new Button
            {
                Text = "Scan",
                Location = new Point(276, 7),
                Size = new Size(56, 26),
                Font = new Font("Segoe UI", 8.8f),
                BackColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Cursor = Cursors.Hand
            };
            bsc.FlatAppearance.BorderColor = ColBorder;
            bsc.Click += async (s, e) =>
            {
                await ScanWifiDevicesAsync();
                await RefreshLiveScreenAsync(true);
            };

            Button br = new Button
            {
                Text = "Refresh",
                Location = new Point(336, 7),
                Size = new Size(66, 26),
                Font = new Font("Segoe UI", 8.8f),
                BackColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Cursor = Cursors.Hand
            };
            br.FlatAppearance.BorderColor = ColBorder;
            br.Click += async (s, e) => await RefreshLiveScreenAsync(true);

            chkScreenAuto = new CheckBox
            {
                Text = "Auto",
                Location = new Point(408, 10),
                Size = new Size(52, 20),
                Font = new Font("Segoe UI", 8.8f),
                Checked = true,
                Cursor = Cursors.Hand
            };

            trkScreenZoom = new TrackBar
            {
                Location = new Point(462, 6),
                Size = new Size(155, 28),
                Minimum = 50,
                Maximum = 200,
                TickFrequency = 25,
                SmallChange = 5,
                LargeChange = 25,
                Value = screenZoomPct,
                TickStyle = TickStyle.None,
                BackColor = Color.White,
                Cursor = Cursors.Hand
            };
            trkScreenZoom.Scroll += (s, e) =>
            {
                screenZoomPct = trkScreenZoom.Value;
                if (activeScreenBoard == "aztouch") zoomAzTouchPct = screenZoomPct;
                else zoomWavesharePct = screenZoomPct;
                SavePerDeviceZoomPrefs();
                if (lblScreenZoom != null) lblScreenZoom.Text = screenZoomPct + "%";
                UpdateWindowHeight();
                if (pbLiveScreen != null) pbLiveScreen.Invalidate();
            };

            lblScreenZoom = new Label
            {
                Text = screenZoomPct + "%",
                Location = new Point(620, 10),
                Size = new Size(44, 20),
                Font = new Font("Segoe UI Semibold", 8.8f),
                ForeColor = ColAccent,
                Cursor = Cursors.Hand
            };
            lblScreenZoom.Click += (s, e) =>
            {
                int defPct = (activeScreenBoard == "aztouch") ? 140 : 75;
                screenZoomPct = defPct;
                if (activeScreenBoard == "aztouch") zoomAzTouchPct = defPct;
                else zoomWavesharePct = defPct;
                SavePerDeviceZoomPrefs();
                trkScreenZoom.Value = defPct;
                lblScreenZoom.Text = defPct + "%";
                UpdateWindowHeight();
                if (pbLiveScreen != null) pbLiveScreen.Invalidate();
            };

            pnlScreenToolbar.Controls.Add(lh);
            pnlScreenToolbar.Controls.Add(cmbScreenHost);
            pnlScreenToolbar.Controls.Add(bsc);
            pnlScreenToolbar.Controls.Add(br);
            pnlScreenToolbar.Controls.Add(chkScreenAuto);
            pnlScreenToolbar.Controls.Add(trkScreenZoom);
            pnlScreenToolbar.Controls.Add(lblScreenZoom);
            panelScreen.Controls.Add(pnlScreenToolbar);
            pnlScreenToolbar.BringToFront();

            pnlScreenFrame = new Panel
            {
                Location = new Point(22, 56),
                Size = new Size(696, 326),
                BackColor = Color.FromArgb(15, 23, 42)
            };

            pbLiveScreen = new PictureBox
            {
                Location = new Point((696 - 320) / 2, (326 - 240) / 2),
                Size = new Size(320, 240),
                SizeMode = PictureBoxSizeMode.Normal,
                BackColor = Color.Black,
                Cursor = Cursors.Hand
            };
            pbLiveScreen.Paint += (s, e) =>
            {
                if (pbLiveScreen.Image == null) return;
                e.Graphics.InterpolationMode = InterpolationMode.NearestNeighbor;
                e.Graphics.PixelOffsetMode = PixelOffsetMode.Half;
                e.Graphics.DrawImage(pbLiveScreen.Image, new Rectangle(0, 0, pbLiveScreen.Width, pbLiveScreen.Height));
            };

            var ctx = new ContextMenuStrip();
            ctx.Items.Add("Copy Screenshot to Clipboard", null, delegate
            {
                if (pbLiveScreen.Image != null)
                {
                    Clipboard.SetImage(pbLiveScreen.Image);
                    lblScreenInfo.Text = "Copied screenshot to clipboard!";
                }
            });
            pbLiveScreen.ContextMenuStrip = ctx;

            pnlScreenFrame.Controls.Add(pbLiveScreen);
            panelScreen.Controls.Add(pnlScreenFrame);

            lblScreenInfo = new Label
            {
                Text = "Per-device zoom (S3 default 75%, AZ-Touch default 140%; click % to reset) - Click/drag to tap/swipe",
                Location = new Point(22, 388),
                Size = new Size(696, 20),
                Font = new Font("Segoe UI", 8.5f),
                ForeColor = ColMuted
            };
            panelScreen.Controls.Add(lblScreenInfo);
            this.Controls.Add(panelScreen);

            pbLiveScreen.MouseDown += (s, e) =>
            {
                if (e.Button == MouseButtons.Left) screenDownPt = e.Location;
            };
            pbLiveScreen.MouseUp += async (s, e) =>
            {
                if (e.Button != MouseButtons.Left || pbLiveScreen.Image == null) return;
                int w = pbLiveScreen.Image.Width;
                int h = pbLiveScreen.Image.Height;
                int dispW = Math.Max(1, pbLiveScreen.Width);
                int dispH = Math.Max(1, pbLiveScreen.Height);
                int x1 = Math.Max(0, Math.Min(w - 1, (screenDownPt.X * w) / dispW));
                int y1 = Math.Max(0, Math.Min(h - 1, (screenDownPt.Y * h) / dispH));
                int x2 = Math.Max(0, Math.Min(w - 1, (e.X * w) / dispW));
                int y2 = Math.Max(0, Math.Min(h - 1, (e.Y * h) / dispH));
                await SendLiveScreenTouchAsync(x1, y1, x2, y2);
            };

            tmrScreen = new Timer { Interval = 1500 };
            tmrScreen.Tick += async (s, e) =>
            {
                if (isDeveloperMode && activeTabIndex == 3 && chkScreenAuto.Checked)
                    await RefreshLiveScreenAsync(false);
            };
            tmrScreen.Start();
            this.FormClosing += (s, e) =>
            {
                if (tmrScreen != null) { tmrScreen.Stop(); tmrScreen.Dispose(); }
            };
        }

        private string GetActiveScreenHost()
        {
            if (cmbScreenHost != null && !string.IsNullOrWhiteSpace(cmbScreenHost.Text))
                return ExtractCleanHost(cmbScreenHost.Text);
            if (!string.IsNullOrWhiteSpace(discoveredDeviceHost))
                return discoveredDeviceHost;
            if (txtHost != null && !string.IsNullOrWhiteSpace(txtHost.Text))
                return ExtractCleanHost(txtHost.Text);
            return "";
        }

        private void SyncLiveScreenDevices()
        {
            if (cmbScreenHost == null) return;
            string cur = ExtractCleanHost(cmbScreenHost.Text);
            cmbScreenHost.Items.Clear();
            foreach (var d in discoveredDevices)
            {
                string lbl = d.DisplayTag + " " + d.Host + (string.IsNullOrEmpty(d.Hostname) ? "" : " (" + d.Hostname + ")");
                cmbScreenHost.Items.Add(lbl);
            }
            if (cmbScreenHost.Items.Count > 0)
            {
                int idx = 0;
                if (!string.IsNullOrEmpty(cur))
                {
                    for (int i = 0; i < discoveredDevices.Count; i++)
                    {
                        if (string.Equals(discoveredDevices[i].Host, cur, StringComparison.OrdinalIgnoreCase))
                        {
                            idx = i;
                            break;
                        }
                    }
                }
                cmbScreenHost.SelectedIndex = idx;
                ApplyZoomForBoard(discoveredDevices[idx].Board);
            }
        }

        private async Task RefreshLiveScreenAsync(bool logErr)
        {
            if (screenFetchBusy) return;
            string host = GetActiveScreenHost();
            if (string.IsNullOrWhiteSpace(host))
            {
                lblScreenInfo.Text = "No device discovered yet. Click Scan.";
                return;
            }
            screenFetchBusy = true;
            try
            {
                string url = "http://" + host + "/screen.bmp?t=" + DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();
                byte[] b = await Task.Run(() =>
                {
                    using (var wc = new WebClient())
                        return wc.DownloadData(url);
                });
                using (var ms = new MemoryStream(b))
                using (Image img = Image.FromStream(ms))
                {
                    Bitmap cp = new Bitmap(img);
                    string detectedBoard = (cp.Width >= 600) ? "waveshare-43c" : "aztouch";
                    bool boardChanged = (detectedBoard != activeScreenBoard);
                    if (boardChanged) ApplyZoomForBoard(detectedBoard);

                    int prevW = (pbLiveScreen.Image != null) ? pbLiveScreen.Image.Width : 0;
                    int prevH = (pbLiveScreen.Image != null) ? pbLiveScreen.Image.Height : 0;
                    Image old = pbLiveScreen.Image;
                    pbLiveScreen.Image = cp;
                    if (old != null) old.Dispose();
                    if (boardChanged || prevW != cp.Width || prevH != cp.Height) UpdateWindowHeight();
                    else pbLiveScreen.Invalidate();
                    lblScreenInfo.Text = string.Format("Live: {0} ({1}x{2} @ {3}%)", host, cp.Width, cp.Height, screenZoomPct);
                }
            }
            catch (Exception ex)
            {
                if (logErr) AppendLog("[SCREEN] " + host + ": " + ex.Message);
                lblScreenInfo.Text = "Waiting for " + host + "...";
            }
            finally
            {
                screenFetchBusy = false;
            }
        }

        private async Task SendLiveScreenTouchAsync(int x1, int y1, int x2, int y2)
        {
            string host = GetActiveScreenHost();
            bool sw = (Math.Abs(x2 - x1) > 18 || Math.Abs(y2 - y1) > 18);
            string url = sw
                ? string.Format("http://{0}/tap?x1={1}&y1={2}&x2={3}&y2={4}", host, x1, y1, x2, y2)
                : string.Format("http://{0}/tap?x={1}&y={2}", host, x2, y2);
            try
            {
                await Task.Run(() =>
                {
                    using (var wc = new WebClient())
                        wc.DownloadString(url);
                });
                await Task.Delay(250);
                await RefreshLiveScreenAsync(false);
            }
            catch (Exception ex)
            {
                AppendLog("[SCREEN] Touch error: " + ex.Message);
            }
        }
    }
}