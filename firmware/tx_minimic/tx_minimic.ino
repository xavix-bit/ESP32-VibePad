// ============================================================================
// ESP32-VibePad 2.4G 无线迷你麦发送端 (烧录到 Seeed XIAO ESP32S3)
//
// ⚠️ 测试模式开关：
//   TEST_TONE_MODE = 1 : 【免焊接零门槛测试】不焊 INMP441 也能直接无线发射柔和滴答测试音，
//                        立刻验证 2.4G 无线麦 -> S3-Zero 接收器 -> Windows 录音全链路！
//   TEST_TONE_MODE = 0 : 【真实麦克风模式】接上 INMP441 后改为 0，实时无线传输人声！
//
// 真实 INMP441 接线到 Seeed XIAO ESP32S3 (看背面丝印)：
//   VDD -> 3V3      GND -> GND
//   SCK -> D1 (GPIO2)   WS  -> D2 (GPIO3)
//   SD  -> D3 (GPIO4)   L/R -> D4 (GPIO5，代码自动拉低为左声道)
//
// ⚠️ 记得把 XIAO 自带的黑色 U.FL 外置小天线扣紧在板子天线座上！
// ============================================================================

#define TEST_TONE_MODE 1  // 1 = 免焊接无线测试音；焊好 INMP441 后改成 0

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ESP_I2S.h>
#include <math.h>

const uint8_t  WIFI_CH         = 6;
const uint16_t PKT_MAGIC       = 0xA55A;
const int      SAMPLES_PER_PKT = 120; // 7.5 ms @ 16kHz
const uint32_t SAMPLE_RATE     = 16000;

// Seeed XIAO ESP32S3 引脚映射 (D1..D4 = GPIO 2,3,4,5)
const int PIN_SCK = 2; // D1
const int PIN_WS  = 3; // D2
const int PIN_SD  = 4; // D3
const int PIN_LR  = 5; // D4
const int MIC_GAIN_SHIFT = 13;

#pragma pack(push, 1)
struct AudioPacket {
  uint16_t magic;
  uint16_t seq;
  int16_t  samples[SAMPLES_PER_PKT];
};
#pragma pack(pop)

const uint8_t BROADCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
AudioPacket pkt;
uint16_t seqNum = 0;

I2SClass i2s;
int32_t i2sBuf[SAMPLES_PER_PKT * 2];
float dcPrevIn = 0.0f, dcPrevOut = 0.0f;

void setup() {
  setCpuFrequencyMhz(80); // 80MHz 足够采集发射，温度大降 + 电池续航翻倍！
  Serial.begin(115200);

  // 1) 初始化 2.4G ESP-NOW (信道 6 广播，超低延迟免配对)
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_8_5dBm); // 室内 5~8 米稳稳的，射频发热量直降 70%！
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(WIFI_CH, WIFI_SECOND_CHAN_NONE);
  esp_wifi_set_promiscuous(false);

  if (esp_now_init() == ESP_OK) {
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, BROADCAST_MAC, 6);
    peer.channel = WIFI_CH;
    peer.encrypt = false;
    esp_now_add_peer(&peer);
  }

#if !TEST_TONE_MODE
  // 2) 真实麦克风模式：初始化 INMP441 (16kHz 32-bit 立体声读左声道)
  pinMode(PIN_LR, OUTPUT);
  digitalWrite(PIN_LR, LOW);
  i2s.setPins(PIN_SCK, PIN_WS, -1, PIN_SD);
  i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
#endif
}

void loop() {
  pkt.magic = PKT_MAGIC;
  pkt.seq   = seqNum++;

#if TEST_TONE_MODE
  // 免焊接测试模式：每 1 秒发一声清脆柔和的 660Hz 无线提示音 (0.2s 响 + 0.8s 静音)
  static uint32_t sampleIdx = 0;
  static uint32_t nextSendUs = 0;
  if (nextSendUs == 0) nextSendUs = micros();

  for (int i = 0; i < SAMPLES_PER_PKT; i++) {
    uint32_t posInSec = sampleIdx % SAMPLE_RATE;
    if (posInSec < 3200) { // 前 0.2 秒发声
      float env = (posInSec < 160) ? (posInSec / 160.0f) : ((posInSec > 3040) ? ((3200 - posInSec) / 160.0f) : 1.0f);
      pkt.samples[i] = (int16_t)(sinf(2.0f * PI * 660.0f * sampleIdx / SAMPLE_RATE) * env * 9000.0f);
    } else {
      pkt.samples[i] = 0;
    }
    sampleIdx++;
  }

  esp_now_send(BROADCAST_MAC, (uint8_t *)&pkt, sizeof(pkt));
  nextSendUs += 7500; // 精准 7.5ms 间隔
  int32_t waitUs = (int32_t)(nextSendUs - micros());
  if (waitUs > 2000 && waitUs < 15000) {
    vTaskDelay(pdMS_TO_TICKS(waitUs / 1000));
    int32_t remUs = (int32_t)(nextSendUs - micros());
    if (remUs > 0 && remUs < 3000) delayMicroseconds(remUs);
  } else if (waitUs > 0 && waitUs <= 2000) {
    delayMicroseconds(waitUs);
  } else {
    nextSendUs = micros();
  }

#else
  // 真实 INMP441 人声采集模式
  size_t got = i2s.readBytes((char *)i2sBuf, sizeof(i2sBuf));
  if (got == sizeof(i2sBuf)) {
    for (int i = 0; i < SAMPLES_PER_PKT; i++) {
      float x = (float)(i2sBuf[2 * i] >> MIC_GAIN_SHIFT);
      float y = x - dcPrevIn + 0.995f * dcPrevOut;
      dcPrevIn = x;
      dcPrevOut = y;
      int32_t s = (int32_t)y;
      if (s > 32767) s = 32767;
      else if (s < -32768) s = -32768;
      pkt.samples[i] = (int16_t)s;
    }
    esp_now_send(BROADCAST_MAC, (uint8_t *)&pkt, sizeof(pkt));
  }
#endif
}
