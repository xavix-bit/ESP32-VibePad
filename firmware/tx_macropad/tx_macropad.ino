// ============================================================================
// ESP32-VibePad 无线 AI 宏键盘发射端 v1.2.0 (烧录到第 2 块 ESP32-S3-Zero)
//
// ✨ v1.2.0 升级：
//   - 内置设置/OTA 页全面重做为 LuCI / Argon 柔雾玻璃拟态风格（纯 SVG 图标 · 零 Emoji）
//   - 新增 2.4G Wi-Fi 扫描下拉选择列表 (/api/scan)，选网免手敲 SSID！
//   - 修复冷启动 OLED 偶尔未唤醒 + 开机可见青色状态灯闪烁
//   - 保留：WIN/MAC 双系统层、MIC 联动、5 分钟超低功耗休眠、浏览器代拉高速云端 OTA
//
// ⚠️ Arduino IDE 烧录设置：
//   Board: ESP32S3 Dev Module | USB Mode: Hardware CDC and JTAG | Flash Size: 4MB (32Mb)
// ============================================================================

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "ota_config.h"

const char*    FW_VER       = "v1.3.3";
const uint8_t  WIFI_CH      = 6;
const uint16_t PAD_MAGIC    = 0xB66B;
const uint16_t STATUS_MAGIC = 0xC77C;

const int PIN_OLED_SDA = 1;
const int PIN_OLED_SCL = 2;
const int PIN_ENC_A    = 3;
const int PIN_ENC_B    = 4;
const int PIN_ENC_SW   = 5;
const int KEY_PINS[8]  = {6, 7, 8, 9, 10, 11, 12, 13};
const int PIN_RGB      = 21;

const char* KEY_LABELS[8] = {
  "VOICE MIC", "GEMINI", "CLAUDE", "OPENAI",
  "CURSOR", "TERMINAL", "GIT", "ENTER"
};
const char* MODE_LABELS[3] = {"SCROLL", "BRIGHT", "ACTION"};

static constexpr int      GESTURE_STEPS = 20;
static constexpr uint32_t OLED_SLEEP_MS = 60000UL;
static constexpr uint32_t DEEP_IDLE_MS  = 900000UL;

#pragma pack(push, 1)
struct PadPacket {
  uint16_t magic;
  uint16_t seq;
  uint8_t  evType;   // 1=KeyDown, 2=KeyUp, 3=KnobCW, 4=KnobCCW, 5=KnobClick, 6=Left180, 7=Right180, 8=OsSwitch
  uint8_t  keyId;
  uint8_t  knobMode; // 0=SCROLL, 1=BRIGHT, 2=ACTION
  uint8_t  osLayer;  // 0=WIN, 1=MAC
};

struct StatusPacket {
  uint16_t magic;
  uint8_t  brightPct;
  uint8_t  micActive;
};
#pragma pack(pop)

const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
uint16_t padSeq = 0;

Preferences prefs;
WebServer   web(80);
bool        setupMode       = false;
bool        setupWaitRel    = false;
String      wifiSsid        = "";
String      wifiPass        = "";
String      wolMacStr       = "";
String      otaUrl          = "";
size_t      otaTotalBytes   = 0;
size_t      otaWrittenBytes = 0;

// -------------------- 零依赖 0.96" OLED (SSD1306/SSD1315/SH1106) --------------------
uint8_t oledAddr     = 0x3C;
bool    oledFound    = false;
bool    oledSleeping = false;
uint8_t fb[128 * 8];

static const uint8_t FONT5X7[][5] = {
  {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
  {0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},
  {0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1C,0x22,0x41,0x00},
  {0x00,0x41,0x22,0x1C,0x00},{0x14,0x08,0x3E,0x08,0x14},{0x08,0x08,0x3E,0x08,0x08},
  {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
  {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
  {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
  {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
  {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},
  {0x00,0x56,0x36,0x00,0x00},{0x08,0x14,0x22,0x41,0x00},{0x14,0x14,0x14,0x14,0x14},
  {0x00,0x41,0x22,0x14,0x08},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},
  {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
  {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},
  {0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
  {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
  {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
  {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
  {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
  {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
  {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43}
};

void oledCmd(uint8_t c) {
  Wire.beginTransmission(oledAddr); Wire.write(0x00); Wire.write(c); Wire.endTransmission();
}
void oledInit() {
  delay(80); // 冷启动稳压等待，避免上电 I2C 漏识别
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  Wire.setClock(400000);
  for (int tries = 0; tries < 3 && !oledFound; tries++) {
    for (uint8_t a : {(uint8_t)0x3C, (uint8_t)0x3D}) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) { oledAddr = a; oledFound = true; break; }
    }
    if (!oledFound) delay(40);
  }
  if (!oledFound) return;
  const uint8_t seq[] = {
    0xAE, 0xD5, 0x80, 0xA8, 0x3F, 0xD3, 0x00, 0x40, 0x8D, 0x14,
    0x20, 0x02, 0xA1, 0xC8, 0xDA, 0x12, 0x81, 0xAF, 0xD9, 0xF1,
    0xDB, 0x40, 0xA4, 0xA6, 0xAF
  };
  for (uint8_t c : seq) oledCmd(c);
}
void oledFlush() {
  if (!oledFound || oledSleeping) return;
  for (uint8_t p = 0; p < 8; p++) {
    oledCmd(0xB0 + p); oledCmd(0x00); oledCmd(0x10);
    for (int col = 0; col < 128; col += 16) {
      Wire.beginTransmission(oledAddr);
      Wire.write(0x40);
      Wire.write(&fb[p * 128 + col], 16);
      Wire.endTransmission();
    }
  }
}
void fbClear() { memset(fb, 0, sizeof(fb)); }
void fbPx(int x, int y, bool on = true) {
  if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
  if (on) fb[(y >> 3) * 128 + x] |= (1 << (y & 7));
  else    fb[(y >> 3) * 128 + x] &= ~(1 << (y & 7));
}
void fbFill(int x, int y, int w, int h, bool on = true) {
  for (int i = x; i < x + w; i++)
    for (int j = y; j < y + h; j++) fbPx(i, j, on);
}
void fbBox(int x, int y, int w, int h) {
  fbFill(x, y, w, 1, true); fbFill(x, y + h - 1, w, 1, true);
  fbFill(x, y, 1, h, true); fbFill(x + w - 1, y, 1, h, true);
}
void fbChar(int x, int y, char ch, int sc = 1, bool on = true) {
  if (ch >= 'a' && ch <= 'z') ch -= 32;
  if (ch < 32 || ch > 90) ch = ' ';
  const uint8_t* g = FONT5X7[ch - 32];
  for (int c = 0; c < 5; c++)
    for (int r = 0; r < 7; r++)
      if (g[c] & (1 << r)) fbFill(x + c * sc, y + r * sc, sc, sc, on);
}
void fbText(int x, int y, const char* s, int sc = 1, bool on = true) {
  while (*s) { fbChar(x, y, *s++, sc, on); x += 6 * sc; }
}
void fbCenter(int y, const char* s, int sc = 1) {
  int w = (int)strlen(s) * 6 * sc - sc;
  fbText((128 - w) / 2, y, s, sc, true);
}
void fbCenterInv(int y, const char* s, int sc = 1) {
  int w = (int)strlen(s) * 6 * sc - sc;
  fbText((128 - w) / 2, y, s, sc, false);
}
void fbRoundFill(int x, int y, int w, int h, bool on = true) {
  if (w < 3 || h < 3) { fbFill(x, y, w, h, on); return; }
  fbFill(x + 1, y, w - 2, h, on);
  fbFill(x, y + 1, w, h - 2, on);
}
void fbRoundBox(int x, int y, int w, int h) {
  fbFill(x + 1, y, w - 2, 1, true);
  fbFill(x + 1, y + h - 1, w - 2, 1, true);
  fbFill(x, y + 1, 1, h - 2, true);
  fbFill(x + w - 1, y + 1, 1, h - 2, true);
}

// 16x16 极简像素图标 (MSB-first, 每行 2 字节)
static const uint16_t ICO_SUN[16] = {
  0x0180,0x0180,0x2184,0x1008,0x03C0,0x07E0,0x0FF0,0xCFE3,
  0xCFE3,0x0FF0,0x07E0,0x03C0,0x1008,0x2184,0x0180,0x0180
};
static const uint16_t ICO_SCROLL[16] = {
  0x07E0,0x1818,0x2004,0x2184,0x4182,0x4182,0x4182,0x4002,
  0x4002,0x4002,0x4002,0x4002,0x2004,0x2004,0x1818,0x07E0
};
static const uint16_t ICO_LOCK[16] = {
  0x03C0,0x0C30,0x1008,0x1008,0x1008,0x1008,0x3FFC,0x7FFE,
  0x7FFE,0x7E7E,0x7E7E,0x7FFE,0x7E7E,0x7FFE,0x3FFC,0x0000
};
static const uint16_t ICO_PWR[16] = {
  0x0180,0x0180,0x0990,0x1998,0x318C,0x6186,0x6186,0xC183,
  0xC003,0xC003,0x6006,0x6006,0x300C,0x1818,0x0FF0,0x03C0
};
static const uint16_t ICO_WIFI[16] = {
  0x0000,0x07E0,0x3FF8,0x781E,0xE007,0x07E0,0x1FF8,0x381C,
  0x03C0,0x0FF0,0x0C30,0x0000,0x0180,0x03C0,0x0180,0x0000
};
void fbIcon16(int x, int y, const uint16_t bmp[16], bool on = true) {
  for (int r = 0; r < 16; r++) {
    uint16_t row = bmp[r];
    for (int c = 0; c < 16; c++) {
      if (row & (0x8000 >> c)) fbPx(x + c, y + r, on);
    }
  }
}

// 12x18 博朗风格粗体几何大数字 (用于亮度百分比主视觉，告别 5x7 锯齿)
static const uint8_t BIG_SEG[10] = {
  0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F
};
void fbBigDigit(int x, int y, int d) {
  if (d < 0 || d > 9) return;
  uint8_t s = BIG_SEG[d];
  if (s & 0x01) fbFill(x + 2, y,      8, 2, true); // top
  if (s & 0x02) fbFill(x + 10,y + 1,  2, 7, true); // tr
  if (s & 0x04) fbFill(x + 10,y + 10, 2, 7, true); // br
  if (s & 0x08) fbFill(x + 2, y + 16, 8, 2, true); // bot
  if (s & 0x10) fbFill(x,     y + 10, 2, 7, true); // bl
  if (s & 0x20) fbFill(x,     y + 1,  2, 7, true); // tl
  if (s & 0x40) fbFill(x + 2, y + 8,  8, 2, true); // mid
}
void fbBigPct(int x, int y, int val) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%d", constrain(val, 0, 100));
  int cx = x;
  for (int i = 0; buf[i]; i++) { fbBigDigit(cx, y, buf[i] - '0'); cx += 15; }
  // 精致 % 符号
  fbBox(cx + 1, y + 2, 4, 4);
  fbBox(cx + 6, y + 12, 4, 4);
  for (int i = 0; i < 10; i++) fbPx(cx + 9 - i, y + 4 + i, true);
}

// -------------------- 状态与遥测 --------------------
uint8_t  knobMode      = 0;
uint8_t  osLayer       = 0;
int      brightPct     = 70;
bool     micLive       = false;
volatile int syncedBright = -1;
volatile int syncedMic    = -1;
int      gestureAcc    = 0;
uint32_t gestureLastMs = 0;
bool     keyDown[8]    = {false};
uint32_t keyDebMs[8]   = {0};
String   lastAction    = "";
String   toastSub      = "";
uint32_t toastUntilMs  = 0;
int8_t   scrollDir     = 0;
uint32_t scrollDirMs   = 0;
int      holdSetupPct  = 0;
uint32_t lastActMs     = 0;
bool     uiDirty       = true;
bool     briSavePend   = false;
uint32_t briLastAdjMs  = 0;

void showToast(const String& mainTxt, const String& subTxt = "", uint32_t durMs = 1300) {
  lastAction   = mainTxt;
  toastSub     = subTxt;
  toastUntilMs = millis() + durMs;
  uiDirty      = true;
}

void renderOtaProgress(const char* title, int pct) {
  if (!oledFound) return;
  if (oledSleeping) { oledSleeping = false; oledCmd(0xAF); }
  fbClear();
  fbCenter(8, title, 1);
  fbBigPct(pct >= 100 ? 34 : (pct >= 10 ? 42 : 50), 21, pct);
  fbRoundBox(10, 46, 108, 10);
  int fw = (102 * constrain(pct, 0, 100)) / 100;
  if (fw > 0) fbFill(13, 49, fw, 4, true);
  oledFlush();
}

void renderOled() {
  if (!oledFound) return;
  if (oledSleeping) { oledSleeping = false; oledCmd(0xAF); }
  fbClear();

  if (setupMode) {
    fbIcon16(4, 0, ICO_WIFI);
    fbText(24, 4, "SETUP", 1);
    fbText(92, 4, FW_VER, 1);
    fbFill(0, 18, 128, 1, true);
    if (WiFi.status() == WL_CONNECTED) {
      fbCenter(25, WiFi.localIP().toString().c_str(), 1);
      fbCenter(38, "VIBEPAD.LOCAL", 1);
    } else {
      fbCenter(25, "AP: VIBEPAD-SETUP", 1);
      fbCenter(38, "192.168.4.1", 1);
    }
    fbCenter(54, "HOLD KNOB TO EXIT", 1);
    oledFlush();
    return;
  }

  // 1) 极简顶部状态栏 (圆角反白 OS 胶囊 + 麦状态 + 右上 3 格模式指示)
  fbRoundFill(0, 0, 24, 11, true);
  fbText(3, 2, osLayer ? "MAC" : "WIN", 1, false);
  if (micLive) {
    fbRoundBox(28, 0, 26, 11);
    fbText(32, 2, "MIC", 1, true);
  }
  for (int m = 0; m < 3; m++) {
    int mx = 86 + m * 14;
    if (m == knobMode) fbRoundFill(mx, 2, 11, 7, true);
    else               fbFill(mx + 2, 5, 7, 1, true);
  }

  // 2) 长按进无线后台实时进度条 (不再卡死提示)
  if (holdSetupPct > 0) {
    fbCenter(20, "SETUP MODE", 1);
    fbRoundBox(12, 36, 104, 12);
    int fw = (98 * constrain(holdSetupPct, 0, 100)) / 100;
    if (fw > 0) fbFill(15, 39, fw, 6, true);
    fbCenter(54, "KEEP HOLDING...", 1);
    oledFlush();
    return;
  }

  // 3) 按键 / 切换瞬态反白大卡片 (1.3s 后自动退回当前模式主视觉)
  if (toastUntilMs > 0 && (int32_t)(toastUntilMs - millis()) > 0 && !lastAction.isEmpty()) {
    fbRoundFill(6, 18, 116, 28, true);
    int sc = (lastAction.length() <= 8) ? 2 : 1;
    fbCenterInv(sc == 2 ? 25 : 29, lastAction.c_str(), sc);
    if (!toastSub.isEmpty()) fbCenter(52, toastSub.c_str(), 1);
    oledFlush();
    return;
  }

  // 4) 三档专属主视觉仪表盘
  if (knobMode == 1) {
    // BRIGHT: 太阳像素图标 + 12x18 博朗大数字 + 10 格分段刻度仪表条
    fbIcon16(12, 20, ICO_SUN);
    int bx = (brightPct >= 100) ? 40 : (brightPct >= 10 ? 48 : 56);
    fbBigPct(bx, 19, brightPct);
    int segs = (brightPct + 5) / 10;
    for (int s = 0; s < 10; s++) {
      int sx = 9 + s * 11;
      if (s < segs) fbRoundFill(sx, 48, 8, 10, true);
      else          fbRoundBox(sx, 50, 8, 6);
    }
  } else if (knobMode == 2) {
    // ACTION: 左锁头 + 右 WOL 电源 + 底部双向充能条
    fbIcon16(14, 17, ICO_LOCK);
    fbText(10, 36, "LOCK", 1);
    fbIcon16(98, 17, ICO_PWR);
    fbText(97, 36, "WOL", 1);
    fbRoundBox(8, 49, 112, 10);
    fbFill(63, 49, 2, 10, true);
    if (gestureAcc != 0) {
      int half = (52 * min(abs(gestureAcc), GESTURE_STEPS)) / GESTURE_STEPS;
      if (gestureAcc < 0) fbFill(63 - half, 51, half, 6, true);
      else                fbFill(65, 51, half, 6, true);
    }
  } else {
    // SCROLL: 滚轮鼠标图标 + 大号 SCROLL + 拧动方向箭头反馈
    fbIcon16(12, 24, ICO_SCROLL);
    fbText(36, 25, "SCROLL", 2);
    if (scrollDir != 0 && (millis() - scrollDirMs < 450)) {
      fbCenter(52, scrollDir > 0 ? "VVV  DOWN  VVV" : "^^^   UP   ^^^", 1);
    } else {
      fbCenter(52, "PRESS KNOB: MODE", 1);
    }
  }

  oledFlush();
}

void onStatusRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len == sizeof(StatusPacket)) {
    const StatusPacket *st = (const StatusPacket *)data;
    if (st->magic == STATUS_MAGIC) {
      if (st->brightPct <= 100) syncedBright = st->brightPct;
      if (st->micActive <= 1)   syncedMic    = st->micActive;
    }
  }
}

void initEspNow() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect(false);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CH, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);
  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onStatusRecv);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, BROADCAST_MAC, 6);
    peer.channel = WIFI_CH;
    peer.encrypt = false;
    esp_now_add_peer(&peer);
  }
}

void sendPadEvent(uint8_t evType, uint8_t keyId) {
  PadPacket p;
  p.magic    = PAD_MAGIC;
  p.seq      = ++padSeq;
  p.evType   = evType;
  p.keyId    = keyId;
  p.knobMode = knobMode;
  p.osLayer  = osLayer;
  esp_now_send(BROADCAST_MAC, (uint8_t *)&p, sizeof(p));
  delayMicroseconds(600);
  esp_now_send(BROADCAST_MAC, (uint8_t *)&p, sizeof(p));
}

bool parseMac(const String& s, uint8_t mac[6]) {
  unsigned int b[6];
  if (sscanf(s.c_str(), "%x:%x:%x:%x:%x:%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
    if (sscanf(s.c_str(), "%x-%x-%x-%x-%x-%x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) return false;
  }
  for (int i = 0; i < 6; i++) mac[i] = (uint8_t)b[i];
  return true;
}

void triggerWolWake() {
  uint8_t mac[6];
  if (wifiSsid.isEmpty() || !parseMac(wolMacStr, mac)) {
    showToast("SET WOL", "OPEN SETUP", 1600);
    renderOled();
    return;
  }
  showToast("WOL SEND", "CONNECTING", 6000);
  renderOled();

  esp_now_deinit();
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
  for (int i = 0; i < 20 && WiFi.status() != WL_CONNECTED; i++) delay(250);

  if (WiFi.status() == WL_CONNECTED) {
    uint8_t magic[102];
    memset(magic, 0xFF, 6);
    for (int i = 0; i < 16; i++) memcpy(magic + 6 + i * 6, mac, 6);
    WiFiUDP udp;
    IPAddress bcast = WiFi.broadcastIP();
    for (int r = 0; r < 3; r++) {
      udp.beginPacket(bcast, 9);
      udp.write(magic, sizeof(magic));
      udp.endPacket();
      delay(40);
    }
    showToast("WOL SENT", "MAGIC PACKET", 1600);
  } else {
    showToast("WIFI ERR", "CHECK SETUP", 1800);
  }

  initEspNow();
  renderOled();
}

void enterLowPowerSleep() {
  if (oledFound && !oledSleeping) { oledSleeping = true; oledCmd(0xAE); }
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);
  delay(20);

  gpio_wakeup_enable((gpio_num_t)PIN_ENC_SW, GPIO_INTR_LOW_LEVEL);
  gpio_wakeup_enable((gpio_num_t)PIN_ENC_A, digitalRead(PIN_ENC_A) ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  gpio_wakeup_enable((gpio_num_t)PIN_ENC_B, digitalRead(PIN_ENC_B) ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL);
  for (int i = 0; i < 8; i++) gpio_wakeup_enable((gpio_num_t)KEY_PINS[i], GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  esp_light_sleep_start();

  gpio_wakeup_disable((gpio_num_t)PIN_ENC_SW);
  gpio_wakeup_disable((gpio_num_t)PIN_ENC_A);
  gpio_wakeup_disable((gpio_num_t)PIN_ENC_B);
  for (int i = 0; i < 8; i++) gpio_wakeup_disable((gpio_num_t)KEY_PINS[i]);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  gpio_set_intr_type((gpio_num_t)PIN_ENC_SW, GPIO_INTR_DISABLE);
  for (int i = 0; i < 8; i++) gpio_set_intr_type((gpio_num_t)KEY_PINS[i], GPIO_INTR_DISABLE);

  pinMode(PIN_ENC_A,  INPUT_PULLUP);
  pinMode(PIN_ENC_B,  INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  for (int i = 0; i < 8; i++) pinMode(KEY_PINS[i], INPUT_PULLUP);

  initEspNow();
  lastActMs = millis();
  uiDirty = true;
}

String escJsonStr(const String& s) {
  String out;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '\\') out += "\\\\";
    else if (c == '"') out += "\\\"";
    else if ((unsigned char)c >= 0x20) out += c;
  }
  return out;
}

// -------------------- LuCI / Argon 柔雾玻璃内置配网 & 云端 OTA 控制台 --------------------
void enterSetupMode() {
  setupMode = true;
  setupWaitRel = true;
  holdSetupPct = 0;
  esp_now_deinit();
  setCpuFrequencyMhz(160);
  rgbLedWrite(PIN_RGB, 0, 12, 24);

  bool ok = false;
  if (!wifiSsid.isEmpty()) {
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    // 立刻刷新 OLED 提示连接进度，不再卡在旧提示上
    for (int i = 0; i < 54 && WiFi.status() != WL_CONNECTED; i++) {
      if (i % 3 == 0) renderOtaProgress("WIFI CONNECTING", min(95, (i * 100) / 54));
      delay(150);
    }
    ok = (WiFi.status() == WL_CONNECTED);
  }
  if (ok) MDNS.begin("vibepad");
  else { WiFi.mode(WIFI_AP_STA); WiFi.setTxPower(WIFI_POWER_11dBm); WiFi.softAP("VibePad-Setup"); }

  // 2.4G Wi-Fi 扫描接口 (参考 LoveTV，自动去重并按信号强度排序)
  web.on("/api/scan", HTTP_GET, []() {
    int n = WiFi.scanNetworks(false, false);
    String j = "[";
    bool first = true;
    for (int i = 0; i < n; i++) {
      String ss = WiFi.SSID(i);
      if (ss.length() == 0) continue;
      bool dup = false;
      for (int k = 0; k < i; k++) if (WiFi.SSID(k) == ss) { dup = true; break; }
      if (dup) continue;
      if (!first) j += ",";
      first = false;
      j += "{\"s\":\"" + escJsonStr(ss) + "\",\"r\":" + String(WiFi.RSSI(i)) + "}";
    }
    WiFi.scanDelete();
    j += "]";
    web.send(200, "application/json", j);
  });

  web.on("/", HTTP_GET, []() {
    String curIp = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : WiFi.softAPIP().toString();
    String staState = (WiFi.status() == WL_CONNECTED) ? ("已连 " + wifiSsid) : "AP 热点模式";
    String html = R"VPHTML(<!doctype html><html lang="zh-CN" class="dark-theme"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>VibePad 无线后台</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link href="https://fonts.googleapis.com/css2?family=JetBrains+Mono:wght@500;600;700&family=Noto+Sans+SC:wght@400;500;600;700&family=Nunito:wght@600;700;800&display=swap" rel="stylesheet">
<style>
:root,html.dark-theme{--bg:#111111;--card:#1F1F1F;--card2:rgba(255,255,255,.06);--card3:rgba(255,255,255,.10);--elev:#2B2B2B;--bd:rgba(255,255,255,.10);--bd2:rgba(255,255,255,.24);--ink:#FFFFFF;--ink2:rgba(255,255,255,.64);--muted:rgba(255,255,255,.42);--pri:#E55F2E;--pri-hv:#F06D3E;--pri-s:rgba(229,95,46,.15);--ok:#11C468;--ok-s:rgba(17,196,104,.15);--nav:linear-gradient(90deg,#1C365B 0%,#3950AE 53%,#713A7E 100%);--plinth:linear-gradient(180deg,rgba(239,241,255,.09) 0%,rgba(255,255,255,0) 100%);--seg-bg:#C9C9C9;--seg-tx:#111111;--mono:"JetBrains Mono",ui-monospace,Menlo,Consolas,monospace}
html.light-theme{--bg:#ECECEC;--card:#FFFFFF;--card2:rgba(0,0,0,.045);--card3:rgba(0,0,0,.085);--elev:#F4F4F5;--bd:rgba(0,0,0,.09);--bd2:rgba(0,0,0,.22);--ink:#111111;--ink2:rgba(0,0,0,.62);--muted:rgba(0,0,0,.42);--pri:#E55F2E;--pri-hv:#CE4E1F;--pri-s:rgba(229,95,46,.12);--ok:#0E9F54;--ok-s:rgba(14,159,84,.12);--nav:linear-gradient(90deg,#25477A 0%,#455FD1 53%,#7D418C 100%);--plinth:linear-gradient(180deg,#FFFFFF 0%,rgba(255,255,255,0) 100%);--seg-bg:#1F1F1F;--seg-tx:#FFFFFF}
*{box-sizing:border-box}
body{margin:0;min-height:100dvh;font-family:"Nunito","Noto Sans SC","HarmonyOS Sans SC","MiSans","PingFang SC",sans-serif;font-variant-numeric:tabular-nums;background:var(--bg);color:var(--ink);-webkit-font-smoothing:antialiased}
button,input{font-family:inherit;color:inherit}
button{cursor:pointer}
.ic{width:17px;height:17px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round;flex-shrink:0}
.shell{display:flex;min-height:100dvh;padding:16px;gap:16px;max-width:980px;margin:0 auto}
.rail{width:206px;flex-shrink:0;background:var(--card);border:1px solid var(--bd);border-radius:14px;padding:18px 12px 14px;display:flex;flex-direction:column}
.wm{text-align:center;font-size:20px;font-weight:800;letter-spacing:-.03em;padding:2px 0 16px}
.wm span{color:var(--pri)}
.dev-box{padding:11px 12px;border-radius:11px;background:var(--card2);border:1px solid var(--bd);margin-bottom:14px}
.dev-box b{display:block;font-size:12.5px}
.dev-box span{display:block;font-size:11px;color:var(--ok);font-family:var(--mono);margin-top:3px}
.navs{display:flex;flex-direction:column;gap:4px;flex:1}
.nav{width:100%;height:40px;padding:0 12px;border-radius:10px;border:none;background:transparent;color:var(--ink2);font-size:13px;font-weight:700;display:flex;align-items:center;gap:10px;text-align:left;transition:.15s}
.nav:hover{background:var(--card2);color:var(--ink)}
.nav.active{background:var(--nav);color:#FFFFFF}
.foot{padding-top:12px;border-top:1px solid var(--bd);display:flex;flex-direction:column;gap:6px}
.ver{text-align:center;font-size:11px;color:var(--muted);font-family:var(--mono);padding-top:4px}
.main{flex:1;min-width:0;display:flex;flex-direction:column;gap:14px}
.topbar{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:6px 4px}
.topbar h2{margin:0;font-size:20px;font-weight:800;letter-spacing:-.02em}
.tools{display:flex;gap:8px;align-items:center}
.rbtn{width:36px;height:36px;border-radius:999px;border:1px solid var(--bd);background:var(--card);color:var(--ink2);display:inline-flex;align-items:center;justify-content:center}
.rbtn:hover{color:var(--ink);border-color:var(--bd2)}
.pane{display:none}.pane.active{display:block;animation:up .16s ease}
@keyframes up{from{opacity:0;transform:translateY(4px)}to{opacity:1;transform:none}}
.card{background:var(--card);border:1px solid var(--bd);border-radius:16px;padding:20px}
.plinth{border-radius:14px;background:var(--plinth);padding:18px;border:1px solid var(--bd);margin-bottom:14px}
.vgrid{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:8px}
.vnum{font-family:var(--mono);font-size:22px;font-weight:700}
.tag{font-family:var(--mono);font-size:11px;font-weight:700;padding:3px 9px;border-radius:6px;background:var(--card2);color:var(--ink2);border:1px solid var(--bd)}
.tag.ok{background:var(--ok-s);color:var(--ok);border-color:rgba(17,196,104,.3)}
.tag.new{background:var(--pri-s);color:var(--pri);border-color:rgba(229,95,46,.35)}
label{display:block;font-size:12px;font-weight:700;color:var(--ink2);margin:14px 0 6px}
label:first-of-type{margin-top:0}
input[type=text],input[type=password]{width:100%;height:42px;padding:0 13px;border-radius:10px;border:1px solid var(--bd2);background:var(--elev);font-size:13.5px;outline:none}
input:focus{border-color:var(--pri)}
.pw-wrap{position:relative}.pw-wrap input{padding-right:42px}
.pw-eye{position:absolute;right:6px;top:6px;width:30px;height:30px;border:none;background:transparent;color:var(--muted);display:flex;align-items:center;justify-content:center;border-radius:8px}
.row{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.btn{height:40px;padding:0 20px;border-radius:999px;border:none;background:var(--pri);color:#fff;font-weight:700;font-size:13px;display:inline-flex;align-items:center;justify-content:center;gap:6px;transition:.15s;white-space:nowrap}
.btn:hover{background:var(--pri-hv)}
.btn:disabled{opacity:.5;cursor:not-allowed}
.btn.sec{background:var(--card2);color:var(--ink);border:1px solid var(--bd)}
.btn.sec:hover{border-color:var(--bd2);background:var(--card3)}
.btn.ok{background:var(--ok)}
.btn.sm{height:34px;padding:0 14px;font-size:12.5px}
.muted{font-size:12.5px;color:var(--ink2);line-height:1.6}
.prog{display:none;margin-top:14px}.prog.show{display:block}
.pbar{height:8px;border-radius:99px;background:var(--card2);overflow:hidden;border:1px solid var(--bd)}
.pfill{height:100%;width:0%;background:var(--pri);border-radius:99px;transition:width .18s}
.ptxt{display:flex;justify-content:space-between;font-size:12px;color:var(--ink2);font-family:var(--mono);margin-top:6px}
.wlist{margin:10px 0 4px;display:grid;gap:6px;max-height:220px;overflow-y:auto}
.witem{display:flex;align-items:center;justify-content:space-between;padding:10px 13px;border-radius:10px;background:var(--card2);border:1px solid var(--bd);cursor:pointer;font-size:13px}
.witem:hover{border-color:var(--pri);background:var(--pri-s)}
.witem.cur{border-color:var(--ok);background:var(--ok-s)}
.dropzone{border:1.5px dashed var(--bd2);border-radius:12px;padding:18px;text-align:center;background:var(--card2);cursor:pointer;display:block}
.dropzone:hover{border-color:var(--pri);background:var(--pri-s)}
.dropzone input{display:none}
details{margin-top:14px}
summary{font-size:12.5px;font-weight:700;color:var(--muted);cursor:pointer;user-select:none}
.tip{margin-top:14px;padding:12px 14px;border-radius:11px;background:var(--card2);border:1px solid var(--bd);font-size:12.5px;color:var(--ink2);line-height:1.65}
.tip code{font-family:var(--mono);background:var(--elev);padding:1px 6px;border-radius:5px;border:1px solid var(--bd)}
.toast{position:fixed;bottom:20px;left:50%;transform:translateX(-50%) translateY(14px);background:#2B2B2B;color:#fff;padding:10px 18px;border-radius:12px;font-size:13px;font-weight:600;opacity:0;pointer-events:none;transition:.2s;z-index:99;border:1px solid rgba(255,255,255,.14)}
.toast.show{opacity:1;transform:translateX(-50%) translateY(0)}
@media(max-width:740px){
  .shell{flex-direction:column;padding:12px}
  .rail{width:100%;padding:12px}
  .wm{padding:0 0 10px}
  .dev-box,.foot{display:none}
  .navs{flex-direction:row}
  .nav{justify-content:center;padding:0 8px}
}
</style></head><body><div class="shell">

<aside class="rail">
  <div class="wm">Vibe<span>Pad</span></div>
  <div class="dev-box"><b>)VPHTML" + staState + R"VPHTML(</b><span>)VPHTML" + curIp + R"VPHTML(</span></div>
  <nav class="navs">
    <button class="nav active" data-t="ota" onclick="goTab('ota')"><svg class="ic" viewBox="0 0 24 24"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg>无线升级</button>
    <button class="nav" data-t="wifi" onclick="goTab('wifi')"><svg class="ic" viewBox="0 0 24 24"><path d="M5 12.55a11 11 0 0 1 14.08 0"/><path d="M8.53 16.11a6 6 0 0 1 6.95 0"/><line x1="12" y1="20" x2="12.01" y2="20"/></svg>Wi-Fi 配网</button>
    <button class="nav" data-t="wol" onclick="goTab('wol')"><svg class="ic" viewBox="0 0 24 24"><path d="M18.36 6.64a9 9 0 1 1-12.73 0"/><line x1="12" y1="2" x2="12" y2="12"/></svg>WOL 开机</button>
  </nav>
  <div class="foot">
    <button class="nav" onclick="toggleTheme()"><svg class="ic" viewBox="0 0 24 24"><circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.93 4.93l1.41 1.41M17.66 17.66l1.41 1.41M2 12h2M20 12h2M4.93 19.07l1.41-1.41M17.66 6.34l1.41-1.41"/></svg>深浅色</button>
    <div class="ver">Macropad )VPHTML" + String(FW_VER) + R"VPHTML(</div>
  </div>
</aside>

<main class="main">
  <div class="topbar">
    <h2 id="pageTitle">固件无线升级</h2>
    <div class="tools">
      <button class="rbtn" onclick="toggleTheme()" title="切换深浅色"><svg class="ic" viewBox="0 0 24 24"><path d="M21 12.79A9 9 0 1 1 11.21 3 7 7 0 0 0 21 12.79z"/></svg></button>
      <button class="btn sec sm" onclick="exitSetup()">回到键盘模式</button>
    </div>
  </div>

  <!-- Tab 1: 无线 OTA -->
  <div class="pane active" id="p-ota">
    <div class="card">
      <div class="plinth">
        <div class="vgrid">
          <div><div class="muted">当前固件</div><div class="vnum">)VPHTML" + String(FW_VER) + R"VPHTML(</div></div>
          <span class="tag" id="otaBadge">检查中</span>
          <div style="text-align:right"><div class="muted">云端最新</div><div class="vnum" id="cloudVer">--</div></div>
        </div>
        <div class="muted" id="otaNote">正在自动查询云端版本...</div>
      </div>
      <div class="row">
        <button id="otaGo" class="btn ok" style="flex:1;display:none" onclick="startCloudOta()">一键云端无线升级</button>
        <button class="btn sec" style="flex:1" onclick="checkCloud()">重新检查</button>
      </div>
      <div class="prog" id="otaProg">
        <div class="pbar"><div class="pfill" id="otaFill"></div></div>
        <div class="ptxt"><span id="otaStep">准备传输</span><span id="otaPct">0%</span></div>
      </div>
      <details>
        <summary>高级地址与本地 .bin 手动升级</summary>
        <label>云端 version.json 地址</label>
        <div class="row">
          <input type="text" id="otaUrl" value=")VPHTML" + otaUrl + R"VPHTML(" placeholder="https://your-domain.example/version.json" style="flex:1">
          <button class="btn sec sm" onclick="saveFields({ota:gid('otaUrl').value.trim()},false)">保存</button>
        </div>
        <label>本地 .bin 固件上传</label>
        <label class="dropzone">
          <input type="file" id="binFile" accept=".bin" onchange="uploadLocalBin(this.files[0])">
          <div style="font-weight:700;font-size:13.5px">点击选择本地 tx_macropad.bin</div>
          <div class="muted" style="margin-top:3px">选中后即刻推送升级，进度与屏幕同步</div>
        </label>
      </details>
    </div>
  </div>

  <!-- Tab 2: Wi-Fi 配网 -->
  <div class="pane" id="p-wifi">
    <div class="card">
      <div class="row" style="justify-content:space-between;margin-bottom:8px">
        <span class="tag">)VPHTML" + staState + R"VPHTML(</span>
        <button class="btn sec sm" id="scanBtn" onclick="scanWifi()">扫描 2.4G Wi-Fi</button>
      </div>
      <div id="wList" class="wlist"></div>
      <label>Wi-Fi 名称 (SSID)</label>
      <input type="text" id="ssid" value=")VPHTML" + wifiSsid + R"VPHTML(" placeholder="点上方扫描直接选择，或手动输入">
      <label>Wi-Fi 密码</label>
      <div class="pw-wrap">
        <input type="password" id="pass" value=")VPHTML" + wifiPass + R"VPHTML(" placeholder="输入 Wi-Fi 密码">
        <button type="button" class="pw-eye" onclick="togglePw()" aria-label="显示密码"><svg class="ic" viewBox="0 0 24 24"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/></svg></button>
      </div>
      <div class="row" style="margin-top:16px">
        <button class="btn" style="flex:1" onclick="saveFields({ssid:gid('ssid').value.trim(),pass:gid('pass').value},true)">保存并重启连网</button>
      </div>
    </div>
  </div>

  <!-- Tab 3: WOL 远程开机 -->
  <div class="pane" id="p-wol">
    <div class="card">
      <label>目标电脑有线网卡 MAC 地址（ACTION 右旋 180° 触发）</label>
      <input type="text" id="mac" value=")VPHTML" + wolMacStr + R"VPHTML(" placeholder="AA:BB:CC:DD:EE:FF" oninput="fmtMac(this)" style="font-family:var(--mono);letter-spacing:.05em">
      <div class="row" style="margin-top:14px">
        <button class="btn" style="flex:1" onclick="saveFields({mac:gid('mac').value.trim()},false)">保存 MAC</button>
        <button class="btn sec" style="flex:1" onclick="testWol()">立即测试发送</button>
      </div>
      <div class="tip">
        <b>查看电脑 MAC 地址：</b>Windows 终端输入 <code>ipconfig /all</code>，复制有线网卡「物理地址」粘贴即可（支持横杠或冒号，自动格式化）。主板 BIOS 需开启 Wake on LAN。
      </div>
    </div>
  </div>
</main>

</div><div class="toast" id="toast"></div>
<script>
const CUR_VER=')VPHTML" + String(FW_VER) + R"VPHTML(';
const CUR_SSID=')VPHTML" + escJsonStr(wifiSsid) + R"VPHTML(';
const TITLES={ota:'固件无线升级',wifi:'2.4G Wi-Fi 配网',wol:'WOL 局域网开机'};
const gid=id=>document.getElementById(id);
let binUrl='';

function toggleTheme(){
  const l=document.documentElement.classList.toggle('light-theme');
  document.documentElement.classList.toggle('dark-theme',!l);
  localStorage.setItem('vp_l_theme',l?'light':'dark');
}
if(localStorage.getItem('vp_l_theme')==='light'){document.documentElement.classList.remove('dark-theme');document.documentElement.classList.add('light-theme');}
function toast(m){const t=gid('toast');t.textContent=m;t.classList.add('show');clearTimeout(window._t);window._t=setTimeout(()=>t.classList.remove('show'),2400);}
function goTab(k){
  document.querySelectorAll('.pane').forEach(e=>e.classList.toggle('active',e.id==='p-'+k));
  document.querySelectorAll('.nav[data-t]').forEach(e=>e.classList.toggle('active',e.dataset.t===k));
  gid('pageTitle').textContent=TITLES[k]||'无线后台';
  if(k==='wifi'&&!gid('wList').children.length) scanWifi();
}
function togglePw(){const i=gid('pass');i.type=i.type==='password'?'text':'password';}
function fmtMac(el){
  let v=el.value.toUpperCase().replace(/[^0-9A-F]/g,'').slice(0,12);
  let out=v.match(/.{1,2}/g);
  el.value=out?out.join(':'):v;
}
async function saveFields(obj,reboot){
  const p=new URLSearchParams();
  Object.entries(obj).forEach(([k,v])=>p.append(k,v));
  if(reboot) p.append('reboot','1');
  try{
    const r=await fetch('/api/save',{method:'POST',body:p});
    toast(r.ok?(reboot?'已保存，键盘正在重启...':'已保存生效'):'保存失败');
  }catch(e){toast('请求失败：'+e.message);}
}
async function testWol(){
  const mac=gid('mac').value.trim();
  if(mac.length<17) return toast('请先输入完整的 12 位 MAC 地址');
  await saveFields({mac},false);
  try{
    const r=await fetch('/api/wol',{method:'POST'});
    toast(r.ok?'已向局域网广播 WOL 魔术包':await r.text());
  }catch(e){toast('发送失败：'+e.message);}
}
async function exitSetup(){toast('正在重启回到无线键盘模式...');fetch('/api/exit',{method:'POST'}).catch(()=>{});}
async function scanWifi(){
  const btn=gid('scanBtn'),listEl=gid('wList');
  btn.disabled=true;btn.textContent='扫描中...';
  try{
    const list=await (await fetch('/api/scan')).json();
    list.sort((a,b)=>b.r-a.r);
    listEl.innerHTML=list.length?list.map(w=>{
      const cur=w.s===CUR_SSID?' cur':'';
      const sig=w.r>-60?'强':w.r>-75?'良':'弱';
      return `<div class="witem${cur}" onclick="pickWifi('${w.s.replace(/'/g,"\\'")}')"><b>${w.s}${cur?' (当前)':''}</b><span class="tag">${sig} ${w.r}dBm</span></div>`;
    }).join(''):'<div class="muted">未搜到 2.4G Wi-Fi</div>';
  }catch(e){listEl.innerHTML='<div class="muted">扫描失败，请重试</div>';}
  btn.disabled=false;btn.textContent='重新扫描';
}
function pickWifi(s){gid('ssid').value=s;gid('pass').focus();toast('已选择 '+s);}
async function checkCloud(){
  const u=gid('otaUrl').value.trim(),b=gid('otaBadge');
  if(!u){b.textContent='未配置地址';gid('otaNote').textContent='请在下方高级设置填入 version.json 地址';return;}
  b.className='tag';b.textContent='检查中';
  try{
    const d=await (await fetch(u+'?t='+Date.now())).json();
    binUrl=d.macropadUrl||d.url||'';
    gid('cloudVer').textContent=d.version||'--';
    gid('otaNote').textContent=(d.notes||'最新稳定版')+(d.builtAt?'  '+d.builtAt:'');
    const hasNew=d.version&&d.version!==CUR_VER;
    b.className='tag '+(hasNew?'new':'ok');
    b.textContent=hasNew?'发现新版本':'已是最新';
    gid('otaGo').style.display=binUrl?'inline-flex':'none';
    gid('otaGo').textContent=hasNew?('一键升级到 '+d.version):('重新刷入 '+d.version);
  }catch(e){
    b.className='tag';b.textContent='离线';
    gid('otaNote').textContent='若当前为 AP 热点模式，请先切到「Wi-Fi 配网」连上家里网络。';
  }
}
function pushBlob(blob){
  return new Promise((res,rej)=>{
    const prog=gid('otaProg'),fill=gid('otaFill'),step=gid('otaStep'),pct=gid('otaPct');
    prog.classList.add('show');step.textContent='正在写入键盘 Flash...';
    const fd=new FormData();fd.append('fw',blob,'tx_macropad.bin');
    const xhr=new XMLHttpRequest();
    xhr.open('POST','/ota?size='+blob.size);
    xhr.upload.onprogress=e=>{if(e.lengthComputable){const p=Math.round(e.loaded*100/e.total);fill.style.width=p+'%';pct.textContent=p+'%';}};
    xhr.onload=()=>{if(xhr.status===200){fill.style.width='100%';pct.textContent='100%';step.textContent='升级完成，键盘正在重启...';setTimeout(()=>{fill.style.background='var(--ok)';step.textContent='升级成功，键盘已回到 2.4G 无线模式（可关闭本页）';},3000);res();}else rej(new Error(xhr.responseText||'HTTP '+xhr.status));};
    xhr.onerror=()=>rej(new Error('传输中断'));
    xhr.send(fd);
  });
}
async function startCloudOta(){
  if(!binUrl) return;
  const btn=gid('otaGo');btn.disabled=true;
  gid('otaProg').classList.add('show');gid('otaStep').textContent='浏览器拉取云端固件...';gid('otaFill').style.width='15%';gid('otaPct').textContent='15%';
  try{
    const resp=await fetch(binUrl+'?t='+Date.now());
    if(!resp.ok) throw new Error('HTTP '+resp.status);
    await pushBlob(await resp.blob());
    toast('升级完成，即将重启回到无线模式');
  }catch(e){toast('升级失败：'+e.message);btn.disabled=false;}
}
async function uploadLocalBin(f){if(!f) return;try{await pushBlob(f);toast('本地固件升级完成，正在重启');}catch(e){toast('上传失败：'+e.message);}}
checkCloud();
</script></body></html>)VPHTML";
    web.send(200, "text/html", html);
  });

  web.on("/api/save", HTTP_POST, []() {
    if (web.hasArg("ssid")) { wifiSsid  = web.arg("ssid"); prefs.putString("ssid", wifiSsid); }
    if (web.hasArg("pass")) { wifiPass  = web.arg("pass"); prefs.putString("pass", wifiPass); }
    if (web.hasArg("mac"))  { wolMacStr = web.arg("mac");  prefs.putString("mac",  wolMacStr); }
    if (web.hasArg("ota") && web.arg("ota").length() > 0) { otaUrl = web.arg("ota"); prefs.putString("ota", otaUrl); }
    bool reboot = web.hasArg("reboot") && web.arg("reboot") == "1";
    web.send(200, "application/json", "{\"ok\":true}");
    if (reboot) { delay(500); ESP.restart(); }
  });

  web.on("/api/wol", HTTP_POST, []() {
    uint8_t mac[6];
    if (!parseMac(wolMacStr, mac)) { web.send(400, "text/plain", "MAC 格式无效"); return; }
    if (WiFi.status() != WL_CONNECTED) { web.send(400, "text/plain", "请先连接家里 2.4G Wi-Fi"); return; }
    uint8_t magic[102];
    memset(magic, 0xFF, 6);
    for (int i = 0; i < 16; i++) memcpy(magic + 6 + i * 6, mac, 6);
    WiFiUDP udp;
    IPAddress bcast = WiFi.broadcastIP();
    for (int r = 0; r < 3; r++) {
      udp.beginPacket(bcast, 9);
      udp.write(magic, sizeof(magic));
      udp.endPacket();
      delay(35);
    }
    web.send(200, "text/plain", "OK");
  });

  web.on("/api/exit", HTTP_POST, []() {
    web.send(200, "text/plain", "BYE");
    delay(400);
    ESP.restart();
  });

  web.on("/save", HTTP_POST, []() {
    wifiSsid  = web.arg("ssid");
    wifiPass  = web.arg("pass");
    wolMacStr = web.arg("mac");
    String ou = web.arg("ota");
    if (ou.length() > 0) otaUrl = ou;
    prefs.putString("ssid", wifiSsid);
    prefs.putString("pass", wifiPass);
    prefs.putString("mac",  wolMacStr);
    prefs.putString("ota",  otaUrl);
    web.send(200, "text/html", "<meta charset='utf-8'><h3>已保存，正在重启...</h3>");
    delay(600);
    ESP.restart();
  });

  web.on("/ota", HTTP_POST,
    []() { web.send(200, "text/plain", Update.hasError() ? "OTA FAILED" : "OTA OK"); delay(600); ESP.restart(); },
    []() {
      HTTPUpload& up = web.upload();
      if (up.status == UPLOAD_FILE_START) {
        otaTotalBytes = (size_t)web.arg("size").toInt();
        otaWrittenBytes = 0;
        renderOtaProgress("CLOUD OTA", 0);
        Update.begin(otaTotalBytes > 0 ? otaTotalBytes : UPDATE_SIZE_UNKNOWN);
      } else if (up.status == UPLOAD_FILE_WRITE) {
        Update.write(up.buf, up.currentSize);
        otaWrittenBytes += up.currentSize;
        if (otaTotalBytes > 0) {
          static int lastP = -1;
          int p = (int)((otaWrittenBytes * 100UL) / otaTotalBytes);
          if (p != lastP && (p % 5 == 0 || p == 100)) { lastP = p; renderOtaProgress("CLOUD OTA", p); }
        }
      } else if (up.status == UPLOAD_FILE_END) {
        Update.end(true);
        renderOtaProgress("OTA DONE!", 100);
      }
    }
  );

  web.begin();
  renderOled();
}

// -------------------- EC11 硬件中断四倍频解码 + 抗抖状态机 --------------------
volatile uint8_t encPrev = 0;
volatile int8_t  encAcc  = 0;
bool     swStable    = true;
bool     swRawPrev   = true;
uint32_t swRawChgMs  = 0;
uint32_t swDownMs    = 0;
bool     swLongFired = false;
bool     clickPend   = false;
uint32_t clickUpMs   = 0;

static const DRAM_ATTR int8_t QDEC[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};

static void IRAM_ATTR onEncEdge() {
  uint8_t cur = ((uint8_t)((REG_READ(GPIO_IN_REG) >> PIN_ENC_A) & 1) << 1) |
                 (uint8_t)((REG_READ(GPIO_IN_REG) >> PIN_ENC_B) & 1);
  if (cur != encPrev) {
    encAcc += QDEC[(encPrev << 2) | cur];
    encPrev = cur;
  }
}

void setup() {
  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  rgbLedWrite(PIN_RGB, 0, 14, 24); // 开机可见青色启动指示

  prefs.begin("vibepad", false);
  wifiSsid  = prefs.getString("ssid", "");
  wifiPass  = prefs.getString("pass", "");
  wolMacStr = prefs.getString("mac",  "");
  otaUrl    = prefs.getString("ota",  DEFAULT_OTA_URL);
  if (otaUrl.isEmpty() && strlen(DEFAULT_OTA_URL) > 0) otaUrl = DEFAULT_OTA_URL;
  brightPct = constrain(prefs.getInt("briPct", 70), 0, 100);
  osLayer   = prefs.getUChar("os", 0) ? 1 : 0;

  pinMode(PIN_ENC_A,  INPUT_PULLUP);
  pinMode(PIN_ENC_B,  INPUT_PULLUP);
  pinMode(PIN_ENC_SW, INPUT_PULLUP);
  for (int i = 0; i < 8; i++) pinMode(KEY_PINS[i], INPUT_PULLUP);
  encPrev = ((uint8_t)digitalRead(PIN_ENC_A) << 1) | (uint8_t)digitalRead(PIN_ENC_B);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncEdge, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncEdge, CHANGE);

  oledInit();
  initEspNow();

  lastActMs = millis();
  renderOled();
  delay(160);
  rgbLedWrite(PIN_RGB, 0, 0, 0);
}

void loop() {
  uint32_t now = millis();

  if (setupMode) {
    web.handleClient();
    static bool shownStaIp = false;
    if (!shownStaIp && WiFi.status() == WL_CONNECTED) {
      shownStaIp = true;
      MDNS.begin("vibepad");
      renderOled();
    }
    bool low = (digitalRead(PIN_ENC_SW) == LOW);
    if (setupWaitRel) {
      if (!low) { setupWaitRel = false; swDownMs = 0; }
    } else if (low) {
      if (swDownMs == 0) swDownMs = now;
      else if (now - swDownMs > 2000) ESP.restart();
    } else {
      swDownMs = 0;
    }
    delay(2);
    return;
  }

  int sb = syncedBright;
  if (sb >= 0) {
    syncedBright = -1;
    brightPct = constrain(sb, 0, 100);
    lastActMs = now;
    if (knobMode == 1) uiDirty = true;
  }
  int sm = syncedMic;
  if (sm >= 0) {
    syncedMic = -1;
    bool nextMic = (sm == 1);
    if (nextMic != micLive) {
      micLive = nextMic;
      if (!oledSleeping) uiDirty = true;
    }
  }

  int8_t acc = encAcc;
  if (acc >= 2 || acc <= -2) {
    bool cw = (acc > 0);
    encAcc = 0;
    lastActMs = now;
    if (knobMode == 2) {
      if ((cw && gestureAcc < 0) || (!cw && gestureAcc > 0)) gestureAcc = 0;
      gestureAcc += cw ? 1 : -1;
      gestureLastMs = now;
      if (gestureAcc <= -GESTURE_STEPS) {
        gestureAcc = 0;
        sendPadEvent(6, 0);
        showToast(osLayer ? "LOCK MAC" : "LOCK WIN", "ACTION LEFT", 1400);
      } else if (gestureAcc >= GESTURE_STEPS) {
        gestureAcc = 0;
        sendPadEvent(7, 0);
        triggerWolWake();
      }
    } else {
      sendPadEvent(cw ? 3 : 4, 0);
      if (knobMode == 0) {
        scrollDir = cw ? 1 : -1;
        scrollDirMs = now;
        toastUntilMs = 0;
      } else {
        brightPct = constrain(brightPct + (cw ? 5 : -5), 0, 100);
        briSavePend = true;
        briLastAdjMs = now;
        toastUntilMs = 0;
      }
    }
    uiDirty = true;
  }

  if (scrollDir != 0 && (now - scrollDirMs > 460)) {
    scrollDir = 0;
    uiDirty = true;
  }
  if (toastUntilMs > 0 && (int32_t)(now - toastUntilMs) >= 0) {
    toastUntilMs = 0;
    uiDirty = true;
  }

  if (briSavePend && (now - briLastAdjMs > 1200)) {
    briSavePend = false;
    prefs.putInt("briPct", brightPct);
  }
  if (gestureAcc != 0 && (now - gestureLastMs > 1500)) {
    gestureAcc = 0;
    uiDirty = true;
  }

  bool swRaw = digitalRead(PIN_ENC_SW);
  if (swRaw != swRawPrev) { swRawPrev = swRaw; swRawChgMs = now; }
  uint32_t debLim = (swRaw == LOW) ? 20 : 60;
  if (swRaw != swStable && (now - swRawChgMs >= debLim)) {
    swStable = swRaw;
    if (swStable == LOW) {
      swDownMs = now;
      swLongFired = false;
      holdSetupPct = 0;
    } else {
      if (holdSetupPct > 0) { holdSetupPct = 0; uiDirty = true; }
      if (!swLongFired && (now - swDownMs > 25)) {
        if (clickPend && (now - clickUpMs <= 280)) {
          clickPend = false;
          osLayer = osLayer ? 0 : 1;
          prefs.putUChar("os", osLayer);
          gestureAcc = 0;
          sendPadEvent(8, 0);
          showToast(osLayer ? "MACOS" : "WINDOWS", "OS LAYER", 1300);
          lastActMs = now;
        } else {
          clickPend = true;
          clickUpMs = now;
        }
      }
    }
  }
  if (swStable == LOW && !swLongFired) {
    uint32_t held = now - swDownMs;
    if (held >= 1500) {
      swLongFired = true;
      clickPend = false;
      holdSetupPct = 0;
      enterSetupMode();
      return;
    } else if (held >= 350) {
      int p = (int)(((held - 350) * 100UL) / 1150UL);
      if (abs(p - holdSetupPct) >= 8 || holdSetupPct == 0) {
        holdSetupPct = max(5, p);
        uiDirty = true;
      }
    }
  }

  if (clickPend && (now - clickUpMs > 280)) {
    clickPend = false;
    knobMode = (knobMode + 1) % 3;
    gestureAcc = 0;
    sendPadEvent(5, 0);
    toastUntilMs = 0;
    lastActMs = now;
    uiDirty = true;
  }

  for (int i = 0; i < 8; i++) {
    bool pressed = (digitalRead(KEY_PINS[i]) == LOW);
    if (pressed != keyDown[i] && (now - keyDebMs[i] > 25)) {
      keyDebMs[i] = now;
      keyDown[i] = pressed;
      sendPadEvent(pressed ? 1 : 2, i + 1);
      if (pressed) showToast(KEY_LABELS[i], String("KEY ") + String(i + 1), 1200);
      lastActMs = now;
      uiDirty = true;
    }
  }

  // 备用进入无线后台组合键：同时长按 KEY 1 + KEY 8 两秒
  static uint32_t comboMs = 0;
  if (keyDown[0] && keyDown[7]) {
    if (comboMs == 0) comboMs = now;
    else if (now - comboMs >= 2000) {
      comboMs = 0;
      enterSetupMode();
      return;
    }
  } else {
    comboMs = 0;
  }

  if (uiDirty) {
    uiDirty = false;
    renderOled();
  } else if (!oledSleeping && oledFound && (now - lastActMs > OLED_SLEEP_MS)) {
    oledSleeping = true;
    oledCmd(0xAE);
  } else if (!clickPend && (now - lastActMs > DEEP_IDLE_MS)) {
    detachInterrupt(digitalPinToInterrupt(PIN_ENC_A));
    detachInterrupt(digitalPinToInterrupt(PIN_ENC_B));
    enterLowPowerSleep();
    // 唤醒后重新挂载 EC11 边沿中断并同步旋钮开关状态，防止休眠唤醒后卡死
    encPrev = ((uint8_t)digitalRead(PIN_ENC_A) << 1) | (uint8_t)digitalRead(PIN_ENC_B);
    encAcc  = 0;
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_A), onEncEdge, CHANGE);
    attachInterrupt(digitalPinToInterrupt(PIN_ENC_B), onEncEdge, CHANGE);
    swStable = digitalRead(PIN_ENC_SW);
    swRawPrev = swStable;
    swRawChgMs = millis();
    swDownMs = swRawChgMs;
    swLongFired = false;
    holdSetupPct = 0;
    clickPend = false;
  }

  delay(1);
}
