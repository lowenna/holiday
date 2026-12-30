using System;
using System.Drawing;
using System.IO;
using System.Windows.Forms;

namespace CountdownTool
{
    public partial class MainForm
    {
        private Button btnScanOrRefresh { get { return btnTargetAction; } }
        private Label lblFirmwareMeta { get { return lblFirmwareFile; } }

        private void BuildDevPanels()
        {
            // ---- TAB 2: BUILD & PUBLISH ----
            panelBuild = new Panel
            {
                Location = new Point(24, 114),
                Size = new Size(732, 360),
                BackColor = Color.FromArgb(245, 247, 250),
                Visible = false
            };

            Panel cardBuild = new Panel
            {
                Location = new Point(0, 8),
                Size = new Size(732, 132),
                BackColor = Color.White,
                BorderStyle = BorderStyle.FixedSingle
            };
            cardBuild.Controls.Add(new Label
            {
                Text = "Compile Firmware Locally (PlatformIO)",
                Font = new Font("Segoe UI Semibold", 10.5f),
                ForeColor = Color.FromArgb(24, 28, 36),
                Location = new Point(16, 14),
                AutoSize = true
            });
            cardBuild.Controls.Add(new Label
            {
                Text = "Builds firmware binaries into firmware\\ with a unified FW_VERSION timestamp.",
                Font = new Font("Segoe UI", 8.75f),
                ForeColor = Color.FromArgb(100, 110, 125),
                Location = new Point(16, 36),
                AutoSize = true
            });
            cardBuild.Controls.Add(new Label
            {
                Text = "Build Target:",
                Font = new Font("Segoe UI", 9f),
                ForeColor = Color.FromArgb(60, 70, 85),
                Location = new Point(16, 76),
                AutoSize = true
            });

            cmbBuildTarget = new ComboBox
            {
                Location = new Point(108, 72),
                Size = new Size(340, 28),
                DropDownStyle = ComboBoxStyle.DropDownList,
                Font = new Font("Segoe UI", 9.5f)
            };
            cmbBuildTarget.Items.AddRange(new object[]
            {
                "Both Targets (Waveshare 4.3C + AZ-Touch MOD)",
                "Waveshare 4.3C (waveshare-43c-usb)",
                "AZ-Touch MOD (az-delivery-devkit-v4-com3)"
            });
            cmbBuildTarget.SelectedIndex = 0;
            cardBuild.Controls.Add(cmbBuildTarget);

            btnBuildOnly = new Button
            {
                Text = "Build Firmware",
                Location = new Point(468, 69),
                Size = new Size(244, 34),
                BackColor = Color.FromArgb(0, 103, 192),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI Semibold", 9.5f),
                Cursor = Cursors.Hand
            };
            btnBuildOnly.FlatAppearance.BorderSize = 0;
            btnBuildOnly.Click += async (s, e) => { await RunBuildAsync((cmbBuildTarget.SelectedIndex == 1 ? "ws" : (cmbBuildTarget.SelectedIndex == 2 ? "az" : "both"))); };
            cardBuild.Controls.Add(btnBuildOnly);
            panelBuild.Controls.Add(cardBuild);

            Panel cardPublish = new Panel
            {
                Location = new Point(0, 156),
                Size = new Size(732, 184),
                BackColor = Color.White,
                BorderStyle = BorderStyle.FixedSingle
            };
            cardPublish.Controls.Add(new Label
            {
                Text = "Publish Release to GitHub",
                Font = new Font("Segoe UI Semibold", 10.5f),
                ForeColor = Color.FromArgb(24, 28, 36),
                Location = new Point(16, 14),
                AutoSize = true
            });
            cardPublish.Controls.Add(new Label
            {
                Text = "Builds both boards, updates version.json & ai_context.txt, commits, and pushes to origin.",
                Font = new Font("Segoe UI", 8.75f),
                ForeColor = Color.FromArgb(100, 110, 125),
                Location = new Point(16, 36),
                AutoSize = true
            });
            cardPublish.Controls.Add(new Label
            {
                Text = "Commit Note:",
                Font = new Font("Segoe UI", 9f),
                ForeColor = Color.FromArgb(60, 70, 85),
                Location = new Point(16, 76),
                AutoSize = true
            });

            txtCommitNote = new TextBox
            {
                Location = new Point(108, 73),
                Size = new Size(604, 26),
                Font = new Font("Segoe UI", 9.5f)
            };
            cardPublish.Controls.Add(txtCommitNote);

            btnPublish = new Button
            {
                Text = "Build && Publish to GitHub",
                Location = new Point(468, 122),
                Size = new Size(244, 36),
                BackColor = Color.FromArgb(16, 124, 65),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI Semibold", 9.5f),
                Cursor = Cursors.Hand
            };
            btnPublish.FlatAppearance.BorderSize = 0;
            btnPublish.Click += async (s, e) => { await RunPublishAsync(); };
            cardPublish.Controls.Add(btnPublish);
            panelBuild.Controls.Add(cardPublish);

            this.Controls.Add(panelBuild);

            // ---- TAB 3: SERIAL MONITOR ----
            panelSerial = new Panel
            {
                Location = new Point(24, 114),
                Size = new Size(732, 360),
                BackColor = Color.FromArgb(245, 247, 250),
                Visible = false
            };

            Panel serialTop = new Panel
            {
                Location = new Point(0, 8),
                Size = new Size(732, 48),
                BackColor = Color.White,
                BorderStyle = BorderStyle.FixedSingle
            };
            serialTop.Controls.Add(new Label
            {
                Text = "COM Port:",
                Font = new Font("Segoe UI", 9f),
                ForeColor = Color.FromArgb(60, 70, 85),
                Location = new Point(12, 14),
                AutoSize = true
            });

            cmbSerialPort = new ComboBox
            {
                Location = new Point(84, 10),
                Size = new Size(260, 28),
                DropDownStyle = ComboBoxStyle.DropDownList,
                Font = new Font("Segoe UI", 9f)
            };
            serialTop.Controls.Add(cmbSerialPort);

            btnSerialConnect = new Button
            {
                Text = "Connect (115200)",
                Location = new Point(356, 9),
                Size = new Size(140, 28),
                BackColor = Color.FromArgb(0, 103, 192),
                ForeColor = Color.White,
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI Semibold", 9f),
                Cursor = Cursors.Hand
            };
            btnSerialConnect.FlatAppearance.BorderSize = 0;
            btnSerialConnect.Click += (s, e) => { var sm = this.GetType().GetMethod("ToggleSerialConnection", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Public) ?? this.GetType().GetMethod("ToggleSerial", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Public);
                if (sm != null) sm.Invoke(this, null); };
            serialTop.Controls.Add(btnSerialConnect);

            btnSerialCopy = new Button
            {
                Text = "Copy Output",
                Location = new Point(512, 9),
                Size = new Size(104, 28),
                BackColor = Color.White,
                ForeColor = Color.FromArgb(30, 35, 45),
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI", 9f),
                Cursor = Cursors.Hand
            };
            btnSerialCopy.FlatAppearance.BorderColor = Color.FromArgb(205, 212, 222);
            btnSerialCopy.Click += (s, e) =>
            {
                if (!string.IsNullOrEmpty(txtSerial.Text))
                    Clipboard.SetText(txtSerial.Text);
            };
            serialTop.Controls.Add(btnSerialCopy);

            btnSerialClear = new Button
            {
                Text = "Clear",
                Location = new Point(624, 9),
                Size = new Size(92, 28),
                BackColor = Color.White,
                ForeColor = Color.FromArgb(30, 35, 45),
                FlatStyle = FlatStyle.Flat,
                Font = new Font("Segoe UI", 9f),
                Cursor = Cursors.Hand
            };
            btnSerialClear.FlatAppearance.BorderColor = Color.FromArgb(205, 212, 222);
            btnSerialClear.Click += (s, e) => { txtSerial.Clear(); };
            serialTop.Controls.Add(btnSerialClear);
            panelSerial.Controls.Add(serialTop);

            txtSerial = new TextBox
            {
                Location = new Point(0, 64),
                Size = new Size(732, 280),
                Multiline = true,
                ReadOnly = true,
                ScrollBars = ScrollBars.Vertical,
                BackColor = Color.FromArgb(20, 24, 30),
                ForeColor = Color.FromArgb(220, 232, 245),
                Font = new Font("Consolas", 9.25f),
                BorderStyle = BorderStyle.FixedSingle
            };
            panelSerial.Controls.Add(txtSerial);

            this.Controls.Add(panelSerial);
        }

        private void UpdateVersionBadge()
        {
            if (lblVersionBadge != null)
            {
                if (!string.IsNullOrEmpty(discoveredDeviceVersion) && !string.IsNullOrEmpty(availableFirmwareVersion))
                {
                    if (string.Equals(discoveredDeviceVersion.Trim(), availableFirmwareVersion.Trim(), StringComparison.OrdinalIgnoreCase))
                    {
                        lblVersionBadge.Text = "UP TO DATE" + discoveredDeviceVersion + ")";
                        lblVersionBadge.BackColor = Color.FromArgb(220, 252, 231);
                        lblVersionBadge.ForeColor = Color.FromArgb(22, 101, 52);
                        lblVersionBadge.Visible = true;
                    }
                    else
                    {
                        lblVersionBadge.Text = "UPDATE AVAILABLE" + discoveredDeviceVersion + " -> " + availableFirmwareVersion;
                        lblVersionBadge.BackColor = Color.FromArgb(254, 243, 199);
                        lblVersionBadge.ForeColor = Color.FromArgb(146, 64, 14);
                        lblVersionBadge.Visible = true;
                    }
                }
                else if (!string.IsNullOrEmpty(discoveredDeviceVersion))
                {
                    lblVersionBadge.Text = "INSTALLED: " + discoveredDeviceVersion;
                    lblVersionBadge.BackColor = Color.FromArgb(224, 242, 254);
                    lblVersionBadge.ForeColor = Color.FromArgb(7, 89, 133);
                    lblVersionBadge.Visible = true;
                }
                else
                {
                    lblVersionBadge.Visible = false;
                }
            }
        }

        private async System.Threading.Tasks.Task<int> RunExternalProcessAsync(string exe, string args, string workDir, Action<string> onLine)
        {
            return await System.Threading.Tasks.Task.Run(() =>
            {
                var psi = new System.Diagnostics.ProcessStartInfo
                {
                    FileName = exe,
                    Arguments = args,
                    WorkingDirectory = workDir,
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    CreateNoWindow = true
                };
                using (var p = System.Diagnostics.Process.Start(psi))
                {
                    p.OutputDataReceived += (s, e) => { if (e.Data != null && onLine != null) onLine(e.Data); };
                    p.ErrorDataReceived += (s, e) => { if (e.Data != null && onLine != null) onLine(e.Data); };
                    p.BeginOutputReadLine();
                    p.BeginErrorReadLine();
                    p.WaitForExit();
                    return p.ExitCode;
                }
            });
        }
    }
}







