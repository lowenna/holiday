using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Ports;
using System.Management;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace CountdownTool
{
    public partial class MainForm
    {
        private class ProbedDevice
        {
            public string Host;
            public string Board;
            public string Version;
            public string DeviceId;
            public string Hostname;
            public bool IsHeadless;
            public string DisplayTag
            {
                get
                {
                    if (Board == "waveshare-43c") return IsHeadless ? "[Headless S3]" : "[Waveshare 4.3C]";
                    return "[AZ-Touch]";
                }
            }
            public override string ToString()
            {
                string meta = "";
                if (!string.IsNullOrEmpty(Hostname) && !string.Equals(Hostname, Host, StringComparison.OrdinalIgnoreCase))
                    meta = Hostname;
                if (!string.IsNullOrEmpty(Version))
                    meta = string.IsNullOrEmpty(meta) ? Version : (meta + " - " + Version);
                string tagPrefix = (Board == "waveshare-43c" && IsHeadless) ? "Headless S3 - " : "";
                string fullMeta = tagPrefix + meta;
                return string.IsNullOrEmpty(fullMeta) ? Host : (Host + " (" + fullMeta + ")");
            }
        }

        private string ExtractCleanHost(string raw)
        {
            string s = (raw ?? "").Trim();
            if (s.StartsWith("["))
            {
                int rb = s.IndexOf(']');
                if (rb > 0) s = s.Substring(rb + 1).Trim();
            }
            int sp = s.IndexOf(' ');
            if (sp > 0) s = s.Substring(0, sp).Trim();
            return s;
        }

        private void UpsertDiscoveredDevice(ProbedDevice dev)
        {
            if (dev == null || string.IsNullOrEmpty(dev.Host)) return;
            for (int i = 0; i < discoveredDevices.Count; i++)
            {
                bool sameId = !string.IsNullOrEmpty(dev.DeviceId) &&
                              string.Equals(discoveredDevices[i].DeviceId, dev.DeviceId, StringComparison.OrdinalIgnoreCase);
                bool sameHost = string.Equals(discoveredDevices[i].Host, dev.Host, StringComparison.OrdinalIgnoreCase);
                if (sameId || sameHost)
                {
                    discoveredDevices[i] = dev;
                    return;
                }
            }
            discoveredDevices.Add(dev);
        }

        private void SyncHostDropdownForBoard(string board, string preferHost)
        {
            var matching = discoveredDevices.Where(d => d.Board == board).ToList();
            if (txtHost != null)
            {
                string typed = ExtractCleanHost(txtHost.Text);
                txtHost.Items.Clear();
                foreach (var d in matching) txtHost.Items.Add(d);

                if (matching.Count > 0)
                {
                    int idx = 0;
                    if (!string.IsNullOrEmpty(preferHost))
                    {
                        int foundIdx = matching.FindIndex(d => string.Equals(d.Host, preferHost, StringComparison.OrdinalIgnoreCase));
                        if (foundIdx >= 0) idx = foundIdx;
                    }
                    txtHost.SelectedIndex = idx;
                    var sel = matching[idx];
                    discoveredDeviceHost = sel.Host;
                    discoveredDeviceBoard = sel.Board;
                    discoveredDeviceVersion = sel.Version;
                    UpdateVersionComparisonPill();
                    return;
                }

                if (!string.IsNullOrEmpty(preferHost)) txtHost.Text = preferHost;
                else if (discoveredDevices.Any(d => string.Equals(d.Host, typed, StringComparison.OrdinalIgnoreCase))) txtHost.Text = "";
            }

            discoveredDeviceHost = (board == "waveshare-43c") ? waveshareHost : aztouchHost;
            discoveredDeviceBoard = board;
            discoveredDeviceVersion = (board == "waveshare-43c") ? waveshareVersion : aztouchVersion;
            UpdateVersionComparisonPill();
        }

        private async Task AutoScanOnStartupAsync()
        {
            await Task.Delay(250);
            RefreshComPorts();
            await RefreshAvailableVersionAsync();

            lblFlashStatus.Text = "Scanning local network for Countdown devices...";
            var found = await ProbeLanDevicesAsync();
            discoveredDevices.Clear();
            foreach (var d in found)
            {
                UpsertDiscoveredDevice(d);
                if (d.Board == "waveshare-43c") { waveshareHost = d.Host; waveshareVersion = d.Version; }
                else if (d.Board == "aztouch") { aztouchHost = d.Host; aztouchVersion = d.Version; }
            }
            SyncLiveScreenDevices();
            if (found.Count > 0)
            {
                var preferred = found.FirstOrDefault(d => d.Board == selectedBoard) ?? found[0];
                SelectBoard(preferred.Board);
                SelectConnection(false);
                SyncHostDropdownForBoard(preferred.Board, preferred.Host);
                lblFlashStatus.Text = string.Format("Found {0} at {1} ({2}). Ready.",
                    preferred.Board == "waveshare-43c" ? "Waveshare 4.3C" : "AZ-Touch MOD",
                    preferred.Host,
                    string.IsNullOrEmpty(preferred.Version) ? "unknown version" : preferred.Version);
            }
            else if (cmbComPort != null && cmbComPort.Items.Count > 0)
            {
                SelectConnection(true);
                lblFlashStatus.Text = "No Wi-Fi device found; selected USB COM port.";
            }
            else
            {
                lblFlashStatus.Text = "Ready. Connect a device via USB or enter its Wi-Fi IP/hostname.";
            }
        }

                private async Task ScanWifiDevicesAsync()
        {
            lblFlashStatus.Text = "Scanning local network for Countdown devices...";
            var found = await ProbeLanDevicesAsync();
            discoveredDevices.Clear();
            waveshareHost = ""; waveshareVersion = "";
            aztouchHost = ""; aztouchVersion = "";

            foreach (var d in found)
            {
                UpsertDiscoveredDevice(d);
                if (d.Board == "waveshare-43c") { waveshareHost = d.Host; waveshareVersion = d.Version; }
                else if (d.Board == "aztouch") { aztouchHost = d.Host; aztouchVersion = d.Version; }
            }

            SyncLiveScreenDevices();
            if (found.Count > 0)
            {
                var preferred = found.FirstOrDefault(d => d.Board == selectedBoard) ?? found[0];
                SelectConnection(false);
                SelectBoard(preferred.Board);
                SyncHostDropdownForBoard(preferred.Board, preferred.Host);

                if (cmbScreenHost != null)
                {
                    cmbScreenHost.Items.Clear();
                    foreach (var d in found)
                    {
                        if (!cmbScreenHost.Items.Contains(d.Host)) cmbScreenHost.Items.Add(d.Host);
                    }
                    cmbScreenHost.Text = preferred.Host;
                }

                var summary = string.Join(" | ", found.Select(d =>
                    (d.Board == "waveshare-43c" ? "Waveshare" : "AZ-Touch") + ": " + d.Host +
                    (string.IsNullOrEmpty(d.Version) ? "" : " (" + d.Version + ")")));
                lblFlashStatus.Text = "Found " + summary;
            }
            else
            {
                lblFlashStatus.Text = "No Wi-Fi device found. For a brand-new display, join its Countdown-Setup Wi-Fi first.";
                UpdateVersionComparisonPill();
            }
        }

        private bool lanScanInProgress = false;

        private async Task<List<ProbedDevice>> ProbeLanDevicesAsync()
        {
            var results = new List<ProbedDevice>();
            if (lanScanInProgress) return results;
            lanScanInProgress = true;
            try
            {
                var seenIds = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                var seenHosts = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

                Action<ProbedDevice> addHit = hit =>
                {
                    if (hit == null) return;
                    if (!seenHosts.Add(hit.Host)) return;
                    string idKey = !string.IsNullOrEmpty(hit.DeviceId) ? hit.DeviceId : (hit.Board + "@" + hit.Host);
                    if (!seenIds.Add(idKey)) return;
                    results.Add(hit);
                    string kindLbl = (hit.Board == "waveshare-43c") ? (hit.IsHeadless ? "headless-s3" : "waveshare-43c") : hit.Board;
                    AppendLog("[SCAN] Found " + kindLbl + " at " + hit.Host + (string.IsNullOrEmpty(hit.Version) ? "" : " (" + hit.Version + ")"));
                };

                // Phase 1: mDNS discovery + current textbox host
                var mdnsCandidates = new List<string>();
                string cur = (txtHost != null ? (txtHost.Text ?? "").Trim() : "");
                if (!string.IsNullOrEmpty(cur)) mdnsCandidates.Add(cur);

                var discoveredMdns = await QueryMdnsHttpHostsAsync(500).ConfigureAwait(false);
                foreach (var h in discoveredMdns)
                {
                    if (!mdnsCandidates.Contains(h, StringComparer.OrdinalIgnoreCase))
                        mdnsCandidates.Add(h);
                }

                if (mdnsCandidates.Count > 0)
                {
                    var mdnsTasks = mdnsCandidates.Select(h => ProbeSingleHostAsync(h, 1500, false)).ToArray();
                    var mdnsHits = await Task.WhenAll(mdnsTasks).ConfigureAwait(false);
                    foreach (var hit in mdnsHits) addHit(hit);
                }

                // Phase 2: Fast parallel /24 subnet sweep (all active LAN hosts including S3 in ~2 seconds)
                var subnets = GetLocalIpv4Prefixes();
                AppendLog("[SCAN] Sweeping subnets: " + (subnets.Count > 0 ? string.Join(", ", subnets.Select(s => s + "0/24")) : "none"));

                var allIps = new List<string>();
                foreach (var prefix in subnets)
                {
                    try
                    {
                        using (var ping = new Ping())
                        {
                            await ping.SendPingAsync(prefix + "255", 120).ConfigureAwait(false);
                        }
                    }
                    catch { }
                    for (int i = 1; i <= 254; i++) allIps.Add(prefix + i);
                }

                using (var sem = new SemaphoreSlim(36))
                {
                    var ipTasks = allIps.Select(async ip =>
                    {
                        await sem.WaitAsync().ConfigureAwait(false);
                        try
                        {
                            return await ProbeSingleHostAsync(ip, 650, false).ConfigureAwait(false);
                        }
                        finally
                        {
                            sem.Release();
                        }
                    }).ToArray();

                    var ipHits = await Task.WhenAll(ipTasks).ConfigureAwait(false);
                    foreach (var hit in ipHits) addHit(hit);
                }

                AppendLog("[SCAN] Complete (" + results.Count + " device(s) found).");
                return results;
            }
            finally
            {
                lanScanInProgress = false;
            }
        }

        private async Task<List<string>> QueryMdnsHttpHostsAsync(int listenMs)
        {
            var hosts = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                // Standard DNS-SD PTR query for _http._tcp.local
                byte[] query = new byte[] {
                    0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                    0x05, (byte)'_', (byte)'h', (byte)'t', (byte)'t', (byte)'p',
                    0x04, (byte)'_', (byte)'t', (byte)'c', (byte)'p',
                    0x05, (byte)'l', (byte)'o', (byte)'c', (byte)'a', (byte)'l',
                    0x00, 0x00, 0x0C, 0x00, 0x01
                };
                var mcastEp = new IPEndPoint(IPAddress.Parse("224.0.0.251"), 5353);
                using (var udp = new UdpClient())
                {
                    udp.Client.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.ReuseAddress, true);
                    udp.Client.Bind(new IPEndPoint(IPAddress.Any, 0));
                    await udp.SendAsync(query, query.Length, mcastEp);

                    var deadline = DateTime.UtcNow.AddMilliseconds(listenMs);
                    while (DateTime.UtcNow < deadline)
                    {
                        int rem = Math.Max(10, (int)(deadline - DateTime.UtcNow).TotalMilliseconds);
                        var recvTask = udp.ReceiveAsync();
                        if (await Task.WhenAny(recvTask, Task.Delay(rem)) != recvTask) break;
                        byte[] buf = recvTask.Result.Buffer;
                        string ascii = Encoding.ASCII.GetString(buf);
                        foreach (Match m in Regex.Matches(ascii, @"countdown-[0-9a-fA-F]{4}"))
                        {
                            hosts.Add(m.Value.ToLowerInvariant() + ".local");
                        }
                    }
                }
            }
            catch { }

            // Also inspect Windows local DNS/mDNS resolver cache for any countdown-xxxx.local names
            try
            {
                var psi = new ProcessStartInfo
                {
                    FileName = "ipconfig",
                    Arguments = "/displaydns",
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    CreateNoWindow = true
                };
                using (var p = Process.Start(psi))
                {
                    string dnsOut = p.StandardOutput.ReadToEnd();
                    p.WaitForExit(1000);
                    foreach (Match m in Regex.Matches(dnsOut, @"countdown-[0-9a-fA-F]{4}\.local", RegexOptions.IgnoreCase))
                    {
                        hosts.Add(m.Value.ToLowerInvariant());
                    }
                }
            }
            catch { }

            return hosts.ToList();
        }

        private List<string> GetActiveArpIps(List<string> prefixes)
        {
            var ips = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            if (prefixes == null || prefixes.Count == 0) return ips.ToList();
            try
            {
                var psi = new ProcessStartInfo
                {
                    FileName = "arp",
                    Arguments = "-a",
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    CreateNoWindow = true
                };
                using (var p = Process.Start(psi))
                {
                    string output = p.StandardOutput.ReadToEnd();
                    p.WaitForExit(1500);
                    foreach (string rawLine in output.Split(new[] { '\r', '\n' }, StringSplitOptions.RemoveEmptyEntries))
                    {
                        if (rawLine.Contains("00-00-00-00-00-00") || rawLine.IndexOf("invalid", StringComparison.OrdinalIgnoreCase) >= 0) continue;
                        var m = Regex.Match(rawLine, @"^\s*(\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3})\s+([0-9a-fA-F]{2}(?:-[0-9a-fA-F]{2}){5})\s+");
                        if (!m.Success) continue;
                        string ip = m.Groups[1].Value;
                        if (ip.EndsWith(".0") || ip.EndsWith(".255")) continue;
                        foreach (var pref in prefixes)
                        {
                            if (ip.StartsWith(pref, StringComparison.Ordinal))
                            {
                                ips.Add(ip);
                                break;
                            }
                        }
                    }
                }
            }
            catch { }
            return ips.ToList();
        }

        private List<string> GetLocalIpv4Prefixes()
        {
            var prefixes = new HashSet<string>();
            try
            {
                foreach (var ni in NetworkInterface.GetAllNetworkInterfaces())
                {
                    if (ni.OperationalStatus != OperationalStatus.Up) continue;
                    if (ni.NetworkInterfaceType == NetworkInterfaceType.Loopback || ni.NetworkInterfaceType == NetworkInterfaceType.Tunnel) continue;
                    string desc = (ni.Name + " " + ni.Description).ToLowerInvariant();
                    if (desc.Contains("wsl") || desc.Contains("hyper-v") || desc.Contains("vethernet") || desc.Contains("docker") || desc.Contains("vmware") || desc.Contains("virtualbox")) continue;
                    var props = ni.GetIPProperties();
                    foreach (var ua in props.UnicastAddresses)
                    {
                        if (ua.Address.AddressFamily != AddressFamily.InterNetwork) continue;
                        var bytes = ua.Address.GetAddressBytes();
                        if (bytes[0] == 169 && bytes[1] == 254) continue;
                        prefixes.Add(bytes[0] + "." + bytes[1] + "." + bytes[2] + ".");
                    }
                }
            }
            catch { }
            return prefixes.ToList();
        }

        private async Task<bool> IsTcpPortOpenAsync(string host, int port, int timeoutMs)
        {
            try
            {
                using (var client = new TcpClient())
                {
                    var connectTask = client.ConnectAsync(host, port);
                    var done = await Task.WhenAny(connectTask, Task.Delay(timeoutMs));
                    return done == connectTask && client.Connected;
                }
            }
            catch { return false; }
        }

                private static readonly HttpClient sProbeHttp = new HttpClient(new HttpClientHandler
        {
            UseProxy = false,
            AllowAutoRedirect = false,
            AutomaticDecompression = DecompressionMethods.None
        })
        {
            Timeout = Timeout.InfiniteTimeSpan
        };

private async Task<ProbedDevice> ProbeSingleHostAsync(string host, int timeoutMs, bool logPort80Diag = false)
        {
            try
            {
                // 1. Fast TCP port 80 reachability check first (prevents hanging on sleeping/firewalled LAN devices)
                if (!await IsTcpPortOpenAsync(host, 80, Math.Min(timeoutMs, 650)).ConfigureAwait(false))
                    return null;

                // 2. Fetch /sysinfo over standard HTTP/1.1 with hard CancellationToken timeout
                using (var cts = new CancellationTokenSource(Math.Max(timeoutMs, 2500)))
                using (var req = new HttpRequestMessage(HttpMethod.Get, "http://" + host + "/sysinfo"))
                {
                    req.Headers.ConnectionClose = true;
                    using (var resp = await sProbeHttp.SendAsync(req, HttpCompletionOption.ResponseContentRead, cts.Token).ConfigureAwait(false))
                    {
                        string json = await resp.Content.ReadAsStringAsync().ConfigureAwait(false);
                        var mBoard = Regex.Match(json, "\"board\"\\s*:\\s*\"([^\"]+)\"");
                        if (!mBoard.Success)
                        {
                            if (logPort80Diag)
                                AppendLog("[SCAN-DIAG] " + host + " HTTP " + (int)resp.StatusCode + " (not Countdown)");
                            return null;
                        }
                        string board = mBoard.Groups[1].Value;
                        string ver = "";
                        var mVer = Regex.Match(json, "\"(?:fw|fw_version|fwVersion|version)\"\\s*:\\s*\"([^\"]+)\"");
                        if (mVer.Success) ver = mVer.Groups[1].Value;
                        string devId = "";
                        string hostName = "";
                        var mHost = Regex.Match(json, "\"hostname\"\\s*:\\s*\"([^\"]+)\"");
                        if (mHost.Success) hostName = mHost.Groups[1].Value;

                        var mMac = Regex.Match(json, "\"mac\"\\s*:\\s*\"([^\"]+)\"");
                        if (mMac.Success) devId = mMac.Groups[1].Value;
                        else if (!string.IsNullOrEmpty(hostName)) devId = hostName;

                        bool isHeadless = Regex.IsMatch(json, "\"headless\"\\s*:\\s*true", RegexOptions.IgnoreCase);
                        return new ProbedDevice { Host = host, Board = board, Version = ver, DeviceId = devId, Hostname = hostName, IsHeadless = isHeadless };
                    }
                }
            }
            catch (Exception ex)
            {
                if (logPort80Diag)
                    AppendLog("[SCAN-DIAG] " + host + " error: " + ex.Message);
                return null;
            }
        }

                private async Task RefreshAvailableVersionAsync()
        {
            try
            {
                string json = null;
                bool useLocal = (cmbSource != null && cmbSource.SelectedIndex == 0);
                string localVerPath = Path.Combine(workspaceRoot, "firmware", "version.json");
                if (useLocal && File.Exists(localVerPath))
                {
                    json = File.ReadAllText(localVerPath, Encoding.UTF8);
                }
                else
                {
                    using (var wc = new WebClient())
                    {
                        wc.Headers.Add("User-Agent", "CountdownTool");
                        json = await wc.DownloadStringTaskAsync(new Uri(GITHUB_RAW_BASE + "/version.json?t=" + DateTimeOffset.UtcNow.ToUnixTimeSeconds()));
                    }
                }

                if (!string.IsNullOrEmpty(json))
                {
                    string key = selectedBoard == "aztouch" ? "aztouch" : "waveshare-43c";
                    var mBlock = Regex.Match(json, "\"" + Regex.Escape(key) + "\"\\s*:\\s*\\{([^}]*)\\}");
                    if (mBlock.Success)
                    {
                        var mVer = Regex.Match(mBlock.Groups[1].Value, "\"(?:version|fw|fwVersion)\"\\s*:\\s*\"([^\"]+)\"");
                        if (mVer.Success) availableFirmwareVersion = mVer.Groups[1].Value.Trim();
                    }
                    if (string.IsNullOrEmpty(availableFirmwareVersion))
                    {
                        var mAny = Regex.Match(json, "\"(?:version|fw|fwVersion)\"\\s*:\\s*\"([^\"]+)\"");
                        if (mAny.Success) availableFirmwareVersion = mAny.Groups[1].Value.Trim();
                    }
                }
            }
            catch { }
            
        }

        private string ExtractVersionFromBinary(string path)
        {
            try
            {
                byte[] data = File.ReadAllBytes(path);
                string ascii = Encoding.ASCII.GetString(data);
                var m = Regex.Match(ascii, @"v20\d{2}\.\d{2}\.\d{2}\.\d{4}");
                if (m.Success) return m.Value;
            }
            catch { }
            return "";
        }

        private void UpdateVersionComparisonPill()
        {
            string curHost = ExtractCleanHost(txtHost.Text);
            bool matchesDevice = !useUsb &&
                                 !string.IsNullOrEmpty(discoveredDeviceHost) &&
                                 string.Equals(curHost, discoveredDeviceHost, StringComparison.OrdinalIgnoreCase) &&
                                 discoveredDeviceBoard == selectedBoard &&
                                 !string.IsNullOrEmpty(discoveredDeviceVersion);

            if (!matchesDevice)
            {
                lblVersionBadge.Visible = false;
                return;
            }

            lblVersionBadge.Visible = true;
            if (!string.IsNullOrEmpty(availableFirmwareVersion))
            {
                string dNorm = discoveredDeviceVersion.Trim().TrimStart('v', 'V');
                string aNorm = availableFirmwareVersion.Trim().TrimStart('v', 'V');
                var pa = aNorm.Split('.'); var pb = dNorm.Split('.'); int cmp = 0;
                int x = 0, y = 0;
                for (int i = 0; i < Math.Max(pa.Length, pb.Length); i++) {
                    int va = (i < pa.Length && int.TryParse(pa[i], out x)) ? x : 0;
                    int vb = (i < pb.Length && int.TryParse(pb[i], out y)) ? y : 0;
                    if (va != vb) { cmp = va.CompareTo(vb); break; }
                }
                if (cmp <= 0)
                {
                    lblVersionBadge.Text = "UP TO DATE (" + discoveredDeviceVersion + ")";
                    lblVersionBadge.BackColor = Color.FromArgb(223, 246, 221);
                    lblVersionBadge.ForeColor = Color.FromArgb(16, 124, 16);
                }
                else
                {
                    lblVersionBadge.Text = "UPDATE AVAILABLE: " + discoveredDeviceVersion + " -> " + availableFirmwareVersion;
                    lblVersionBadge.BackColor = Color.FromArgb(254, 243, 199);
                    lblVersionBadge.ForeColor = Color.FromArgb(180, 83, 9);
                }
            }
            else
            {
                lblVersionBadge.Text = "INSTALLED: " + discoveredDeviceVersion;
                lblVersionBadge.BackColor = Color.FromArgb(232, 243, 254);
                lblVersionBadge.ForeColor = Color.FromArgb(0, 103, 192);
            }
        }

        private void RefreshComPorts()
        {
            string prevCom = null;
            if (cmbComPort != null && cmbComPort.SelectedItem is PortItem)
                prevCom = ((PortItem)cmbComPort.SelectedItem).Port;

            string prevSer = null;
            if (cmbSerialPort != null && cmbSerialPort.SelectedItem is PortItem)
                prevSer = ((PortItem)cmbSerialPort.SelectedItem).Port;

            var pnpMap = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            try
            {
                using (var searcher = new ManagementObjectSearcher("SELECT Name, DeviceID FROM Win32_PnPEntity WHERE Name LIKE '%(COM%'"))
                {
                    foreach (ManagementObject obj in searcher.Get())
                    {
                        string name = obj["Name"] as string ?? "";
                        string devId = obj["DeviceID"] as string ?? "";
                        var m = Regex.Match(name, @"\((COM\d+)\)", RegexOptions.IgnoreCase);
                        if (m.Success)
                        {
                            string port = m.Groups[1].Value.ToUpperInvariant();
                            string cleanName = Regex.Replace(name, @"\s*\(COM\d+\)", "", RegexOptions.IgnoreCase).Trim();
                            if (devId.IndexOf("VID_303A", StringComparison.OrdinalIgnoreCase) >= 0)
                                cleanName += " [ESP32-S3]";
                            pnpMap[port] = cleanName;
                        }
                    }
                }
            }
            catch { }

            var items = new System.Collections.Generic.List<PortItem>();
            try
            {
                string[] names = System.IO.Ports.SerialPort.GetPortNames();
                var sorted = names
                    .Select(n => n.Trim().TrimEnd('\0').ToUpperInvariant())
                    .Where(n => n.StartsWith("COM"))
                    .Distinct()
                    .OrderBy(n => { int num; return int.TryParse(n.Substring(3), out num) ? num : 999; })
                    .ToList();

                foreach (string p in sorted)
                {
                    string desc = pnpMap.ContainsKey(p) ? pnpMap[p] : "USB Serial Device";
                    string hint = "";
                    string low = desc.ToLowerInvariant();
                    if (low.Contains("esp32-s3") || low.Contains("jtag") || low.Contains("ch343") || low.Contains("ch9102") || low == "usb serial device")
                        hint = "waveshare-43c";
                    else if (low.Contains("cp210") || low.Contains("ch340"))
                        hint = "aztouch";

                    items.Add(new PortItem { Port = p, Desc = desc, BoardHint = hint });
                    AppendLog("[USB] Detected " + p + " - " + desc);
                }
            }
            catch (Exception ex)
            {
                AppendLog("[USB] Port scan error: " + ex.Message);
            }

            if (cmbComPort != null)
            {
                cmbComPort.Items.Clear();
                foreach (var it in items) cmbComPort.Items.Add(it);
                if (cmbComPort.Items.Count > 0)
                {
                    int sel = -1;
                    if (!string.IsNullOrEmpty(prevCom))
                    {
                        for (int i = 0; i < cmbComPort.Items.Count; i++)
                        {
                            var pi = cmbComPort.Items[i] as PortItem;
                            if (pi != null && pi.Port == prevCom) { sel = i; break; }
                        }
                    }
                    if (sel < 0)
                    {
                        for (int i = 0; i < cmbComPort.Items.Count; i++)
                        {
                            var pi = cmbComPort.Items[i] as PortItem;
                            if (pi != null && pi.BoardHint == selectedBoard) { sel = i; break; }
                        }
                    }
                    if (sel < 0) sel = cmbComPort.Items.Count - 1;
                    cmbComPort.SelectedIndex = sel;
                }
            }

            if (cmbSerialPort != null)
            {
                cmbSerialPort.Items.Clear();
                foreach (var it in items) cmbSerialPort.Items.Add(it);
                if (cmbSerialPort.Items.Count > 0)
                {
                    int sel = 0;
                    for (int i = 0; i < cmbSerialPort.Items.Count; i++)
                    {
                        var pi = cmbSerialPort.Items[i] as PortItem;
                        if (pi != null && prevSer != null && pi.Port == prevSer) { sel = i; break; }
                    }
                    cmbSerialPort.SelectedIndex = sel;
                }
            }
        }

        private async Task InstallFirmwareAsync()
        {
            SetBusy(true);
            progressBar.Value = 0;
            try
            {
                string binName = (selectedBoard == "waveshare-43c") ? "firmware-waveshare-43c.bin" : "firmware-aztouch.bin";
                byte[] fwBytes;

                if (cmbSource.SelectedIndex == 0)
                {
                    string root = FindWorkspaceRoot();
                    if (string.IsNullOrEmpty(root)) root = Environment.CurrentDirectory;
                    string localPath = Path.Combine(Path.Combine(root, "firmware"), binName);
                    if (!File.Exists(localPath))
                    {
                        localPath = Path.Combine(Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "firmware"), binName);
                    }
                    if (!File.Exists(localPath))
                    {
                        throw new FileNotFoundException("Local firmware file not found: " + localPath);
                    }
                    AppendLog("[FLASH] Loading local firmware: " + localPath);
                    fwBytes = File.ReadAllBytes(localPath);
                }
                else
                {
                    string url = GITHUB_RAW_BASE + "/" + binName + "?t=" + DateTimeOffset.UtcNow.ToUnixTimeSeconds();
                    AppendLog("[FLASH] Downloading firmware: " + url);
                    using (var wc = new WebClient())
                    {
                        fwBytes = await wc.DownloadDataTaskAsync(url);
                    }
                }

                // Validate ESP32 image magic (0xE9) and chip_id (0x0009 = ESP32-S3, 0x0000 = ESP32)
                if (fwBytes.Length < 24 || fwBytes[0] != 0xE9)
                {
                    MessageBox.Show("Invalid ESP32 firmware image header (expected 0xE9).", "Invalid Firmware", MessageBoxButtons.OK, MessageBoxIcon.Error);
                    SetBusy(false);
                    return;
                }
                ushort chipId = (ushort)(fwBytes[12] | (fwBytes[13] << 8));
                ushort expectedChipId = (ushort)(selectedBoard == "waveshare-43c" ? 0x0009 : 0x0000);
                if (chipId != expectedChipId)
                {
                    MessageBox.Show(string.Format("Binary chip_id mismatch (0x{0:X4} vs expected 0x{1:X4}).", chipId, expectedChipId),
                        "Wrong Board Binary", MessageBoxButtons.OK, MessageBoxIcon.Error);
                    SetBusy(false);
                    return;
                }

                if (useUsb)
                {
                    var pi = (cmbComPort != null ? cmbComPort.SelectedItem as PortItem : null) ?? (cmbSerialPort != null ? cmbSerialPort.SelectedItem as PortItem : null);
                    if (pi == null)
                    {
                        MessageBox.Show("Select a USB COM port first.", "No COM Port", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        SetBusy(false);
                        return;
                    }
                    await FlashViaUsbAsync(pi.Port, fwBytes);
                }
                else
                {
                    string host = ExtractCleanHost(txtHost.Text);
                    if (string.IsNullOrEmpty(host))
                    {
                        MessageBox.Show("Enter a Wi-Fi hostname or IP address.", "No Host", MessageBoxButtons.OK, MessageBoxIcon.Warning);
                        SetBusy(false);
                        return;
                    }
                    // Pre-flight /sysinfo verification so we never send AZ-Touch firmware to Waveshare S3 or vice versa
                    lblFlashStatus.Text = "Verifying target device at " + host + "...";
                    var probe = await ProbeSingleHostAsync(host, 2000);
                    if (probe != null && !string.IsNullOrEmpty(probe.Board) && probe.Board != selectedBoard)
                    {
                        MessageBox.Show(
                            string.Format("Board mismatch!\n\nYou selected: {0}\nDevice at {1} is: {2}\n\nAborting update to protect the device.",
                                selectedBoard, host, probe.Board),
                            "Target Board Mismatch", MessageBoxButtons.OK, MessageBoxIcon.Error);
                        SetBusy(false);
                        return;
                    }
                    await FlashViaWifiOtaAsync(host, fwBytes);
                }
            }
            catch (Exception ex)
            {
                AppendLog("[ERROR] " + ex.Message);
                SetBusy(false);
            }
        }

        private async Task FlashViaWifiOtaAsync(string host, byte[] fwBytes)
        {
            lblFlashStatus.Text = "Uploading firmware over Wi-Fi to " + host + "...";
            AppendLog("[OTA] Uploading " + fwBytes.Length + " bytes to http://" + host + "/update ...");

            await Task.Run(() =>
            {
                string boundary = "----CountdownOtaBoundary" + DateTime.UtcNow.Ticks.ToString("x");
                byte[] headerBytes = Encoding.ASCII.GetBytes(
                    "--" + boundary + "\r\n" +
                    "Content-Disposition: form-data; name=\"update\"; filename=\"firmware.bin\"\r\n" +
                    "Content-Type: application/octet-stream\r\n\r\n");
                byte[] footerBytes = Encoding.ASCII.GetBytes("\r\n--" + boundary + "--\r\n");
                long totalLen = headerBytes.Length + fwBytes.Length + footerBytes.Length;

                var req = (HttpWebRequest)WebRequest.Create("http://" + host + "/update?size=" + fwBytes.Length);
                req.Method = "POST";
                req.ContentType = "multipart/form-data; boundary=" + boundary;
                req.ContentLength = totalLen;
                req.AllowWriteStreamBuffering = false;
                req.SendChunked = false;
                req.Timeout = 60000; req.ReadWriteTimeout = 60000;
                req.ReadWriteTimeout = 60000;
                req.ServicePoint.UseNagleAlgorithm = false;

                using (var reqStream = req.GetRequestStream())
                {
                    reqStream.Write(headerBytes, 0, headerBytes.Length);
                    int offset = 0;
                    int chunk = 32768;
                    int lastPct = -1;
                    while (offset < fwBytes.Length)
                    {
                        int n = Math.Min(chunk, fwBytes.Length - offset);
                        reqStream.Write(fwBytes, offset, n);
                        offset += n;
                        int pct = (int)((offset * 100L) / fwBytes.Length);
                        if (pct != lastPct)
                        {
                            lastPct = pct;
                            BeginInvoke((Action)(() =>
                            {
                                progressBar.Value = Math.Min(100, pct);
                                lblFlashStatus.Text = string.Format("Uploading firmware: {0}% ({1} / {2} KB)", pct, offset / 1024, fwBytes.Length / 1024);
                            }));
                        }
                    }
                    reqStream.Write(footerBytes, 0, footerBytes.Length);
                }

                req.Timeout = 6000; try { using (var resp = (HttpWebResponse)req.GetResponse()) using (var sr = new StreamReader(resp.GetResponseStream(), Encoding.UTF8)) { string body = sr.ReadToEnd(); AppendLog("[OTA] Response " + (int)resp.StatusCode + ": " + body); } } catch (WebException wex) { if (wex.Status == WebExceptionStatus.Timeout || wex.Status == WebExceptionStatus.ConnectionClosed || wex.Status == WebExceptionStatus.KeepAliveFailure) AppendLog("[OTA] Firmware uploaded (100%); device rebooting..."); else throw; }
            });

            progressBar.Value = 100;
            SetBusy(false);
            lblFlashStatus.Text = "Wi-Fi OTA update complete! Device rebooting...";
            MessageBox.Show("Firmware uploaded successfully over Wi-Fi to " + host + "!\r\n\r\nThe device is rebooting now.", "Wi-Fi Update Complete", MessageBoxButtons.OK, MessageBoxIcon.Information);
            await Task.Delay(4500);
            var refreshed = await ProbeSingleHostAsync(host, 2000);
            if (refreshed != null)
            {
                discoveredDeviceVersion = refreshed.Version; if (refreshed.Board == "waveshare-43c") waveshareVersion = refreshed.Version; else if (refreshed.Board == "aztouch") aztouchVersion = refreshed.Version;
                UpdateVersionComparisonPill();
            }
        }

                private string FindBootloaderOrPartitionFile(string board, string fileName)
        {
            string envName = (board == "waveshare-43c") ? "waveshare-43c-usb" : "az-delivery-devkit-v4-com3";
            string otaEnvName = (board == "waveshare-43c") ? "waveshare-43c-ota" : "az-delivery-devkit-v4-ota";

            string[] candidates = new string[]
            {
                Path.Combine(workspaceRoot, ".pio", "build", envName, fileName),
                Path.Combine(workspaceRoot, ".pio", "build", otaEnvName, fileName),
                Path.Combine(workspaceRoot, "firmware", board + "-" + fileName),
                Path.Combine(workspaceRoot, "firmware", fileName)
            };
            foreach (string c in candidates)
            {
                if (!string.IsNullOrEmpty(c) && File.Exists(c)) return c;
            }

            if (fileName == "boot_app0.bin")
            {
                string userProfile = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
                string pioBootApp0 = Path.Combine(userProfile, ".platformio", "packages", "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin");
                if (File.Exists(pioBootApp0)) return pioBootApp0;
            }
            string remoteName = (fileName == "boot_app0.bin") ? "boot_app0.bin" : (board + "-" + fileName); string cachePath = Path.Combine(Path.GetTempPath(), "countdown_" + remoteName); if (File.Exists(cachePath)) return cachePath; try { using (var wc = new WebClient()) { wc.Headers.Add("User-Agent", "CountdownTool"); wc.DownloadFile(GITHUB_RAW_BASE + "/" + remoteName + "?t=" + DateTimeOffset.UtcNow.ToUnixTimeSeconds(), cachePath); } if (File.Exists(cachePath)) return cachePath; } catch { } return "";
        }

        private async Task FlashViaUsbAsync(string portName, byte[] fwBytes)
        {
            if (serialPort != null && serialPort.IsOpen) ToggleSerialConnection();
            string tempBin = Path.Combine(Path.GetTempPath(), "countdown_fw_" + Guid.NewGuid().ToString("N") + ".bin");
            File.WriteAllBytes(tempBin, fwBytes);
            try
            {
                bool isS3 = (selectedBoard == "waveshare-43c");
                string chip = isS3 ? "esp32s3" : "esp32";
                string baud = isS3 ? "921600" : "460800";
                string bootOffset = isS3 ? "0x0" : "0x1000";

                string esptool = FindEsptoolPath();
                if (string.IsNullOrEmpty(esptool))
                {
                    throw new Exception("esptool.py not found in PlatformIO packages; use Wi-Fi OTA or install PlatformIO.");
                }
                string pythonExe = FindPythonPath();

                string bootloaderPath = FindBootloaderOrPartitionFile(selectedBoard, "bootloader.bin");
                string partitionsPath = FindBootloaderOrPartitionFile(selectedBoard, "partitions.bin");
                string bootApp0Path = FindBootloaderOrPartitionFile(selectedBoard, "boot_app0.bin");

                var flashParts = new System.Collections.Generic.List<string>();
                if (!string.IsNullOrEmpty(bootloaderPath) && !string.IsNullOrEmpty(partitionsPath))
                {
                    flashParts.Add(string.Format("{0} \"{1}\"", bootOffset, bootloaderPath));
                    flashParts.Add(string.Format("0x8000 \"{0}\"", partitionsPath));
                    if (!string.IsNullOrEmpty(bootApp0Path))
                    {
                        flashParts.Add(string.Format("0xe000 \"{0}\"", bootApp0Path));
                    }
                    AppendLog("[USB] Full factory image detected (bootloader + partitions + app).");
                }
                else
                {
                    AppendLog("[USB] Erasing otadata (0xe000) and writing app image at 0x10000.");
                    string eraseArgs = string.Format("\"{0}\" --chip {1} --port {2} --baud {3} erase_region 0xe000 0x2000", esptool, chip, portName, baud);
                    bool isExeErase = esptool.EndsWith(".exe", StringComparison.OrdinalIgnoreCase);
                    string runnerErase = isExeErase ? esptool : pythonExe;
                    if (isExeErase && eraseArgs.StartsWith("\"" + esptool + "\"")) eraseArgs = eraseArgs.Substring(esptool.Length + 2).TrimStart();
                    await RunExternalProcessAsync(runnerErase, eraseArgs, workspaceRoot, line => AppendLog(line));
                }
                flashParts.Add(string.Format("0x10000 \"{0}\"", tempBin));

                string flashMode = "dio";
                string flashSize = isS3 ? "16MB" : "4MB";
                string args = string.Format("\"{0}\" --chip {1} --port {2} --baud {3} --before default_reset --after hard_reset write_flash -z --flash_mode {4} --flash_freq 80m --flash_size {5} {6}",
                    esptool, chip, portName, baud, flashMode, flashSize, string.Join(" ", flashParts.ToArray()));

                lblFlashStatus.Text = "Flashing via USB on " + portName + "...";
                AppendLog("[USB] " + pythonExe + " " + args);

                bool isExe = esptool.EndsWith(".exe", StringComparison.OrdinalIgnoreCase); string runner = isExe ? esptool : pythonExe; if (isExe && args.StartsWith("\"" + esptool + "\"")) args = args.Substring(esptool.Length + 2).TrimStart(); int exitCode = await RunExternalProcessAsync(runner, args, workspaceRoot, line =>
                {
                    AppendLog(line);
                    var m = Regex.Match(line, @"\((\d+)\s*%\)");
                    if (m.Success)
                    {
                        int pct = int.Parse(m.Groups[1].Value);
                        BeginInvoke((Action)(() =>
                        {
                            progressBar.Value = Math.Min(100, pct);
                            lblFlashStatus.Text = "Flashing USB (" + portName + "): " + pct + "%";
                        }));
                    }
                });

                if (exitCode != 0) throw new Exception("USB flash failed with exit code " + exitCode);
                progressBar.Value = 100;
                lblFlashStatus.Text = "USB flash complete on " + portName + "! Device rebooting...";
                SetBusy(false);
            }
            finally
            {
                try { if (File.Exists(tempBin)) File.Delete(tempBin); } catch { }
            }
        }

        private string FindPythonPath()
        {
            string pioPy = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".platformio", "penv", "Scripts", "python.exe");
            if (File.Exists(pioPy)) return pioPy;
            return "python";
        }

        private string FindEsptoolPath()
        {
            string exeDir = AppDomain.CurrentDomain.BaseDirectory; string[] exes = new string[] { Path.Combine(exeDir, "esptool.exe"), Path.Combine(exeDir, "tools", "esptool.exe") }; foreach (string ex in exes) { if (File.Exists(ex)) return ex; } string toolPy = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".platformio", "packages", "tool-esptoolpy", "esptool.py");
            if (File.Exists(toolPy)) return toolPy;
            string tempEsp = Path.Combine(Path.GetTempPath(), "countdown_esptool.exe"); if (File.Exists(tempEsp)) return tempEsp; try { string rawTools = GITHUB_RAW_BASE.Replace("/firmware", "/tools/esptool.exe"); using (var wc = new WebClient()) { wc.Headers.Add("User-Agent", "CountdownTool"); wc.DownloadFile(rawTools + "?t=" + DateTimeOffset.UtcNow.ToUnixTimeSeconds(), tempEsp); } if (File.Exists(tempEsp)) return tempEsp; } catch { } return "";
        }

        private void ToggleSerialConnection()
        {
            if (serialPort != null && serialPort.IsOpen)
            {
                try { serialPort.Close(); } catch { }
                serialPort = null;
                btnSerialConnect.Text = "Connect (115200)";
                txtSerial.AppendText("\r\n[Disconnected]\r\n");
                return;
            }

            var pi = (cmbComPort != null ? cmbComPort.SelectedItem as PortItem : null) ?? (cmbSerialPort != null ? cmbSerialPort.SelectedItem as PortItem : null);
            if (pi == null)
            {
                MessageBox.Show("Select a COM port on the Flash Firmware tab first.", "No COM Port", MessageBoxButtons.OK, MessageBoxIcon.Information);
                return;
            }

            try
            {
                serialPort = new SerialPort(pi.Port, 115200, Parity.None, 8, StopBits.One);
                serialPort.DtrEnable = true;
                serialPort.RtsEnable = false;
                serialPort.DataReceived += (s, e) =>
                {
                    try
                    {
                        if (serialPort == null || !serialPort.IsOpen) return;
                        string data = serialPort.ReadExisting();
                        if (!string.IsNullOrEmpty(data))
                        {
                            BeginInvoke((Action)(() => txtSerial.AppendText(data)));
                        }
                    }
                    catch
                    {
                        BeginInvoke((Action)(() =>
                        {
                            try { if (serialPort != null) serialPort.Close(); } catch { }
                            serialPort = null;
                            if (btnSerialConnect != null) btnSerialConnect.Text = "Connect (115200)";
                        }));
                    }
                };
                serialPort.Open();
                btnSerialConnect.Text = "Disconnect";
                txtSerial.AppendText("[Connected to " + pi.Port + " @ 115200 baud]\r\n");
            }
            catch (Exception ex)
            {
                MessageBox.Show("Failed to open " + pi.Port + ": " + ex.Message, "Serial Error", MessageBoxButtons.OK, MessageBoxIcon.Error);
            }
        }
    }
}
























