// ============================================================================
// ESP32-VibePad 2.4G 无线麦克风接收器 (烧录到 ESP32-S3-Zero，0 焊接！)
//
// ⚠️ 上传前 Arduino IDE 菜单必须确认：
//   1. Tools -> Board     -> ESP32S3 Dev Module
//   2. Tools -> USB Mode  -> USB-OTG (TinyUSB)    <-- 必须选这项！
//   3. Tools -> Flash Size -> 4MB (32Mb)          <-- S3-Zero 为 4MB 闪存
//
// 灯光状态 (ESP32-S3-Zero 板载 RGB 灯 GPIO 21)：
//   🔵 淡蓝色：已插上电脑，等待迷你麦开机发信号
//   🟢 翠绿色：已收到 2.4G 无线麦克风实时音频流！
// ============================================================================

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "USB.h"
#include "USBAudioCard.h"

const uint8_t  WIFI_CH         = 6;
const uint16_t PKT_MAGIC       = 0xA55A;
const int      SAMPLES_PER_PKT = 120; // 120 samples @ 16kHz = 7.5 ms
const uint32_t SAMPLE_RATE     = 16000;
const int      RGB_PIN         = 21;  // ESP32-S3-Zero 板载 WS2812

#pragma pack(push, 1)
struct AudioPacket {
  uint16_t magic;
  uint16_t seq;
  int16_t  samples[SAMPLES_PER_PKT];
};
#pragma pack(pop)

// 环形缓冲 (4096 samples ≈ 256ms 缓冲容量，抗丢包抖动)
const uint32_t RING_SIZE = 4096;
const uint32_t RING_MASK = RING_SIZE - 1;
static int16_t  ringBuf[RING_SIZE];
volatile uint32_t ringHead = 0; // 写指针 (ESP-NOW 回调)
volatile uint32_t ringTail = 0; // 读指针 (USB 音频发送)
volatile uint32_t lastRxMs = 0;
bool streamPrimed = false;

USBAudioCard uac(SAMPLE_RATE, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO);
int16_t usbChunk[16]; // 16 samples = 1 ms @ 16kHz

// ESP-IDF 5 / esp32@3.3.12 标准接收回调签名
void onDataRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  if (len != sizeof(AudioPacket)) return;
  const AudioPacket *pkt = (const AudioPacket *)data;
  if (pkt->magic != PKT_MAGIC) return;

  uint32_t h = ringHead;
  uint32_t t = ringTail;
  for (int i = 0; i < SAMPLES_PER_PKT; i++) {
    uint32_t nextH = (h + 1) & RING_MASK;
    if (nextH == t) break; // 缓冲满则丢弃最旧
    ringBuf[h] = pkt->samples[i];
    h = nextH;
  }
  ringHead = h;
  lastRxMs = millis();
}

void setup() {
  setCpuFrequencyMhz(80); // 80MHz 跑 16kHz 音频绰绰有余，大幅降温降功耗！
  rgbLedWrite(RGB_PIN, 0, 0, 20); // 启动淡蓝灯

  // 1) 初始化 2.4G ESP-NOW (固定信道 6，免配对即开即连)
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm); // 桌面近距离降功率，告别烫手！
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CH, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onDataRecv);
  } else {
    rgbLedWrite(RGB_PIN, 30, 0, 0); // 红灯表示 ESP-NOW 初始化失败
  }

  // 2) 初始化免驱 USB 麦克风设备
  uac.begin();
  USB.productName("VibePad Wireless Mic");
  USB.manufacturerName("VibePad DIY");
  USB.begin();
}

void loop() {
  static uint32_t lastTickUs = 0;
  static uint32_t lastLedMs  = 0;

  uint32_t nowUs = micros();
  if (nowUs - lastTickUs >= 1000) { // 每 1ms 向电脑吐出 16 帧音频
    lastTickUs += 1000;
    if (nowUs - lastTickUs > 10000) lastTickUs = nowUs;

    uint32_t avail = (ringHead - ringTail) & RING_MASK;

    // 预缓冲 360 帧 (约 22.5ms) 再开闸，彻底消除抖动爆音
    if (!streamPrimed && avail >= 360) streamPrimed = true;
    if (avail < 16) streamPrimed = false;

    if (streamPrimed) {
      // 如果堆积超过 960 帧 (60ms)，快进丢掉一点保持超低延迟
      if (avail > 960) ringTail = (ringHead - 360) & RING_MASK;
      uint32_t t = ringTail;
      for (int i = 0; i < 16; i++) {
        usbChunk[i] = ringBuf[t];
        t = (t + 1) & RING_MASK;
      }
      ringTail = t;
    } else {
      memset(usbChunk, 0, sizeof(usbChunk));
    }

    uac.write(usbChunk, sizeof(usbChunk));
  } else {
    vTaskDelay(1); // 让出 CPU 进入轻休眠，避免 100% 死循环空转发热
  }

  // 每 200ms 更新一次板载 RGB 状态灯
  uint32_t nowMs = millis();
  if (nowMs - lastLedMs >= 200) {
    lastLedMs = nowMs;
    bool active = (lastRxMs > 0) && (nowMs - lastRxMs < 300);
    if (active) rgbLedWrite(RGB_PIN, 0, 28, 0);  // 🟢 正在接收无线麦
    else        rgbLedWrite(RGB_PIN, 0, 0, 18);  // 🔵 待机等待信号
  }
}
