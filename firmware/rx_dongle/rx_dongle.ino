// ============================================================================
// ESP32-VibePad 2.4G 一拖二无线接收器 v1.1.0 (烧录到插电脑的 ESP32-S3-Zero，0 焊接！)
//   同时支持：
//     ① 无线迷你麦 (USB 麦克风，自动把 MIC 通话状态回传到宏键盘 OLED)
//     ② WIN / MAC 双系统层宏键盘 (20 组可编程槽位，配合 Deskflow 无缝跨屏！)
//     ③ WebSerial 网页版免装驱动 (Chrome/Edge 打开 web_driver/index.html 实时录制改键)
//
// ⚠️ 上传前 Arduino IDE 菜单必须确认：
//   1. Tools -> Board      -> ESP32S3 Dev Module
//   2. Tools -> USB Mode   -> USB-OTG (TinyUSB)    <-- 必须选这项！
//   3. Tools -> Flash Size -> 4MB (32Mb)
// ============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "USB.h"
#include "USBCDC.h"
#include "USBAudioCard.h"
#include "USBHIDKeyboard.h"
#include "USBHIDConsumerControl.h"
#include "USBHIDMouse.h"

const char*    FW_VER          = "v1.2.9";
const uint8_t  WIFI_CH         = 6;
const uint16_t PKT_MAGIC       = 0xA55A;
const uint16_t PAD_MAGIC       = 0xB66B;
const uint16_t STATUS_MAGIC    = 0xC77C;
const uint8_t  BROADCAST_MAC[6]= {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
const int      SAMPLES_PER_PKT = 120;
const uint32_t SAMPLE_RATE     = 16000;
const int      RGB_PIN         = 21;

#pragma pack(push, 1)
struct AudioPacket {
  uint16_t magic;
  uint16_t seq;
  int16_t  samples[SAMPLES_PER_PKT];
};

struct PadPacket {
  uint16_t magic;
  uint16_t seq;
  uint8_t  evType;   // 1=KeyDown, 2=KeyUp, 3=KnobCW, 4=KnobCCW, 5=KnobClick, 6=Left180, 7=Right180, 8=OsSwitch
  uint8_t  keyId;    // 1..8
  uint8_t  knobMode; // 0=SCROLL, 1=BRIGHT, 2=ACTION
  uint8_t  osLayer;  // 0=WIN, 1=MAC
};

struct StatusPacket {
  uint16_t magic;    // 0xC77C
  uint8_t  brightPct;// 0..100 (255 = unchanged)
  uint8_t  micActive;// 0=off, 1=on (255 = unchanged)
};
#pragma pack(pop)

// 双系统层 2x10 可编程槽位：layer 0=WIN, layer 1=MAC
// 0..7 = KEY 1..8，8 = ACTION 左旋180°，9 = ACTION 右旋180°
// mod: bit0=Ctrl(1), bit1=Shift(2), bit2=Alt/Opt(4), bit3=Win/Cmd(8)
struct KeySlot {
  uint8_t mod;
  uint8_t key;
};

KeySlot slots[2][10];
uint8_t brightMode = 0; // WIN 层亮度方式: 0=Twinkle Tray (Ctrl+Alt+F14/F15), 1=原生 HID
uint8_t scrollStep = 2; // 1..5
Preferences prefs;

void loadDefaultKeymap() {
  // Layer 0: Windows 默认映射
  slots[0][0] = {8, 'h'};            // KEY 1 (语音麦): Win + H
  slots[0][1] = {5, 'g'};            // KEY 2 (Gemini): Ctrl + Alt + G
  slots[0][2] = {1, 'l'};            // KEY 3 (Claude): Ctrl + L
  slots[0][3] = {1, 'i'};            // KEY 4 (OpenAI): Ctrl + I
  slots[0][4] = {3, 'p'};            // KEY 5 (Cursor): Ctrl + Shift + P
  slots[0][5] = {1, '`'};            // KEY 6 (终端):   Ctrl + `
  slots[0][6] = {3, 'g'};            // KEY 7 (Git):    Ctrl + Shift + G
  slots[0][7] = {0, KEY_RETURN};     // KEY 8 (Enter):  Enter
  slots[0][8] = {8, 'l'};            // 左旋 180°: Win + L 锁屏
  slots[0][9] = {0, 0};              // 右旋 180°: WOL

  // Layer 1: macOS 默认映射 (Win 位即 ⌘ Command)
  slots[1][0] = {8, ' '};            // KEY 1 (语音/Spotlight): ⌘ + Space
  slots[1][1] = {12, 'g'};           // KEY 2 (Gemini): ⌥ + ⌘ + G
  slots[1][2] = {8, 'l'};            // KEY 3 (Claude): ⌘ + L
  slots[1][3] = {8, 'i'};            // KEY 4 (OpenAI): ⌘ + I
  slots[1][4] = {10, 'p'};           // KEY 5 (Cursor): ⇧ + ⌘ + P
  slots[1][5] = {1, '`'};            // KEY 6 (终端):   ⌃ + `
  slots[1][6] = {10, 'g'};           // KEY 7 (Git):    ⇧ + ⌘ + G
  slots[1][7] = {0, KEY_RETURN};     // KEY 8 (Enter):  Enter
  slots[1][8] = {9, 'q'};            // 左旋 180°: ⌃ + ⌘ + Q (macOS 原生锁屏!)
  slots[1][9] = {0, 0};              // 右旋 180°: WOL

  brightMode = 0;
  scrollStep = 2;
}

void loadConfig() {
  loadDefaultKeymap();
  prefs.begin("vp_rx2", false);
  if (prefs.getBytesLength("slots2") == sizeof(slots)) {
    prefs.getBytes("slots2", slots, sizeof(slots));
  }
  brightMode = prefs.getUChar("briMode", 0);
  scrollStep = constrain(prefs.getUChar("scrStep", 2), 1, 5);
}

void saveConfig() {
  prefs.putBytes("slots2", slots, sizeof(slots));
  prefs.putUChar("briMode", brightMode);
  prefs.putUChar("scrStep", scrollStep);
}

// 音频环形缓冲
const uint32_t RING_SIZE = 4096;
const uint32_t RING_MASK = RING_SIZE - 1;
static int16_t  ringBuf[RING_SIZE];
volatile uint32_t ringHead = 0;
volatile uint32_t ringTail = 0;
volatile uint32_t lastRxMs = 0;
bool streamPrimed = false;

// 宏键盘无锁队列
static PadPacket padQ[16];
volatile uint8_t padQHead = 0;
volatile uint8_t padQTail = 0;
uint16_t lastPadSeq       = 0;
uint32_t lastPadFlashMs   = 0;

USBCDC                  USBSerial;
USBAudioCard            uac(SAMPLE_RATE, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO);
USBHIDKeyboard          Keyboard;
USBHIDConsumerControl   Consumer;
USBHIDMouse             Mouse;
int16_t usbChunk[16];

void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len == sizeof(AudioPacket)) {
    const AudioPacket *pkt = (const AudioPacket *)data;
    if (pkt->magic != PKT_MAGIC) return;
    uint32_t h = __atomic_load_n(&ringHead, __ATOMIC_RELAXED);
    uint32_t t = __atomic_load_n(&ringTail, __ATOMIC_ACQUIRE);
    for (int i = 0; i < SAMPLES_PER_PKT; i++) {
      uint32_t nextH = (h + 1) & RING_MASK;
      if (nextH == t) break;
      ringBuf[h] = pkt->samples[i];
      h = nextH;
    }
    __atomic_store_n(&ringHead, h, __ATOMIC_RELEASE);
    lastRxMs = millis();
  } else if (len == sizeof(PadPacket)) {
    const PadPacket *p = (const PadPacket *)data;
    if (p->magic != PAD_MAGIC) return;
    uint8_t h = __atomic_load_n(&padQHead, __ATOMIC_RELAXED);
    uint8_t t = __atomic_load_n(&padQTail, __ATOMIC_ACQUIRE);
    uint8_t nextH = (h + 1) & 15;
    if (nextH != t) {
      padQ[h] = *p;
      __atomic_store_n(&padQHead, nextH, __ATOMIC_RELEASE);
    }
  }
}

void fireSlot(int layer, int idx) {
  if (layer < 0 || layer > 1 || idx < 0 || idx >= 10) return;
  uint8_t mod = slots[layer][idx].mod;
  uint8_t key = slots[layer][idx].key;
  if (mod == 0 && key == 0) return;
  if (mod & 1) Keyboard.press(KEY_LEFT_CTRL);
  if (mod & 2) Keyboard.press(KEY_LEFT_SHIFT);
  if (mod & 4) Keyboard.press(KEY_LEFT_ALT);
  if (mod & 8) Keyboard.press(KEY_LEFT_GUI);
  if (key != 0) Keyboard.press(key);
  delay(25);
  Keyboard.releaseAll();
}

void processPadEvents() {
  uint8_t h = __atomic_load_n(&padQHead, __ATOMIC_ACQUIRE);
  uint8_t t = __atomic_load_n(&padQTail, __ATOMIC_RELAXED);
  while (t != h) {
    PadPacket p = padQ[t];
    t = (t + 1) & 15;
    __atomic_store_n(&padQTail, t, __ATOMIC_RELEASE);

    if (p.seq == lastPadSeq) continue;
    lastPadSeq = p.seq;
    lastPadFlashMs = millis();
    int layer = p.osLayer ? 1 : 0;

    if (p.evType == 1 && p.keyId >= 1 && p.keyId <= 8) {
      fireSlot(layer, p.keyId - 1);
    } else if (p.evType == 6) {
      fireSlot(layer, 8);
    } else if (p.evType == 7) {
      fireSlot(layer, 9);
    } else if (p.evType == 3 || p.evType == 4) {
      bool cw = (p.evType == 3);
      if (p.knobMode == 0) {
        Mouse.move(0, 0, cw ? -(int8_t)scrollStep : (int8_t)scrollStep);
      } else if (p.knobMode == 1) {
        // MAC 层自动走原生 HID 亮度键（macOS 免装软件直接生效！）；WIN 层按配置走 Twinkle Tray 或原生
        if (layer == 1 || brightMode == 1) {
          Consumer.press(cw ? 0x006F : 0x0070);
          Consumer.release();
        } else {
          // Windows 外接屏调光：使用标准方向键 Ctrl+Alt+Shift+Up/Down，对接 VibePadBright.exe
          Keyboard.press(KEY_LEFT_CTRL);
          Keyboard.press(KEY_LEFT_ALT);
          Keyboard.press(KEY_LEFT_SHIFT);
          Keyboard.press(cw ? KEY_UP_ARROW : KEY_DOWN_ARROW);
          delay(35);
          Keyboard.releaseAll();
        }
      }
    }
  }
}

// -------------------- WebSerial 网页驱动协议 (双系统层) --------------------
String serLine;
void appendLayerJson(String& j, int layer) {
  j += "[";
  for (int i = 0; i < 10; i++) {
    if (i > 0) j += ',';
    j += "["; j += String(slots[layer][i].mod); j += ","; j += String(slots[layer][i].key); j += "]";
  }
  j += "]";
}

void sendConfigJson() {
  String j = "{\"ver\":\""; j += FW_VER;
  j += "\",\"briMode\":"; j += String(brightMode);
  j += ",\"scrStep\":";   j += String(scrollStep);
  j += ",\"win\":";       appendLayerJson(j, 0);
  j += ",\"mac\":";       appendLayerJson(j, 1);
  j += "}";
  USBSerial.println(j);
}

void processWebSerial() {
  while (USBSerial.available()) {
    char c = (char)USBSerial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      serLine.trim();
      if (serLine == "GET") {
        sendConfigJson();
      } else if (serLine == "RESET") {
        loadDefaultKeymap();
        saveConfig();
        sendConfigJson();
      } else if (serLine.startsWith("SET ")) {
        int layer = -1, idx = -1, mod = 0, key = 0;
        if (sscanf(serLine.c_str() + 4, "%d %d %d %d", &layer, &idx, &mod, &key) == 4 &&
            (layer == 0 || layer == 1) && idx >= 0 && idx < 10) {
          slots[layer][idx].mod = (uint8_t)mod;
          slots[layer][idx].key = (uint8_t)key;
          saveConfig();
          USBSerial.println("OK");
        }
      } else if (serLine.startsWith("CFG ")) {
        int bm = 0, ss = 2;
        if (sscanf(serLine.c_str() + 4, "%d %d", &bm, &ss) == 2) {
          brightMode = (uint8_t)(bm ? 1 : 0);
          scrollStep = (uint8_t)constrain(ss, 1, 5);
          saveConfig();
          USBSerial.println("OK");
        }
      } else if (serLine.startsWith("BRI ")) {
        int pct = constrain(serLine.substring(4).toInt(), 0, 100);
        StatusPacket st = {STATUS_MAGIC, (uint8_t)pct, 255};
        esp_now_send(BROADCAST_MAC, (uint8_t *)&st, sizeof(st));
        USBSerial.println("OK");
      }
      serLine = "";
    } else if (serLine.length() < 96) {
      serLine += c;
    }
  }
}

void setup() {
  setCpuFrequencyMhz(160);
  rgbLedWrite(RGB_PIN, 0, 0, 20);
  loadConfig();

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CH, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onDataRecv);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, BROADCAST_MAC, 6);
    peer.channel = WIFI_CH;
    peer.encrypt = false;
    esp_now_add_peer(&peer);
  } else {
    rgbLedWrite(RGB_PIN, 30, 0, 0);
  }

  uac.begin();
  Keyboard.begin();
  Consumer.begin();
  Mouse.begin();
  USBSerial.begin();
  USB.productName("VibePad 2.4G Hub");
  USB.manufacturerName("VibePad DIY");
  USB.begin();
}

void loop() {
  processPadEvents();
  processWebSerial();

  static uint32_t lastTickUs   = 0;
  static uint32_t lastLedMs    = 0;
  static bool     lastMicSent  = false;

  uint32_t nowUs = micros();
  if (nowUs - lastTickUs >= 1000) {
    lastTickUs += 1000;
    if (nowUs - lastTickUs > 10000) lastTickUs = nowUs;

    uint32_t h = __atomic_load_n(&ringHead, __ATOMIC_ACQUIRE);
    uint32_t t = __atomic_load_n(&ringTail, __ATOMIC_RELAXED);
    uint32_t avail = (h - t) & RING_MASK;

    if (!streamPrimed && avail >= 480) streamPrimed = true;
    if (streamPrimed && (millis() - lastRxMs > 180)) streamPrimed = false;

    static int16_t lastOut = 0;
    if (streamPrimed && avail >= 16) {
      if (avail > 1440) t = (h - 480) & RING_MASK;
      for (int i = 0; i < 16; i++) {
        usbChunk[i] = ringBuf[t];
        t = (t + 1) & RING_MASK;
      }
      __atomic_store_n(&ringTail, t, __ATOMIC_RELEASE);
      lastOut = usbChunk[15];
    } else {
      for (int i = 0; i < 16; i++) {
        lastOut = (lastOut * 12) / 16;
        usbChunk[i] = lastOut;
      }
    }

    uac.write(usbChunk, sizeof(usbChunk));
  } else {
    delayMicroseconds(150);
  }

  uint32_t nowMs = millis();
  if (nowMs - lastLedMs >= 150) {
    lastLedMs = nowMs;
    bool padFlash  = (lastPadFlashMs > 0) && (nowMs - lastPadFlashMs < 220);
    bool micActive = (lastRxMs > 0) && (nowMs - lastRxMs < 350);
    if (micActive != lastMicSent) {
      lastMicSent = micActive;
      StatusPacket st = {STATUS_MAGIC, 255, (uint8_t)(micActive ? 1 : 0)};
      esp_now_send(BROADCAST_MAC, (uint8_t *)&st, sizeof(st));
    }
    if      (padFlash)  rgbLedWrite(RGB_PIN, 26, 0, 28);
    else if (micActive) rgbLedWrite(RGB_PIN, 0, 28, 0);
    else                rgbLedWrite(RGB_PIN, 0, 0, 18);
  }
}
