using System;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

// Native Windows DDC/CI brightness tray daemon for ESP32-VibePad (v1.2.9)
// Global hotkeys: Ctrl + Alt + Shift + Up (+5%) / Ctrl + Alt + Shift + Down (-5%)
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
  [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr hWnd, int id, uint fsModifiers, uint vk);
  [DllImport("user32.dll")] static extern bool UnregisterHotKey(IntPtr hWnd, int id);

  const int  WM_HOTKEY   = 0x0312;
  const uint MOD_ALT     = 0x0001;
  const uint MOD_CONTROL = 0x0002;
  const uint MOD_SHIFT   = 0x0004;
  const uint VK_UP       = 0x26;
  const uint VK_DOWN     = 0x28;

  static readonly string LogPath = Path.Combine(Path.GetTempPath(), "vibepad_bright.log");
  static readonly object ddcLock = new object();
  static int pendingDelta = 0;
  static bool workerRunning = false;
  static int lastKnownBri = -1;
  static DateTime lastAdjust = DateTime.MinValue;
  static NotifyIcon tray;

  static void Log(string msg) {
    try { File.AppendAllText(LogPath, DateTime.Now.ToString("HH:mm:ss.fff") + " " + msg + Environment.NewLine); } catch { }
  }

  static void AdjustAllMonitors(int delta) {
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
              } else if (!GetMonitorBrightness(pm.hPhysicalMonitor, out min, out cur, out max)) {
                continue;
              }
              int next = (int)cur + delta;
              if (next < (int)min) next = (int)min;
              if (next > (int)max) next = (int)max;
              bool ok = SetMonitorBrightness(pm.hPhysicalMonitor, (uint)next);
              Log("DDC delta=" + delta + " cur=" + cur + " next=" + next + " ok=" + ok);
              if (ok) {
                lastKnownBri = next;
                lastAdjust = DateTime.UtcNow;
                if (tray != null) {
                  try { tray.Text = "VibePad 亮度: " + next + "%"; } catch { }
                }
              }
            }
            DestroyPhysicalMonitors(cnt, arr);
          }
        }
        return true;
      }, IntPtr.Zero);
    } catch (Exception ex) { Log("ERR " + ex.Message); }
  }

  static void QueueAdjust(int delta) {
    lock (ddcLock) {
      pendingDelta += delta;
      if (workerRunning) return;
      workerRunning = true;
    }
    System.Threading.ThreadPool.QueueUserWorkItem(_ => {
      while (true) {
        int d;
        lock (ddcLock) {
          d = pendingDelta;
          pendingDelta = 0;
          if (d == 0) { workerRunning = false; return; }
        }
        AdjustAllMonitors(d);
      }
    });
  }

  class HostForm : Form {
    public HostForm() {
      ShowInTaskbar = false;
      WindowState = FormWindowState.Minimized;
      Opacity = 0;

      var menu = new ContextMenuStrip();
      menu.Items.Add("亮度 +10%", null, (s, e) => QueueAdjust(10));
      menu.Items.Add("亮度 -10%", null, (s, e) => QueueAdjust(-10));
      menu.Items.Add(new ToolStripSeparator());
      menu.Items.Add("退出 VibePad 亮度助手", null, (s, e) => { tray.Visible = false; Application.Exit(); });

      tray = new NotifyIcon {
        Icon = SystemIcons.Information,
        Text = "VibePad 亮度助手 (Ctrl+Alt+Shift+上下)",
        ContextMenuStrip = menu,
        Visible = true
      };
    }

    protected override void OnHandleCreated(EventArgs e) {
      base.OnHandleCreated(e);
      bool up = RegisterHotKey(Handle, 1, MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_UP);
      bool dn = RegisterHotKey(Handle, 2, MOD_CONTROL | MOD_ALT | MOD_SHIFT, VK_DOWN);
      Log("RegisterHotKey UP=" + up + " DOWN=" + dn);
    }

    protected override void OnFormClosing(FormClosingEventArgs e) {
      UnregisterHotKey(Handle, 1);
      UnregisterHotKey(Handle, 2);
      if (tray != null) tray.Visible = false;
      base.OnFormClosing(e);
    }

    protected override void WndProc(ref Message m) {
      if (m.Msg == WM_HOTKEY) {
        int id = m.WParam.ToInt32();
        Log("WM_HOTKEY id=" + id);
        if (id == 1) QueueAdjust(5);
        else if (id == 2) QueueAdjust(-5);
        return;
      }
      base.WndProc(ref m);
    }
  }

  [STAThread]
  static void Main() {
    bool createdNew;
    using (var mutex = new System.Threading.Mutex(true, "VibePadBrightSingleton", out createdNew)) {
      if (!createdNew) return;
      Log("Started v1.2.9");
      Application.EnableVisualStyles();
      Application.Run(new HostForm());
    }
  }
}
