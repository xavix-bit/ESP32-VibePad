using System;
using System.Drawing;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;

// Native Windows DDC/CI brightness daemon for ESP32-VibePad (v1.3.1)
// Listens to Vendor HID (UsagePage 0xFF00, Usage 0x01) via Windows Raw Input (RIDEV_INPUTSINK)
// Zero COM port conflicts, zero hotkey conflicts, coexists cleanly with WebHID & USB Mic!
static class VibePadBright {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Auto)]
  struct PHYSICAL_MONITOR {
    public IntPtr hPhysicalMonitor;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string szPhysicalMonitorDescription;
  }

  [StructLayout(LayoutKind.Sequential)]
  struct RAWINPUTDEVICE {
    public ushort usUsagePage;
    public ushort usUsage;
    public uint   dwFlags;
    public IntPtr hwndTarget;
  }

  [StructLayout(LayoutKind.Sequential)]
  struct RAWINPUTHEADER {
    public uint   dwType;
    public uint   dwSize;
    public IntPtr hDevice;
    public IntPtr wParam;
  }

  delegate bool MonitorEnumProc(IntPtr hMonitor, IntPtr hdcMonitor, IntPtr lprcMonitor, IntPtr dwData);

  [DllImport("user32.dll")] static extern bool EnumDisplayMonitors(IntPtr hdc, IntPtr lprcClip, MonitorEnumProc lpfnEnum, IntPtr dwData);
  [DllImport("dxva2.dll")]  static extern bool GetNumberOfPhysicalMonitorsFromHMONITOR(IntPtr hMonitor, out uint pdwNumberOfPhysicalMonitors);
  [DllImport("dxva2.dll")]  static extern bool GetPhysicalMonitorsFromHMONITOR(IntPtr hMonitor, uint dwPhysicalMonitorArraySize, [Out] PHYSICAL_MONITOR[] pPhysicalMonitorArray);
  [DllImport("dxva2.dll")]  static extern bool GetMonitorBrightness(IntPtr hMonitor, out uint pdwMin, out uint pdwCur, out uint pdwMax);
  [DllImport("dxva2.dll")]  static extern bool SetMonitorBrightness(IntPtr hMonitor, uint dwNewBrightness);
  [DllImport("dxva2.dll")]  static extern bool DestroyPhysicalMonitors(uint dwPhysicalMonitorArraySize, PHYSICAL_MONITOR[] pPhysicalMonitorArray);
  [DllImport("user32.dll")] static extern bool RegisterRawInputDevices(RAWINPUTDEVICE[] pRawInputDevices, uint uiNumDevices, uint cbSize);
  [DllImport("user32.dll")] static extern uint GetRawInputData(IntPtr hRawInput, uint uiCommand, byte[] pData, ref uint pcbSize, uint cbSizeHeader);

  const int  WM_INPUT        = 0x00FF;
  const uint RID_INPUT       = 0x10000003;
  const uint RIM_TYPEHID     = 2;
  const uint RIDEV_INPUTSINK = 0x00000100;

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
                if (tray != null) try { tray.Text = "VibePad 亮度: " + next + "%"; } catch { }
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
    ThreadPool.QueueUserWorkItem(_ => {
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
        Text = "VibePad 亮度助手 v1.3.1 (WebHID)",
        ContextMenuStrip = menu,
        Visible = true
      };
    }

    protected override void OnHandleCreated(EventArgs e) {
      base.OnHandleCreated(e);
      var rid = new RAWINPUTDEVICE[1];
      rid[0].usUsagePage = 0xFF00; // Vendor HID (VibePad 2.4G Hub)
      rid[0].usUsage     = 0x01;
      rid[0].dwFlags     = RIDEV_INPUTSINK;
      rid[0].hwndTarget  = Handle;
      bool ok = RegisterRawInputDevices(rid, 1, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICE)));
      Log("RawInput Vendor 0xFF00 registered=" + ok);
    }

    protected override void WndProc(ref Message m) {
      if (m.Msg == WM_INPUT) {
        uint sz = 0;
        uint hdrSz = (uint)Marshal.SizeOf(typeof(RAWINPUTHEADER));
        GetRawInputData(m.LParam, RID_INPUT, null, ref sz, hdrSz);
        if (sz > hdrSz + 10) {
          byte[] buf = new byte[sz];
          if (GetRawInputData(m.LParam, RID_INPUT, buf, ref sz, hdrSz) == sz) {
            uint dwType = BitConverter.ToUInt32(buf, 0);
            if (dwType == RIM_TYPEHID) {
              int off = (int)hdrSz + 8; // skip dwSizeHid(4) + dwCount(4)
              // Report layout: [ReportID(1B)] [len(1B)] [payload...]
              int avail = (int)sz - off;
              if (avail >= 3) {
                int len = Math.Min((int)buf[off + 1], avail - 2);
                if (len > 0) {
                  string txt = Encoding.ASCII.GetString(buf, off + 2, len).Trim();
                  if (txt.Contains("BRI+")) { Log("HID BRI+"); QueueAdjust(5); }
                  else if (txt.Contains("BRI-")) { Log("HID BRI-"); QueueAdjust(-5); }
                }
              }
            }
          }
        }
      }
      base.WndProc(ref m);
    }

    protected override void OnFormClosing(FormClosingEventArgs e) {
      if (tray != null) tray.Visible = false;
      base.OnFormClosing(e);
    }
  }

  [STAThread]
  static void Main() {
    bool createdNew;
    using (var mutex = new Mutex(true, "VibePadBrightSingleton", out createdNew)) {
      if (!createdNew) return;
      Log("Started v1.3.1 Vendor HID DDC/CI Bridge");
      Application.EnableVisualStyles();
      Application.Run(new HostForm());
    }
  }
}
