$ErrorActionPreference = "Stop"
taskkill /F /IM countdown-tool.exe 2>$null | Out-Null

# 1. Fix Card Icons + Per-Board State + Race-Free SelectBoard in tools\CountdownTool.cs
$uiPath = "tools\CountdownTool.cs"
$ui = Get-Content $uiPath -Raw

# Wire pic.Image = CreateCardGlyph(iconKey) and remove unused picGlyph
$ui = [regex]::Replace($ui, '(?s)PictureBox picGlyph = new PictureBox.*?\};\s*', "try { pic.Image = CreateCardGlyph(iconKey); } catch { }`r`n")

# Add per-board discovered host/version fields if not present
if ($ui -notmatch 'waveshareHost') {
    $ui = $ui -replace '(private string discoveredDeviceHost\s*=\s*"";)', "`$1`r`n        private string waveshareHost = `"`";`r`n        private string waveshareVersion = `"`";`r`n        private string aztouchHost = `"`";`r`n        private string aztouchVersion = `"`";`r`n        private int boardSwitchSeq = 0;"
}

# Replace SelectBoard with race-free, per-board aware version
$newSelectBoard = @'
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
            _ = RefreshBoardVersionSafeAsync(board, seq);
        }

        private async Task RefreshBoardVersionSafeAsync(string board, int seq)
        {
            await RefreshAvailableVersionAsync();
            if (seq == boardSwitchSeq && selectedBoard == board)
                UpdateVersionComparisonPill();
        }
'@

$ui = [regex]::Replace($ui, '(?s)private void SelectBoard\(string board\)\s*\{.*?\r?\n        \}', $newSelectBoard)
Set-Content $uiPath $ui -Encoding UTF8

# 2. Fix ScanWifiDevicesAsync in tools\CountdownTool.Flasher.cs so both boards are cached & selection isn't hijacked
$flPath = "tools\CountdownTool.Flasher.cs"
$fl = Get-Content $flPath -Raw

$newScan = @'
        private async Task ScanWifiDevicesAsync()
        {
            lblFlashStatus.Text = "Scanning local network for Countdown devices...";
            var found = await ProbeLanDevicesAsync();
            waveshareHost = ""; waveshareVersion = "";
            aztouchHost = ""; aztouchVersion = "";

            foreach (var d in found)
            {
                if (d.Board == "waveshare-43c") { waveshareHost = d.Host; waveshareVersion = d.Version; }
                else if (d.Board == "aztouch") { aztouchHost = d.Host; aztouchVersion = d.Version; }
            }

            if (found.Count > 0)
            {
                var preferred = found.FirstOrDefault(d => d.Board == selectedBoard) ?? found[0];
                SelectConnection(false);
                SelectBoard(preferred.Board);
                txtHost.Text = preferred.Host;
                discoveredDeviceHost = preferred.Host;
                discoveredDeviceBoard = preferred.Board;
                discoveredDeviceVersion = preferred.Version;
                UpdateVersionComparisonPill();

                var summary = string.Join(" | ", found.Select(d =>
                    (d.Board == "waveshare-43c" ? "Waveshare" : "AZ-Touch") + ": " + d.Host +
                    (string.IsNullOrEmpty(d.Version) ? "" : " (" + d.Version + ")")));
                lblFlashStatus.Text = "Found " + summary;
            }
            else
            {
                lblFlashStatus.Text = "No Countdown Wi-Fi devices found on local network.";
                UpdateVersionComparisonPill();
            }
        }
'@

$fl = [regex]::Replace($fl, '(?s)private async Task ScanWifiDevicesAsync\(\)\s*\{.*?\r?\n        \}', $newScan)
Set-Content $flPath $fl -Encoding UTF8

# 3. Compile and launch
& tools\build_tool.cmd
if ($LASTEXITCODE -ne 0) { throw "Build failed!" }
Start-Process .\countdown-tool.exe
