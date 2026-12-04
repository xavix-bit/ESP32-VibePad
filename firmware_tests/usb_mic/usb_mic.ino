// ============================================================================
// ESP32-S3 + INMP441 免驱 USB 麦克风固件 (基于 esp32 3.3.12 原生 USBAudioCard)
// 接线 (与刚才测试完全一致，不用改任何一根线！):
//   INMP441 VDD -> 3V3 (绿)    GND -> GND (黄)
//   INMP441 SCK -> 4   (紫)    WS  -> 5   (黑)
//   INMP441 SD  -> 6   (蓝)    L/R -> 7   (白，自动拉低为左声道)
//
// ⚠️ 上传前在 Arduino IDE 顶部 Tools (工具) 菜单中必须确认这一项：
//   Tools -> USB Mode -> 选择 "USB-OTG (TinyUSB)"
// ============================================================================

#include <Arduino.h>
#include "ESP_I2S.h"
#include "USB.h"
#include "USBAudioCard.h"

// 引脚定义
const int PIN_SCK = 4;
const int PIN_WS  = 5;
const int PIN_SD  = 6;
const int PIN_LR  = 7;

// 音量增益调节：数值越小声音越大 (推荐 13；声音小改 12，太大爆音改 14)
const int MIC_GAIN_SHIFT = 13;

// 48 kHz / 16-bit / 纯麦克风模式 (UAC_SPK_NONE 不会抢占电脑扬声器输出！)
const uint32_t SAMPLE_RATE = 48000;
const size_t FRAMES_PER_MS = SAMPLE_RATE / 1000; // 48 帧 = 1 ms

USBAudioCard uac(SAMPLE_RATE, UAC_BPS_16, UAC_SPK_NONE, UAC_MIC_MONO);
I2SClass i2s;

int32_t i2sBuf[FRAMES_PER_MS * 2]; // 立体声 32-bit 缓冲 (L + R)
int16_t usbBuf[FRAMES_PER_MS];     // 单声道 16-bit PCM 发给电脑

// 简易一阶高通滤波器 (去除 INMP441 直流偏置底噪，让人声更干净)
float dcPrevIn  = 0.0f;
float dcPrevOut = 0.0f;

static void usbEventCallback(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
  if (event_base == ARDUINO_USB_EVENTS) {
    if (event_id == ARDUINO_USB_STARTED_EVENT) {
      Serial0.println("[USB] 已连接到电脑！");
    } else if (event_id == ARDUINO_USB_STOPPED_EVENT) {
      Serial0.println("[USB] 已断开连接");
    }
  } else if (event_base == ARDUINO_USB_AUDIO_CARD_EVENTS) {
    arduino_usb_audio_card_event_data_t *data = (arduino_usb_audio_card_event_data_t *)event_data;
    if (event_id == ARDUINO_USB_AUDIO_CARD_INTERFACE_ENABLE_EVENT) {
      Serial0.printf("[MIC] 电脑录音通道: %s\r\n", data->interface_enable.enable ? "开启" : "关闭");
    }
  }
}

void setup() {
  Serial0.begin(115200);

  // 1) 把 GPIO 7 拉低作为 INMP441 的 L/R (左声道)
  pinMode(PIN_LR, OUTPUT);
  digitalWrite(PIN_LR, LOW);

  // 2) 启动 I2S (48kHz, 32-bit 立体声读取，取左声道 L)
  i2s.setPins(PIN_SCK, PIN_WS, -1, PIN_SD);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
    Serial0.println("I2S 初始化失败！");
    while (1) delay(1000);
  }

  // 3) 启动 USB Audio 麦克风设备
  uac.onEvent(usbEventCallback);
  uac.begin();

  USB.productName("ESP32-S3 USB Mic");
  USB.manufacturerName("DIY Audio");
  USB.onEvent(usbEventCallback);
  USB.begin();

  Serial0.println("ESP32-S3 USB 麦克风已就绪！请把 Type-C 线改插到板子的 USB 口连电脑。");
}

void loop() {
  size_t bytesToRead = sizeof(i2sBuf);
  size_t bytesRead = i2s.readBytes((char *)i2sBuf, bytesToRead);
  size_t frames = bytesRead / (2 * sizeof(int32_t));

  if (frames > 0) {
    for (size_t i = 0; i < frames; i++) {
      // 取左声道 L (i2sBuf[2*i])，右移缩放增益
      float x = (float)(i2sBuf[2 * i] >> MIC_GAIN_SHIFT);
      // 去除直流偏置
      float y = x - dcPrevIn + 0.995f * dcPrevOut;
      dcPrevIn = x;
      dcPrevOut = y;

      // 防爆音限幅到 16-bit [-32768, 32767]
      int32_t s = (int32_t)y;
      if (s > 32767) s = 32767;
      else if (s < -32768) s = -32768;
      usbBuf[i] = (int16_t)s;
    }
    uac.write(usbBuf, (uint16_t)(frames * sizeof(int16_t)));
  }
}
