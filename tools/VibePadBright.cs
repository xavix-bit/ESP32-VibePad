using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Windows.Forms;

static class VibePadBright {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Auto)]
  struct PHYSICAL_MONITOR {
    public IntPtr hPhysicalMonitor;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 128)]
    public string szPhysicalMonitorDescription;
  }

  [StructLayout(LayoutKind.Sequential)]
  struct KBDLLHOOKSTRUCT {
    public uint vkCode;
    public uint scanCode;
    public uint flags;
    public uint time;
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
  [DllImport("user32.dll")] static extern IntPtr SetWindowsHookEx(int idHook, LowLevelKeyboardProc lpfn, IntPtr hMod, uint dwThreadId);
  [DllImport("user32.dll")] static extern bool UnhookWindowsHookEx(IntPtr hhk);
  [DllImport("user32.dll")] static extern IntPtr CallNextHookEx(IntPtr hhk, int nCode, IntPtr wParam, IntPtr lParam);
  [DllImport("kernel32.dll")] static extern IntPtr GetModuleHandle(string lpModuleName);

  const int WH_KEYBOARD_LL = 13;
  const int WM_KEYDOWN     = 0x0100;
  const int WM_SYSKEYDOWN  = 0x0104;
  const uint VK_F14        = 0x7D;
  const uint VK_F15        = 0x7E;

  static readonly string LogPath = Path.Combine(Path.GetTempPath(), "vibepad_bright.log");
  static LowLevelKeyboardProc hookProc;
  static IntPtr hookId = IntPtr.Zero;
  static int lastKnownBri = -1;
  static DateTime lastAdjust = DateTime.MinValue;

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
                Log("GetMonitorBrightness failed");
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
    } catch (Exception ex) {
      Log("ERR " + ex.Message);
    }
  }

  static readonly object ddcLock = new object();
  static int pendingDelta = 0;
  static bool workerRunning = false;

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
      if (kb.vkCode == VK_F14) {
        QueueAdjust(-5);
        return (IntPtr)1;
      } else if (kb.vkCode == VK_F15) {
        QueueAdjust(5);
        return (IntPtr)1;
      }
    }
    return CallNextHookEx(hookId, nCode, wParam, lParam);
  }

  [STAThread]
  static void Main() {
    bool createdNew;
    using (var mutex = new System.Threading.Mutex(true, "VibePadBrightSingleton", out createdNew)) {
      if (!createdNew) return;
      hookProc = HookCallback;
      hookId = SetWindowsHookEx(WH_KEYBOARD_LL, hookProc, GetModuleHandle(null), 0);
      Log("Started hookId=" + hookId);
      Application.Run();
      if (hookId != IntPtr.Zero) UnhookWindowsHookEx(hookId);
    }
  }
}
