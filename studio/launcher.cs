/*
 * launcher.cs - Standalone single-file Windows desktop host for Lumix GF1 Film Hook Studio.
 *
 * Compiled with Windows built-in .NET Framework 4.x csc.exe (zero runtime dependencies!):
 *   - Serves embedded self-contained Studio HTML + default GF1LOOKS.BIN + GF1 reference JSON
 *     strictly on 127.0.0.1:<ephemeral_port>.
 *   - Provides native Windows SaveFileDialog (/api/save-looks) for direct export to SD card.
 *   - Launches Microsoft Edge (or Chrome) in clean frameless desktop app window (--app=...).
 *   - Exits cleanly when the app window closes (process exit or heartbeat timeout).
 */
using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Lumix DMC-GF1 Film Hook Studio")]
[assembly: AssemblyDescription("Film Simulation & GF1LOOKS.BIN Editor for Panasonic Lumix DMC-GF1")]
[assembly: AssemblyVersion("1.0.0.0")]

namespace GF1FilmStudio
{
    static class Program
    {
        private static byte[] _studioHtml;
        private static byte[] _defaultLooks;
        private static byte[] _gf1RefJson;
        private static DateTime _lastPing = DateTime.UtcNow;
        private static volatile bool _running = true;

        private static byte[] LoadEmbeddedGz(string resName)
        {
            var asm = Assembly.GetExecutingAssembly();
            using (var s = asm.GetManifestResourceStream(resName))
            {
                if (s == null) return null;
                using (var gz = new GZipStream(s, CompressionMode.Decompress))
                using (var ms = new MemoryStream())
                {
                    gz.CopyTo(ms);
                    return ms.ToArray();
                }
            }
        }

        private static int FindFreePort()
        {
            var l = new TcpListener(IPAddress.Loopback, 0);
            l.Start();
            int port = ((IPEndPoint)l.LocalEndpoint).Port;
            l.Stop();
            return port;
        }

        private static string FindChromiumAppBrowser()
        {
            string pf86 = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86);
            string pf64 = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFiles);
            string local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
            string[] candidates = new[] {
                Path.Combine(pf86, @"Microsoft\Edge\Application\msedge.exe"),
                Path.Combine(pf64, @"Microsoft\Edge\Application\msedge.exe"),
                Path.Combine(pf64, @"Google\Chrome\Application\chrome.exe"),
                Path.Combine(pf86, @"Google\Chrome\Application\chrome.exe"),
                Path.Combine(local, @"Google\Chrome\Application\chrome.exe"),
                Path.Combine(pf64, @"BraveSoftware\Brave-Browser\Application\brave.exe"),
            };
            foreach (var p in candidates)
            {
                if (File.Exists(p)) return p;
            }
            return null;
        }

        private static string ShowNativeSaveDialog(byte[] data)
        {
            string savedPath = null;
            var sta = new Thread(() =>
            {
                try
                {
                    using (var dlg = new SaveFileDialog())
                    {
                        dlg.Title = "Export GF1LOOKS.BIN for Lumix GF1 SD Card";
                        dlg.Filter = "GF1 Film Looks (*.BIN)|*.BIN|All Files (*.*)|*.*";
                        dlg.FileName = "GF1LOOKS.BIN";
                        dlg.OverwritePrompt = true;
                        // Create an invisible topmost owner so dialog pops in front of Edge app window
                        using (var owner = new Form())
                        {
                            owner.TopMost = true;
                            owner.StartPosition = FormStartPosition.Manual;
                            owner.Location = new System.Drawing.Point(-10000, -10000);
                            owner.Size = new System.Drawing.Size(1, 1);
                            owner.ShowInTaskbar = false;
                            owner.Show();
                            if (dlg.ShowDialog(owner) == DialogResult.OK)
                            {
                                File.WriteAllBytes(dlg.FileName, data);
                                savedPath = dlg.FileName;
                            }
                        }
                    }
                }
                catch { savedPath = null; }
            });
            sta.SetApartmentState(ApartmentState.STA);
            sta.Start();
            sta.Join();
            return savedPath;
        }

        private static string JsonEscape(string s)
        {
            return (s ?? "").Replace("\\", "\\\\").Replace("\"", "\\\"");
        }

        private static void HandleRequest(HttpListenerContext ctx)
        {
            var req = ctx.Request;
            var res = ctx.Response;
            try
            {
                string path = req.Url.AbsolutePath;
                if (path == "/" || path == "/index.html")
                {
                    _lastPing = DateTime.UtcNow;
                    res.ContentType = "text/html; charset=utf-8";
                    res.ContentLength64 = _studioHtml.Length;
                    res.OutputStream.Write(_studioHtml, 0, _studioHtml.Length);
                }
                else if (path == "/api/ping")
                {
                    _lastPing = DateTime.UtcNow;
                    byte[] ok = Encoding.UTF8.GetBytes("{\"ok\":true}");
                    res.ContentType = "application/json";
                    res.ContentLength64 = ok.Length;
                    res.OutputStream.Write(ok, 0, ok.Length);
                }
                else if (path == "/api/default-looks")
                {
                    // Prefer an adjacent GF1LOOKS.BIN next to the .exe if user placed one, else embedded
                    byte[] data = _defaultLooks;
                    string sidecar = Path.Combine(AppDomain.CurrentDomain.BaseDirectory, "GF1LOOKS.BIN");
                    if (File.Exists(sidecar))
                    {
                        try { data = File.ReadAllBytes(sidecar); } catch { }
                    }
                    if (data != null && data.Length > 32)
                    {
                        res.ContentType = "application/octet-stream";
                        res.ContentLength64 = data.Length;
                        res.OutputStream.Write(data, 0, data.Length);
                    }
                    else
                    {
                        res.StatusCode = 404;
                    }
                }
                else if (path == "/api/gf1-ref")
                {
                    if (_gf1RefJson != null && _gf1RefJson.Length > 2)
                    {
                        res.ContentType = "application/json; charset=utf-8";
                        res.ContentLength64 = _gf1RefJson.Length;
                        res.OutputStream.Write(_gf1RefJson, 0, _gf1RefJson.Length);
                    }
                    else
                    {
                        res.StatusCode = 404;
                    }
                }
                else if (path == "/api/save-looks" && req.HttpMethod == "POST")
                {
                    using (var ms = new MemoryStream())
                    {
                        req.InputStream.CopyTo(ms);
                        byte[] payload = ms.ToArray();
                        string saved = ShowNativeSaveDialog(payload);
                        string json = saved != null
                            ? "{\"saved\":true,\"path\":\"" + JsonEscape(saved) + "\"}"
                            : "{\"saved\":false,\"cancelled\":true}";
                        byte[] jb = Encoding.UTF8.GetBytes(json);
                        res.ContentType = "application/json; charset=utf-8";
                        res.ContentLength64 = jb.Length;
                        res.OutputStream.Write(jb, 0, jb.Length);
                    }
                }
                else
                {
                    res.StatusCode = 404;
                }
            }
            catch
            {
                try { res.StatusCode = 500; } catch { }
            }
            finally
            {
                try { res.OutputStream.Close(); } catch { }
            }
        }

        [STAThread]
        static void Main(string[] args)
        {
            Application.EnableVisualStyles();
            _studioHtml = LoadEmbeddedGz("studio.html.gz");
            _defaultLooks = LoadEmbeddedGz("default_looks.bin.gz");
            _gf1RefJson = LoadEmbeddedGz("gf1_ref.json.gz");

            if (_studioHtml == null)
            {
                MessageBox.Show("Embedded Studio UI resource missing.", "GF1 Film Hook Studio",
                    MessageBoxButtons.OK, MessageBoxIcon.Error);
                return;
            }

            // Headless selftest mode: GF1_Film_Studio.exe --selftest
            if (args.Length > 0 && args[0] == "--selftest")
            {
                Console.WriteLine("SELFTEST_OK html={0} looks={1} ref={2}",
                    _studioHtml.Length,
                    _defaultLooks != null ? _defaultLooks.Length : 0,
                    _gf1RefJson != null ? _gf1RefJson.Length : 0);
                return;
            }

            int port = FindFreePort();
            string url = "http://127.0.0.1:" + port + "/";
            var listener = new HttpListener();
            listener.Prefixes.Add(url);
            listener.Start();

            var srvThread = new Thread(() =>
            {
                while (_running)
                {
                    try
                    {
                        var ctx = listener.GetContext();
                        ThreadPool.QueueUserWorkItem(_ => HandleRequest(ctx));
                    }
                    catch { break; }
                }
            });
            srvThread.IsBackground = true;
            srvThread.Start();

            string browser = FindChromiumAppBrowser();
            string tempProfile = Path.Combine(Path.GetTempPath(), "GF1FilmStudio_" + port);
            Process proc = null;

            try
            {
                if (browser != null)
                {
                    var psi = new ProcessStartInfo
                    {
                        FileName = browser,
                        Arguments = string.Format(
                            "--app=\"{0}\" --window-size=1440,900 --disable-extensions --no-first-run --user-data-dir=\"{1}\"",
                            url, tempProfile),
                        UseShellExecute = false,
                    };
                    proc = Process.Start(psi);
                    _lastPing = DateTime.UtcNow;

                    // Wait until app window exits OR UI stops pinging for > 12 seconds after first connect
                    bool everConnected = false;
                    DateTime start = DateTime.UtcNow;
                    while (true)
                    {
                        Thread.Sleep(500);
                        if ((DateTime.UtcNow - _lastPing).TotalSeconds < 4 && (DateTime.UtcNow - start).TotalSeconds > 1.5)
                            everConnected = true;
                        if (proc != null && proc.HasExited && (everConnected || (DateTime.UtcNow - start).TotalSeconds > 6))
                            break;
                        if (everConnected && (DateTime.UtcNow - _lastPing).TotalSeconds > 12)
                            break;
                    }
                }
                else
                {
                    // Fallback to system default browser
                    Process.Start(new ProcessStartInfo(url) { UseShellExecute = true });
                    _lastPing = DateTime.UtcNow;
                    while ((DateTime.UtcNow - _lastPing).TotalSeconds < 30)
                        Thread.Sleep(1000);
                }
            }
            finally
            {
                _running = false;
                try { listener.Stop(); listener.Close(); } catch { }
                try { if (Directory.Exists(tempProfile)) Directory.Delete(tempProfile, true); } catch { }
            }
        }
    }
}
