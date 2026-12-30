using System;
using System.Diagnostics;
using System.IO;
using System.Text;
using System.Threading.Tasks;

namespace CountdownTool
{
    public partial class MainForm
    {
        private async Task RunBuildAsync(string targetMode)
        {
            if (string.IsNullOrEmpty(workspaceRoot) || !File.Exists(Path.Combine(workspaceRoot, "platformio.ini")))
            {
                AppendLog("[ERR] platformio.ini not found. Build requires Developer Mode inside the repo.");
                return;
            }

            SetBusy(true, "Building firmware...", 10);
            try
            {
                string pioExe = FindPlatformIoExe();
                if (string.IsNullOrEmpty(pioExe))
                {
                    AppendLog("[ERR] pio.exe not found in PATH or %USERPROFILE%\\.platformio\\penv\\Scripts.");
                    return;
                }

                string fwVer = DateTime.Now.ToString("yyyy.MM.dd.HHmm");
                Environment.SetEnvironmentVariable("FW_VERSION_OVERRIDE", fwVer);
                AppendLog("[BUILD] Unified FW_VERSION_OVERRIDE = " + fwVer);

                bool buildAz = (targetMode == "az" || targetMode == "both");
                bool buildWs = (targetMode == "ws" || targetMode == "both");

                if (buildAz)
                {
                    SetBusy(true, "Building AZ-Touch MOD...", 30);
                    int rc = await RunProcessLiveAsync(pioExe, "run -e az-delivery-devkit-v4-com3", workspaceRoot);
                    if (rc != 0) { AppendLog("[ERR] AZ-Touch build failed (exit " + rc + ")."); return; }
                }

                if (buildWs)
                {
                    SetBusy(true, "Building Waveshare 4.3C...", 65);
                    int rc = await RunProcessLiveAsync(pioExe, "run -e waveshare-43c-usb", workspaceRoot);
                    if (rc != 0) { AppendLog("[ERR] Waveshare 4.3C build failed (exit " + rc + ")."); return; }
                }

                SetBusy(true, "Finalizing...", 100);
                AppendLog("[OK] Build completed (" + fwVer + ").");
                await RefreshAvailableVersionAsync();
            }
            finally
            {
                SetBusy(false, "Build step finished.", 0);
            }
        }

        private async Task RunPublishAsync()
        {
            if (string.IsNullOrEmpty(workspaceRoot) || !File.Exists(Path.Combine(workspaceRoot, "platformio.ini")))
            {
                AppendLog("[ERR] platformio.ini not found. Publish requires Developer Mode inside the repo.");
                return;
            }

            SetBusy(true, "Publishing release to GitHub...", 5);
            try
            {
                string pioExe = FindPlatformIoExe();
                if (string.IsNullOrEmpty(pioExe))
                {
                    AppendLog("[ERR] pio.exe not found.");
                    return;
                }

                string fwVer = DateTime.Now.ToString("yyyy.MM.dd.HHmm");
                Environment.SetEnvironmentVariable("FW_VERSION_OVERRIDE", fwVer);
                AppendLog("[PUBLISH] Unified FW_VERSION_OVERRIDE = " + fwVer);

                SetBusy(true, "Building AZ-Touch MOD...", 20);
                int rc1 = await RunProcessLiveAsync(pioExe, "run -e az-delivery-devkit-v4-com3", workspaceRoot);
                if (rc1 != 0) { AppendLog("[ERR] AZ-Touch build failed."); return; }

                SetBusy(true, "Building Waveshare 4.3C...", 50);
                int rc2 = await RunProcessLiveAsync(pioExe, "run -e waveshare-43c-usb", workspaceRoot);
                if (rc2 != 0) { AppendLog("[ERR] Waveshare build failed."); return; }

                SetBusy(true, "Rebuilding countdown-tool.exe...", 65);
                string toolCmd = Path.Combine(workspaceRoot, "tools", "build_tool.cmd");
                if (File.Exists(toolCmd))
                {
                    int rcTool = await RunProcessLiveAsync("cmd.exe", "/c \"" + toolCmd + "\"", workspaceRoot);
                    if (rcTool != 0) { AppendLog("[ERR] countdown-tool.exe rebuild failed."); return; }
                }

                SetBusy(true, "Bundling ai_context.txt...", 75);
                try { string fwDir = Path.Combine(workspaceRoot, "firmware"); Directory.CreateDirectory(fwDir); string wsDir = Path.Combine(workspaceRoot, ".pio", "build", "waveshare-43c-usb"); string azDir = Path.Combine(workspaceRoot, ".pio", "build", "az-delivery-devkit-v4-com3"); if (File.Exists(Path.Combine(wsDir, "bootloader.bin"))) File.Copy(Path.Combine(wsDir, "bootloader.bin"), Path.Combine(fwDir, "waveshare-43c-bootloader.bin"), true); if (File.Exists(Path.Combine(wsDir, "partitions.bin"))) File.Copy(Path.Combine(wsDir, "partitions.bin"), Path.Combine(fwDir, "waveshare-43c-partitions.bin"), true); if (File.Exists(Path.Combine(azDir, "bootloader.bin"))) File.Copy(Path.Combine(azDir, "bootloader.bin"), Path.Combine(fwDir, "aztouch-bootloader.bin"), true); if (File.Exists(Path.Combine(azDir, "partitions.bin"))) File.Copy(Path.Combine(azDir, "partitions.bin"), Path.Combine(fwDir, "aztouch-partitions.bin"), true); string ba0 = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".platformio", "packages", "framework-arduinoespressif32", "tools", "partitions", "boot_app0.bin"); if (File.Exists(ba0)) File.Copy(ba0, Path.Combine(fwDir, "boot_app0.bin"), true); } catch { }
                GenerateAiContextBundle(workspaceRoot);
                NormalizeReadmeLineEndings(workspaceRoot);

                SetBusy(true, "Committing & pushing to GitHub...", 85);
                string note = (txtCommitNote != null) ? txtCommitNote.Text.Trim() : "";
                string msg = string.IsNullOrEmpty(note)
                    ? ("Release " + fwVer)
                    : ("Release " + fwVer + ": " + note);

                await RunProcessLiveAsync("git", "add -A .", workspaceRoot);
                int rcCommit = await RunProcessLiveAsync("git", "commit -s -m \"" + msg.Replace("\"", "'") + "\"", workspaceRoot);
                if (rcCommit != 0)
                {
                    AppendLog("[WARN] git commit returned " + rcCommit + " (nothing new to commit or check git status).");
                }
                int rcPush = await RunProcessLiveAsync("git", "push", workspaceRoot);
                if (rcPush == 0)
                {
                    AppendLog("[OK] Published " + fwVer + " to GitHub!");
                    if (txtCommitNote != null) txtCommitNote.Text = "";
                }
                else
                {
                    AppendLog("[ERR] git push failed (exit " + rcPush + ").");
                }
                await RefreshAvailableVersionAsync();
            }
            finally
            {
                SetBusy(false, "Publish finished.", 0);
            }
        }

        private string FindPlatformIoExe()
        {
            string userProf = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
            string cand = Path.Combine(userProf, ".platformio", "penv", "Scripts", "pio.exe");
            if (File.Exists(cand)) return cand;
            return "pio.exe";
        }

        private Task<int> RunProcessLiveAsync(string fileName, string args, string workDir)
        {
            return Task.Run(() =>
            {
                ProcessStartInfo psi = new ProcessStartInfo
                {
                    FileName = fileName,
                    Arguments = args,
                    WorkingDirectory = workDir,
                    UseShellExecute = false,
                    RedirectStandardOutput = true,
                    RedirectStandardError = true,
                    CreateNoWindow = true
                };
                using (Process p = new Process { StartInfo = psi })
                {
                    p.OutputDataReceived += (s, e) => { if (!string.IsNullOrEmpty(e.Data)) AppendLog(e.Data); };
                    p.ErrorDataReceived += (s, e) => { if (!string.IsNullOrEmpty(e.Data)) AppendLog(e.Data); };
                    p.Start();
                    p.BeginOutputReadLine();
                    p.BeginErrorReadLine();
                    p.WaitForExit();
                    return p.ExitCode;
                }
            });
        }

        private void GenerateAiContextBundle(string root)
        {
            try
            {
                string outFile = Path.Combine(root, "ai_context.txt");
                string[] folders = new string[] { "include", "src", "scripts", "tools" };
                using (StreamWriter sw = new StreamWriter(outFile, false, new UTF8Encoding(false)))
                {
                    sw.WriteLine("# AI Context Bundle - Generated " + DateTime.UtcNow.ToString("u"));
                    string[] extras = new string[] { "User_Setup.h", "make_clock_font.py", "ota_push.py", "build.cmd", "upload.cmd", "publish.cmd", "serial.cmd", "README.md", "port-to-waveshare AI Prompt.txt", "backgrounds\\\\manifest.json", "firmware\\\\version.json" }; foreach (string rf in extras) { string fp = Path.Combine(root, rf); if (File.Exists(fp)) { sw.WriteLine("\n=== FILE: " + rf + " ==="); sw.WriteLine(File.ReadAllText(fp)); AppendLog("  + " + rf); } }
                    string ini = Path.Combine(root, "platformio.ini");
                    if (File.Exists(ini))
                    {
                        sw.WriteLine("\n=== FILE: platformio.ini ===");
                        sw.WriteLine(File.ReadAllText(ini));
                    }
                    foreach (string folder in folders)
                    {
                        string dir = Path.Combine(root, folder);
                        if (!Directory.Exists(dir)) continue;
                        foreach (string f in Directory.GetFiles(dir, "*.*", SearchOption.AllDirectories))
                        {
                            string ext = Path.GetExtension(f).ToLowerInvariant();
                            string fnLower = Path.GetFileName(f).ToLowerInvariant(); if (fnLower == "maldives.h" || fnLower == "notosansbold36.h" || fnLower == "notosansbold48digits.h" || fnLower == "notosansbold88digits.h" || fnLower == "notosansbold24full.h") continue; if (ext != ".h" && ext != ".cpp" && ext != ".py" && ext != ".ps1" && ext != ".cmd" && ext != ".cs") continue;
                            string rel = f.Substring(root.Length).TrimStart('\\', '/');
                            sw.WriteLine("\n=== FILE: " + rel + " ===");
                            sw.WriteLine(File.ReadAllText(f));
                            AppendLog("  + " + rel);
                        }
                    }
                }
                AppendLog("[BUNDLE] Regenerated ai_context.txt");
            }
            catch (Exception ex)
            {
                AppendLog("[WARN] Could not regenerate ai_context.txt: " + ex.Message);
            }
        }

        private void NormalizeReadmeLineEndings(string root)
        {
            try
            {
                string readme = Path.Combine(root, "README.md");
                if (!File.Exists(readme)) return;
                string txt = File.ReadAllText(readme).Replace("\r\n", "\n").Replace("\n", "\r\n");
                File.WriteAllText(readme, txt, new UTF8Encoding(false));
            }
            catch { }
        }
    }
}




