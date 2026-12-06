using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

// Native Windows DDC/CI brightness daemon for ESP32-VibePad
// Listens to BOTH USB HID Consumer Control Brightness (0x006F / 0x0070 via Raw Input)
// AND Ctrl+Alt+F14 / F15 (via WH_KEYBOARD_LL), then adjusts monitor via dxva2.dll.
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

  [StructLayout(LayoutKind.Sequential)]
  struct KBDLLHOOKSTRUCT {
    public uint   vkCode;
    public uint   scanCode;
    public uint   flags;
    public uint   time;
    public IntPtr dwExtraInfo;
  }

  delegate bool MonitorEnumProc(IntPtr hMonitor, IntPtr hdcMonitor, IntPtr lprcMonitor, IntPtr dwData);
  delegate IntPtr LowLevelKeyboardProc(int nCode, IntPtr wParam, IntPtr lParam);

  [DllImport("user32.dll")] static extern bool EnumDisplayMonitors(IntPtr hdc, IntPtr lprcClip, MonitorEnumProc lpfnEnum, IntPtr dwData);
  [DllImport("dxva2.dll")]  static extern bool GetNumberOfPhysicalMonitorsFromHMONITOR(IntPtr hMonitor, out uint pdwNumberOfPhysicalMonitors);
  [DllImport("dxva2.dll")]  static extern bool GetPhysicalMonitorsFromHMONITOR(IntPtr hMonitor, uint dwPhysicalMonitorArraySize, [Out] PHYSICAL_MONITOR[] pPhysicalMonitorArray);
  [DllImport("dxva2.dll")]  static extern bool GetMonitorBrightness(IntPtr hMonitor, out uint pdwMin, out uint pdwCur, out uint pdwMax);
  [DllImport("dxva2.dll")]  static extern bool SetMonitorBrightness(IntPtr hMonitor, uint dwNewBrightness);
  [DllImport("dxva2.dll")]  static extern bool DestroyPhysicalMonitors(uint dwPhysicalMonitorArraySize, PHYSICAL_MONITOR[] pPhysicalMonitorArray);
  [DllImport("user32.dll")] static extern bool RegisterRawInputDevices(RAWINPUTDEVICE[] pRawInputDevices, uint uiNumDevices, uint cbSize);
  [DllImport("user32.dll")] static extern uint GetRawInputData(IntPtr hRawInput, uint uiCommand, byte[] pData, ref uint pcbSize, uint cbSizeHeader);
  [DllImport("user32.dll")] static extern IntPtr SetWindowsHookEx(int idHook, LowLevelKeyboardProc lpfn, IntPtr hMod, uint dwThreadId);
  [DllImport("user32.dll")] static extern bool UnhookWindowsHookEx(IntPtr hhk);
  [DllImport("user32.dll")] static extern IntPtr CallNextHookEx(IntPtr hhk, int nCode, IntPtr wParam, IntPtr lParam);
  [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vKey);
  [DllImport("kernel32.dll")] static extern IntPtr GetModuleHandle(string lpModuleName);

  const int  WM_INPUT        = 0x00FF;
  const uint RID_INPUT       = 0x10000003;
  const uint RIM_TYPEHID     = 2;
  const uint RIDEV_INPUTSINK = 0x00000100;
  const int  WH_KEYBOARD_LL  = 13;
  const int  WM_KEYDOWN      = 0x0100;
  const int  WM_SYSKEYDOWN   = 0x0104;
  const uint VK_F11          = 0x7A;
  const uint VK_F12          = 0x7B;
  const uint VK_F14          = 0x7D;
  const uint VK_F15          = 0x7E;
  const int  VK_SHIFT        = 0x10;
  const int  VK_CONTROL      = 0x11;
  const int  VK_MENU         = 0x12;

  static readonly string LogPath = Path.Combine(Path.GetTempPath(), "vibepad_bright.log");
  static readonly object ddcLock = new object();
  static int pendingDelta = 0;
  static bool workerRunning = false;
  static int lastKnownBri = -1;
  static DateTime lastAdjust = DateTime.MinValue;
  static LowLevelKeyboardProc hookProc;
  static IntPtr hookId = IntPtr.Zero;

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

  static IntPtr HookCallback(int nCode, IntPtr wParam, IntPtr lParam) {
    if (nCode >= 0 && (wParam == (IntPtr)WM_KEYDOWN || wParam == (IntPtr)WM_SYSKEYDOWN)) {
      var kb = (KBDLLHOOKSTRUCT)Marshal.PtrToStructure(lParam, typeof(KBDLLHOOKSTRUCT));
      bool cas = (GetAsyncKeyState(VK_CONTROL) < 0) && (GetAsyncKeyState(VK_MENU) < 0) && (GetAsyncKeyState(VK_SHIFT) < 0);
      if (kb.vkCode == VK_F14 || (cas && kb.vkCode == VK_F11)) { QueueAdjust(-5); return (IntPtr)1; }
      if (kb.vkCode == VK_F15 || (cas && kb.vkCode == VK_F12)) { QueueAdjust(5);  return (IntPtr)1; }
    }
    return CallNextHookEx(hookId, nCode, wParam, lParam);
  }

  class RawHost : Form {
    public RawHost() {
      ShowInTaskbar = false;
      WindowState = FormWindowState.Minimized;
      Opacity = 0;
    }
    protected override void OnHandleCreated(EventArgs e) {
      base.OnHandleCreated(e);
      var rid = new RAWINPUTDEVICE[1];
      rid[0].usUsagePage = 0x0C; // Consumer Control
      rid[0].usUsage     = 0x01; // Consumer Control device
      rid[0].dwFlags     = RIDEV_INPUTSINK;
      rid[0].hwndTarget  = Handle;
      bool ok = RegisterRawInputDevices(rid, 1, (uint)Marshal.SizeOf(typeof(RAWINPUTDEVICE)));
      Log("RawInput Consumer registered=" + ok);
    }
    protected override void WndProc(ref Message m) {
      if (m.Msg == WM_INPUT) {
        uint sz = 0;
        uint hdrSz = (uint)Marshal.SizeOf(typeof(RAWINPUTHEADER));
        GetRawInputData(m.LParam, RID_INPUT, null, ref sz, hdrSz);
        if (sz > hdrSz + 8) {
          byte[] buf = new byte[sz];
          if (GetRawInputData(m.LParam, RID_INPUT, buf, ref sz, hdrSz) == sz) {
            uint dwType = BitConverter.ToUInt32(buf, 0);
            if (dwType == RIM_TYPEHID) {
              int off = (int)hdrSz + 8; // skip dwSizeHid (4) + dwCount (4)
              int dataLen = (int)sz - off;
              if (dataLen > 0) {
                string hex = BitConverter.ToString(buf, off, Math.Min(dataLen, 16));
                Log("HID_RAW len=" + dataLen + " hex=" + hex);
                // Scan all 16-bit LE values in report for 0x006F (Bright+) or 0x0070 (Bright-)
                for (int i = 0; i + 1 < dataLen; i++) {
                  ushort u = BitConverter.ToUInt16(buf, off + i);
                  if (u == 0x006F) { Log("HID BRI_UP"); QueueAdjust(5); break; }
                  if (u == 0x0070) { Log("HID BRI_DN"); QueueAdjust(-5); break; }
                }
              }
            }
          }
        }
      }
      base.WndProc(ref m);
    }
  }

  [STAThread]
  static void Main() {
    bool createdNew;
    using (var mutex = new System.Threading.Mutex(true, "VibePadBrightSingleton", out createdNew)) {
      if (!createdNew) return;
      hookProc = HookCallback;
      hookId = SetWindowsHookEx(WH_KEYBOARD_LL, hookProc, GetModuleHandle(null), 0);
      Log("Started hookId=" + hookId);
      Application.Run(new RawHost());
      if (hookId != IntPtr.Zero) UnhookWindowsHookEx(hookId);
    }
  }
}
