using System;
using System.Drawing;
using System.IO;
using System.IO.Ports;
using System.Management;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

// Native Windows DDC/CI brightness daemon for ESP32-VibePad (v1.3.0)
// Reads "BRI+" / "BRI-" directly from VibePad 2.4G Hub USBSerial (0 hotkey conflicts!)
// Adjusts external monitor hardware brightness via dxva2.dll and syncs real % back to OLED.
static class VibePadBright {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Auto)]
  struct PHYSICAL_MONITOR {
    public IntPtr hPhysicalMonitor;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string szPhysicalMonitorDescription;
  }

  delegate bool MonitorEnumProc(IntPtr hMonitor, IntPtr hdcMonitor, IntPtr lprcMonitor, IntPtr dwData);

  [DllImport("user32.dll")] static extern bool EnumDisplayMonitors(IntPtr hdc, IntPtr lprcClip, MonitorEnumProc lpfnEnum, IntPtr dwData);
  [DllImport("dxva2.dll")]  static extern bool GetNumberOfPhysicalMonitorsFromHMONITOR(IntPtr hMonitor, out uint pdwNumberOfPhysicalMonitors);
  [DllImport("dxva2.dll")]  static extern bool GetPhysicalMonitorsFromHMONITOR(IntPtr hMonitor, uint dwPhysicalMonitorArraySize, [Out] PHYSICAL_MONITOR[] pPhysicalMonitorArray);
  [DllImport("dxva2.dll")]  static extern bool GetMonitorBrightness(IntPtr hMonitor, out uint pdwMin, out uint pdwCur, out uint pdwMax);
  [DllImport("dxva2.dll")]  static extern bool SetMonitorBrightness(IntPtr hMonitor, uint dwNewBrightness);
  [DllImport("dxva2.dll")]  static extern bool DestroyPhysicalMonitors(uint dwPhysicalMonitorArraySize, PHYSICAL_MONITOR[] pPhysicalMonitorArray);

  static readonly string LogPath = Path.Combine(Path.GetTempPath(), "vibepad_bright.log");
  static readonly object ddcLock = new object();
  static volatile bool running = true;
  static volatile bool paused  = false;
  static SerialPort activePort = null;
  static int lastKnownBri = -1;
  static DateTime lastAdjust = DateTime.MinValue;
  static NotifyIcon tray;
  static ToolStripMenuItem pauseItem;

  static void Log(string msg) {
    try { File.AppendAllText(LogPath, DateTime.Now.ToString("HH:mm:ss.fff") + " " + msg + Environment.NewLine); } catch { }
  }

  static int AdjustAllMonitors(int delta) {
    int resultBri = -1;
    lock (ddcLock) {
      try {
        EnumDisplayMonitors(IntPtr.Zero, IntPtr.Zero, (hMon, hdc, rect, data) => {
          uint cnt;
          if (GetNumberOfPhysicalMonitorsFromHMONITOR(hMon, out cnt) && cnt > 0) {
            var arr = new PHYSICAL_MONITOR[cnt];
            if (GetPhysicalMonitorsFromHMONITOR(hMon, cnt, arr)) {
              foreach (var pm in arr) {
                uint min = 0, cur = 50, max = 100;
                if (lastKnownBri >= 0 && (DateTime.UtcNow - lastAdjust).TotalMilliseconds < 1500) {
                  cur = (uint)lastKnownBri;
                } else {
                  bool got = GetMonitorBrightness(pm.hPhysicalMonitor, out min, out cur, out max);
                  if (!got) { Thread.Sleep(50); got = GetMonitorBrightness(pm.hPhysicalMonitor, out min, out cur, out max); }
                  if (!got) continue;
                }
                int next = (int)cur + delta;
                if (next < (int)min) next = (int)min;
                if (next > (int)max) next = (int)max;
                bool ok = SetMonitorBrightness(pm.hPhysicalMonitor, (uint)next);
                Log("DDC delta=" + delta + " cur=" + cur + " next=" + next + " ok=" + ok);
                if (ok) {
                  lastKnownBri = next;
                  lastAdjust = DateTime.UtcNow;
                  resultBri = next;
                }
              }
              DestroyPhysicalMonitors(cnt, arr);
            }
          }
          return true;
        }, IntPtr.Zero);
      } catch (Exception ex) { Log("ERR " + ex.Message); }
    }
    if (resultBri >= 0 && tray != null) {
      try { tray.Text = "VibePad 亮度: " + resultBri + "%"; } catch { }
    }
    return resultBri;
  }

  static string FindDonglePort() {
    try {
      using (var s = new ManagementObjectSearcher("SELECT Name, DeviceID FROM Win32_PnPEntity WHERE DeviceID LIKE '%VID_303A&PID_1001&MI_01%'")) {
        foreach (ManagementObject obj in s.Get()) {
          string name = (obj["Name"] ?? "").ToString();
          var m = Regex.Match(name, @"\((COM\d+)\)");
          if (m.Success) return m.Groups[1].Value;
        }
      }
    } catch { }
    return null;
  }

  static void CloseActivePort() {
    var p = activePort;
    activePort = null;
    if (p != null) {
      try { p.Close(); } catch { }
      try { p.Dispose(); } catch { }
    }
  }

  static void SerialLoop() {
    while (running) {
      if (paused) {
        CloseActivePort();
        Thread.Sleep(400);
        continue;
      }
      string portName = FindDonglePort();
      if (portName == null) {
        Thread.Sleep(1500);
        continue;
      }
      try {
        var sp = new SerialPort(portName, 115200, Parity.None, 8, StopBits.One);
        sp.DtrEnable = true;
        sp.RtsEnable = false;
        sp.ReadTimeout = 500;
        sp.WriteTimeout = 500;
        sp.NewLine = "\n";
        sp.Open();
        activePort = sp;
        Log("Connected to " + portName);
        if (tray != null) try { tray.Text = "VibePad 亮度助手 (" + portName + " 已连)"; } catch { }

        while (running && !paused && sp.IsOpen) {
          try {
            string line = sp.ReadLine().Trim();
            if (line == "BRI+") {
              int pct = AdjustAllMonitors(5);
              if (pct >= 0) try { sp.WriteLine("BRI " + pct); } catch { }
            } else if (line == "BRI-") {
              int pct = AdjustAllMonitors(-5);
              if (pct >= 0) try { sp.WriteLine("BRI " + pct); } catch { }
            }
          } catch (TimeoutException) {
            // Normal idle poll
          }
        }
      } catch (Exception ex) {
        Log("Serial " + portName + " err: " + ex.Message);
      } finally {
        CloseActivePort();
      }
      Thread.Sleep(1200);
    }
  }

  class HostForm : Form {
    public HostForm() {
      ShowInTaskbar = false;
      WindowState = FormWindowState.Minimized;
      Opacity = 0;

      var menu = new ContextMenuStrip();
      menu.Items.Add("亮度 +10%", null, (s, e) => AdjustAllMonitors(10));
      menu.Items.Add("亮度 -10%", null, (s, e) => AdjustAllMonitors(-10));
      menu.Items.Add(new ToolStripSeparator());
      pauseItem = new ToolStripMenuItem("暂停串口 (网页改键时点我)");
      pauseItem.Click += (s, e) => {
        paused = !paused;
        pauseItem.Checked = paused;
        pauseItem.Text = paused ? "恢复亮度监听 (已暂停)" : "暂停串口 (网页改键时点我)";
        if (paused) CloseActivePort();
        if (tray != null) tray.Text = paused ? "VibePad 亮度助手 (已暂停)" : "VibePad 亮度助手";
      };
      menu.Items.Add(pauseItem);
      menu.Items.Add("退出 VibePad 亮度助手", null, (s, e) => {
        running = false;
        CloseActivePort();
        tray.Visible = false;
        Application.Exit();
      });

      tray = new NotifyIcon {
        Icon = SystemIcons.Information,
        Text = "VibePad 亮度助手 v1.3.0",
        ContextMenuStrip = menu,
        Visible = true
      };
    }

    protected override void OnFormClosing(FormClosingEventArgs e) {
      running = false;
      CloseActivePort();
      if (tray != null) tray.Visible = false;
      base.OnFormClosing(e);
    }
  }

  [STAThread]
  static void Main() {
    bool createdNew;
    using (var mutex = new Mutex(true, "VibePadBrightSingleton", out createdNew)) {
      if (!createdNew) return;
      Log("Started v1.3.0 Serial DDC/CI Bridge");
      var t = new Thread(SerialLoop) { IsBackground = true };
      t.Start();
      Application.EnableVisualStyles();
      Application.Run(new HostForm());
    }
  }
}
