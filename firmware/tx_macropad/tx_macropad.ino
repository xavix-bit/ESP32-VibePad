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

const char*    FW_VER       = "v1.2.2";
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

static constexpr int      GESTURE_STEPS = 10;
static constexpr uint32_t OLED_SLEEP_MS = 60000UL;
static constexpr uint32_t DEEP_IDLE_MS  = 300000UL;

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
String   lastAction    = "READY";
uint32_t lastActMs     = 0;
bool     uiDirty       = true;
bool     briSavePend   = false;
uint32_t briLastAdjMs  = 0;

void renderOtaProgress(const char* title, int pct) {
  if (!oledFound) return;
  if (oledSleeping) { oledSleeping = false; oledCmd(0xAF); }
  fbClear();
  fbCenter(10, title, 1);
  char b[16];
  snprintf(b, sizeof(b), "%d%%", pct);
  fbCenter(24, b, 2);
  fbBox(14, 46, 100, 10);
  int fw = (96 * constrain(pct, 0, 100)) / 100;
  if (fw > 0) fbFill(16, 48, fw, 6, true);
  oledFlush();
}

void renderOled() {
  if (!oledFound) return;
  if (oledSleeping) { oledSleeping = false; oledCmd(0xAF); }
  fbClear();

  if (setupMode) {
    fbText(2, 2, "SETUP / OTA", 1);
    fbText(92, 2, FW_VER, 1);
    fbFill(0, 12, 128, 1, true);
    if (WiFi.status() == WL_CONNECTED) {
      fbCenter(18, "VIBEPAD.LOCAL", 1);
      fbCenter(32, WiFi.localIP().toString().c_str(), 1);
    } else {
      fbCenter(18, "AP: VIBEPAD-SETUP", 1);
      fbCenter(32, "192.168.4.1", 1);
    }
    fbCenter(50, "HOLD KNOB TO EXIT", 1);
    oledFlush();
    return;
  }

  fbFill(0, 0, 24, 11, true);
  fbText(3, 2, osLayer ? "MAC" : "WIN", 1, false);
  if (micLive) {
    fbBox(28, 0, 24, 11);
    fbText(31, 2, "MIC", 1, true);
  }
  char mBuf[16];
  snprintf(mBuf, sizeof(mBuf), "[%s]", MODE_LABELS[knobMode]);
  fbText(127 - (int)strlen(mBuf) * 6, 2, mBuf, 1);
  fbFill(0, 12, 128, 1, true);

  if (knobMode == 1) {
    char b[20];
    snprintf(b, sizeof(b), "BRI %d%%", brightPct);
    fbCenter(16, b, 2);
    fbBox(14, 34, 100, 9);
    int fw = (96 * constrain(brightPct, 0, 100)) / 100;
    if (fw > 0) fbFill(16, 36, fw, 5, true);
  } else if (knobMode == 2 && gestureAcc != 0) {
    fbCenter(18, gestureAcc < 0 ? "<< LOCK PC" : "WOL WAKE >>", 1);
    fbBox(14, 30, 100, 10);
    int pct = min(100, (abs(gestureAcc) * 100) / GESTURE_STEPS);
    int fw = (96 * pct) / 100;
    if (gestureAcc < 0) fbFill(112 - fw, 32, fw, 6, true);
    else                fbFill(16, 32, fw, 6, true);
  } else {
    int sc = (lastAction.length() <= 9) ? 2 : 1;
    fbCenter(sc == 2 ? 22 : 26, lastAction.c_str(), sc);
  }

  for (int i = 0; i < 8; i++) {
    int bx = 2 + i * 16;
    if (keyDown[i]) {
      fbFill(bx, 48, 13, 13, true);
      fbChar(bx + 4, 51, '1' + i, 1, false);
    } else {
      fbBox(bx, 48, 13, 13);
      fbChar(bx + 4, 51, '1' + i, 1, true);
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
    lastAction = "SET WOL!";
    renderOled();
    return;
  }
  lastAction = "WOL SEND..";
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
    lastAction = "WOL SENT!";
  } else {
    lastAction = "WIFI ERR";
  }

  initEspNow();
  renderOled();
}

void enterLowPowerSleep() {
  if (oledFound && !oledSleeping) { oledSleeping = true; oledCmd(0xAE); }
  esp_now_deinit();
  WiFi.mode(WIFI_OFF);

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
  esp_now_deinit();
  setCpuFrequencyMhz(160);
  rgbLedWrite(PIN_RGB, 0, 12, 24);

  bool ok = false;
  if (!wifiSsid.isEmpty()) {
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_11dBm);
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    for (int i = 0; i < 24 && WiFi.status() != WL_CONNECTED; i++) delay(500);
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
    String html = R"VPHTML(<!doctype html><html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>VibePad 无线设置与云端 OTA</title>
<style>
:root{--bg:#EAEAE6;--glass:rgba(255,255,255,.68);--bd:rgba(24,24,22,.09);--rim:rgba(255,255,255,.88);--ink:#171715;--muted:#787770;--pri:#D94E1F;--pri-s:rgba(217,78,31,.10);--ok:#15803D;--sh:0 14px 32px -14px rgba(20,20,18,.14),0 2px 5px rgba(20,20,18,.04)}
*{box-sizing:border-box}body{margin:0;min-height:100vh;font-family:-apple-system,BlinkMacSystemFont,"SF Pro Text","Segoe UI","PingFang SC",sans-serif;background-color:var(--bg);background-image:radial-gradient(900px 500px at 20% -10%,rgba(255,255,255,.85),transparent 65%);color:var(--ink);padding:20px 14px}
.wrap{max-width:520px;margin:0 auto}
.top{display:flex;align-items:center;justify-content:space-between;background:var(--glass);backdrop-filter:blur(22px) saturate(160%);border:1px solid var(--bd);border-radius:16px;padding:10px 16px;margin-bottom:16px;box-shadow:inset 0 1px 0 var(--rim),var(--sh)}
.brand{display:flex;align-items:center;gap:9px;font-weight:700;font-size:15px}
.bar{width:9px;height:9px;border-radius:50%;background:var(--pri);box-shadow:0 0 0 3px var(--pri-s)}
.pill{font-family:monospace;font-size:11px;padding:3px 8px;border-radius:7px;background:rgba(232,231,226,.7);color:var(--muted);border:1px solid var(--bd);font-weight:600}
.card{background:var(--glass);backdrop-filter:blur(22px) saturate(160%);border:1px solid var(--bd);border-radius:20px;padding:18px;margin-bottom:14px;box-shadow:inset 0 1px 0 var(--rim),var(--sh)}
.hd{display:flex;align-items:center;justify-content:space-between;margin-bottom:12px}
.hd h3{margin:0;font-size:15px;display:flex;align-items:center;gap:7px}
.ic{width:16px;height:16px;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round;color:var(--pri)}
label{display:block;font-size:12px;color:var(--muted);margin:8px 0 4px}
input{width:100%;padding:9px 11px;border-radius:10px;border:1px solid rgba(0,0,0,.1);background:#fff;font-size:13px;outline:none}
input:focus{border-color:var(--pri)}
.row{display:flex;gap:8px;align-items:center}
.btn{background:var(--pri);color:#fff;border:none;padding:9px 15px;border-radius:10px;font-weight:600;font-size:13px;cursor:pointer;display:inline-flex;align-items:center;justify-content:center;gap:6px}
.btn.sec{background:#fff;color:var(--ink);border:1px solid rgba(0,0,0,.1)}
.btn.ok{background:var(--ok)}
.btn.full{width:100%;margin-top:8px}
.drop{display:none;margin-top:6px;background:#fff;border:1px solid rgba(0,0,0,.08);border-radius:10px;max-height:170px;overflow-y:auto;padding:4px}
.drop.open{display:block}
.di{padding:8px 10px;border-radius:8px;font-size:13px;cursor:pointer;display:flex;justify-content:space-between}
.di:hover{background:var(--pri-s)}
.muted{font-size:12px;color:var(--muted);line-height:1.6}
</style></head><body><div class="wrap">
<div class="top"><div class="brand"><span class="bar"></span>VibePad 无线控制台</div><span class="pill">)VPHTML" + String(FW_VER) + R"VPHTML(</span></div>

<div class="card">
  <div class="hd"><h3><svg class="ic" viewBox="0 0 24 24"><path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/><polyline points="7 10 12 15 17 10"/><line x1="12" y1="15" x2="12" y2="3"/></svg>云端在线 OTA 升级</h3><span class="muted">浏览器极速代拉</span></div>
  <label>云端 version.json 地址</label>
  <div class="row"><input id="otaUrl" value=")VPHTML" + otaUrl + R"VPHTML(" placeholder="https://your-domain.example/version.json"><button class="btn" style="flex-shrink:0" onclick="checkCloud()">检查更新</button></div>
  <div id="otaBox" class="muted" style="margin-top:8px">点击「检查更新」查看云端最新固件，浏览器自动拉取后局域网秒推升级。</div>
  <button id="otaGo" class="btn ok full" style="display:none" onclick="startCloudOta()">一键开始云端无线升级</button>
</div>

<div class="card">
  <div class="hd"><h3><svg class="ic" viewBox="0 0 24 24"><path d="M5 12.55a11 11 0 0 1 14.08 0"/><path d="M8.53 16.11a6 6 0 0 1 6.95 0"/><line x1="12" y1="20" x2="12.01" y2="20"/></svg>2.4G Wi-Fi 与 WOL 远程开机</h3><button class="btn sec" style="padding:5px 10px;font-size:12px" onclick="scanWifi()">扫描 Wi-Fi</button></div>
  <form method="POST" action="/save">
    <label>选择或输入 2.4G Wi-Fi 名称</label>
    <input id="ssid" name="ssid" value=")VPHTML" + wifiSsid + R"VPHTML(" placeholder="点右上角「扫描 Wi-Fi」下拉选择">
    <div id="wDrop" class="drop"></div>
    <label>Wi-Fi 密码</label>
    <input name="pass" type="password" value=")VPHTML" + wifiPass + R"VPHTML(" placeholder="输入 Wi-Fi 密码">
    <label>电脑有线网卡 MAC 地址（ACTION 右旋 180° WOL 开机）</label>
    <input name="mac" value=")VPHTML" + wolMacStr + R"VPHTML(" placeholder="例如 AA:BB:CC:DD:EE:FF">
    <label>保存云端 OTA 地址</label>
    <input name="ota" value=")VPHTML" + otaUrl + R"VPHTML(" placeholder="https://your-domain.example/version.json">
    <button class="btn full" type="submit">保存设置并回到无线模式</button>
  </form>
</div>

<div class="card">
  <div class="hd"><h3><svg class="ic" viewBox="0 0 24 24"><path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8z"/><polyline points="14 2 14 8 20 8"/></svg>本地 .bin 固件手动升级</h3></div>
  <form method="POST" action="/ota" enctype="multipart/form-data">
    <input type="file" name="fw" accept=".bin" required>
    <button class="btn sec full" type="submit">上传本地 .bin 升级</button>
  </form>
</div>
</div>
<script>
let binUrl='';
async function scanWifi(){
  const d=document.getElementById('wDrop');
  d.classList.add('open');
  d.innerHTML='<div class="di">正在扫描附近 2.4G Wi-Fi...</div>';
  try{
    const list=await (await fetch('/api/scan')).json();
    d.innerHTML=list.length?list.map(w=>`<div class="di" onclick="pickWifi('${w.s.replace(/'/g,"\\'")}')"><b>${w.s}</b><span class="muted">${w.r} dBm</span></div>`).join(''):'<div class="di">未搜到 2.4G 网络</div>';
  }catch(e){ d.innerHTML='<div class="di">扫描失败，请重试</div>'; }
}
function pickWifi(s){
  document.getElementById('ssid').value=s;
  document.getElementById('wDrop').classList.remove('open');
}
async function checkCloud(){
  const u=document.getElementById('otaUrl').value.trim();
  if(!u) return alert('请先填写 version.json 地址');
  document.getElementById('otaBox').textContent='正在查询云端版本...';
  try{
    const d=await (await fetch(u+'?t='+Date.now())).json();
    binUrl=d.macropadUrl||d.url||'';
    document.getElementById('otaBox').innerHTML=`云端最新：<b>${d.version}</b><br>说明：${d.notes||''}<br>构建时间：${d.builtAt||''}`;
    if(binUrl) document.getElementById('otaGo').style.display='inline-flex';
  }catch(e){ document.getElementById('otaBox').textContent='检查失败，请确认网络和地址正确'; }
}
async function startCloudOta(){
  if(!binUrl) return;
  const box=document.getElementById('otaBox');
  box.textContent='浏览器正在拉取云端固件...';
  try{
    const resp=await fetch(binUrl+'?t='+Date.now());
    if(!resp.ok) throw new Error('HTTP '+resp.status);
    const blob=await resp.blob();
    box.textContent=`已拉取 ${(blob.size/1024).toFixed(0)}KB，正在推送到键盘升级...`;
    const fd=new FormData(); fd.append('fw', blob, 'tx_macropad.bin');
    const r=await fetch('/ota?size='+blob.size, {method:'POST', body:fd});
    box.textContent=r.ok?'升级完成，键盘正在重启回到无线模式...':'失败：'+await r.text();
  }catch(e){ box.textContent='拉取失败：'+e.message; }
}
</script></body></html>)VPHTML";
    web.send(200, "text/html", html);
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
    web.send(200, "text/html", "<meta charset='utf-8'><h3>已保存！正在重启回到无线模式...</h3>");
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
        lastAction = osLayer ? "LOCK MAC!" : "LOCK WIN!";
      } else if (gestureAcc >= GESTURE_STEPS) {
        gestureAcc = 0;
        sendPadEvent(7, 0);
        triggerWolWake();
      }
    } else {
      sendPadEvent(cw ? 3 : 4, 0);
      if (knobMode == 0) lastAction = cw ? "SCR DOWN" : "SCR UP";
      else {
        brightPct = constrain(brightPct + (cw ? 5 : -5), 0, 100);
        briSavePend = true;
        briLastAdjMs = now;
      }
    }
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
    } else {
      if (!swLongFired && (now - swDownMs > 25)) {
        if (clickPend && (now - clickUpMs <= 280)) {
          clickPend = false;
          osLayer = osLayer ? 0 : 1;
          prefs.putUChar("os", osLayer);
          gestureAcc = 0;
          sendPadEvent(8, 0);
          lastAction = osLayer ? "OS: MAC" : "OS: WIN";
          lastActMs = now;
          uiDirty = true;
        } else {
          clickPend = true;
          clickUpMs = now;
        }
      }
    }
  }
  if (swStable == LOW && !swLongFired) {
    uint32_t held = now - swDownMs;
    if (held >= 2000) {
      swLongFired = true;
      clickPend = false;
      enterSetupMode();
      return;
    } else if (held >= 500) {
      if (lastAction != "HOLD OTA..") { lastAction = "HOLD OTA.."; uiDirty = true; }
    }
  }

  if (clickPend && (now - clickUpMs > 280)) {
    clickPend = false;
    knobMode = (knobMode + 1) % 3;
    gestureAcc = 0;
    sendPadEvent(5, 0);
    lastAction = String("MODE ") + MODE_LABELS[knobMode];
    lastActMs = now;
    uiDirty = true;
  }

  for (int i = 0; i < 8; i++) {
    bool pressed = (digitalRead(KEY_PINS[i]) == LOW);
    if (pressed != keyDown[i] && (now - keyDebMs[i] > 25)) {
      keyDebMs[i] = now;
      keyDown[i] = pressed;
      sendPadEvent(pressed ? 1 : 2, i + 1);
      if (pressed) lastAction = KEY_LABELS[i];
      lastActMs = now;
      uiDirty = true;
    }
  }

  if (uiDirty) {
    uiDirty = false;
    renderOled();
  } else if (!oledSleeping && oledFound && (now - lastActMs > OLED_SLEEP_MS)) {
    oledSleeping = true;
    oledCmd(0xAE);
  } else if (!clickPend && (now - lastActMs > DEEP_IDLE_MS)) {
    enterLowPowerSleep();
  }

  delay(1);
}
