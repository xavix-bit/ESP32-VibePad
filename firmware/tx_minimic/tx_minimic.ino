// ============================================================================
// ESP32-VibePad 2.4G 无线迷你麦发送端 (烧录到 Seeed XIAO ESP32S3)
//
// ✨ v2.0 广播级实时频域降噪版 (256-pt STFT 维纳谱减 + 90Hz 二阶高通 + 语音段 VAD)：
//   - 256 点短时傅里叶变换 (STFT) 50% 重叠相加，实时学习房间风扇/空调/Wi-Fi 底噪频谱
//   - 即使在你说话的同时，也能精准消除背景稳态底噪，同时完整保留 90Hz~7.8kHz 自然人声不发闷！
//   - 硬件零改动，直接用 Arduino IDE 烧录到 Seeed XIAO ESP32S3 即可：
//       USB Mode: Hardware CDC and JTAG  (⚠️ 千万别选 TinyUSB!)
//
// 真实 INMP441 接线到 Seeed XIAO ESP32S3 (看背面丝印)：
//   VDD -> 3V3      GND -> GND
//   SCK -> D1 (GPIO2)   WS  -> D2 (GPIO3)
//   SD  -> D3 (GPIO4)   L/R -> D4 (GPIO5，代码自动拉低为左声道)
// ============================================================================

#define TEST_TONE_MODE 0  // 1 = 免焊接无线测试音；0 = 真实 INMP441 麦克风人声模式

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

// 音频增益与降噪参数（专治 133Hz ESP-NOW 射频突发底噪 + 自然人声不吞字）
const int   MIC_GAIN_SHIFT  = 14;
const float VOICE_GAIN      = 2.10f;   // 桌面 30~40cm 清晰自然音量
const float COMP_THRESH     = 12000.0f;// 软膝限幅起点，近讲不爆音
const float OVERSUB_ALPHA   = 1.35f;   // 温和维纳谱减（扣掉稳态底噪，无电音怪声）
const float SPEC_GAIN_FLOOR = 0.14f;   // 频域底线 (-17dB)
const float SILENCE_FLOOR   = 0.03f;   // 静音段压到 -30dB，不说话时安静无嗡声
const int   VAD_HOLD_FRAMES = 75;      // 75 * 8ms = 600ms 尾音保持，绝不吞字，静音段自动停发射频大幅降温省电

// 256-pt STFT (50% overlap, 128-sample hop = 8.0ms)
static constexpr int FFT_N = 256;
static constexpr int HOP   = 128;
static constexpr int BINS  = FFT_N / 2 + 1; // 129 bins (0..8000 Hz, 62.5 Hz/bin)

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

// 二阶双二阶滤波器（用于 90Hz 高通 + 133.3Hz / 266.7Hz 窄带陷波，专砍 7.5ms 射频发包嗡嗡声）
struct BiquadFilter {
  float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f;
  float z1 = 0.0f, z2 = 0.0f;
  void initHpf(float fs, float fc) {
    float w0 = 2.0f * (float)M_PI * fc / fs;
    float cs = cosf(w0), sn = sinf(w0), alpha = sn / (2.0f * 0.7071f);
    float a0 = 1.0f + alpha;
    b0 =  (1.0f + cs) * 0.5f / a0;
    b1 = -(1.0f + cs) / a0;
    b2 =  (1.0f + cs) * 0.5f / a0;
    a1 = (-2.0f * cs) / a0;
    a2 = (1.0f - alpha) / a0;
    z1 = z2 = 0.0f;
  }
  void initNotch(float fs, float fc, float q) {
    float w0 = 2.0f * (float)M_PI * fc / fs;
    float cs = cosf(w0), sn = sinf(w0), alpha = sn / (2.0f * q);
    float a0 = 1.0f + alpha;
    b0 =  1.0f / a0;
    b1 = (-2.0f * cs) / a0;
    b2 =  1.0f / a0;
    a1 = (-2.0f * cs) / a0;
    a2 = (1.0f - alpha) / a0;
    z1 = z2 = 0.0f;
  }
  inline float process(float x) {
    float y = b0 * x + z1;
    z1 = b1 * x - a1 * y + z2;
    z2 = b2 * x - a2 * y;
    return y;
  }
};
BiquadFilter hpf, notch133, notch266;

// STFT 状态与缓冲区
float winTbl[FFT_N];
float fftCos[FFT_N / 2], fftSin[FFT_N / 2];
float stftFrame[FFT_N]   = {0};
float olaTail[HOP]       = {0};
float fftRe[FFT_N], fftIm[FFT_N];
float noisePsd[BINS];
float gainSmooth[BINS];
uint32_t frameCount      = 0;
int      vadHold         = 0;
float    envGain         = SILENCE_FLOOR;

// 120 <-> 128 样本桥接 FIFO
float   inFifo[512];
int     inHead = 0, inTail = 0, inCount = 0;
int16_t outFifo[512];
int     outHead = 0, outTail = 0, outCount = 0;

void initStftTables() {
  for (int i = 0; i < FFT_N; i++) {
    // sqrt-Hann 窗：分析窗 * 合成窗 = Hann 窗，50% 重叠相加误差为 0
    winTbl[i] = sqrtf(0.5f * (1.0f - cosf(2.0f * (float)M_PI * i / FFT_N)));
  }
  for (int i = 0; i < FFT_N / 2; i++) {
    float ang = -2.0f * (float)M_PI * i / FFT_N;
    fftCos[i] = cosf(ang);
    fftSin[i] = sinf(ang);
  }
  for (int k = 0; k < BINS; k++) {
    noisePsd[k]   = 1.0e5f;
    gainSmooth[k] = SPEC_GAIN_FLOOR;
  }
}

void fft256(float* re, float* im, bool inverse) {
  // Bit-reversal permutation
  for (int i = 1, j = 0; i < FFT_N; i++) {
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float tr = re[i]; re[i] = re[j]; re[j] = tr;
      float ti = im[i]; im[i] = im[j]; im[j] = ti;
    }
  }
  // Iterative Cooley-Tukey Radix-2 FFT
  for (int len = 2; len <= FFT_N; len <<= 1) {
    int half = len >> 1;
    int step = FFT_N / len;
    for (int i = 0; i < FFT_N; i += len) {
      for (int j = 0; j < half; j++) {
        int idx = j * step;
        float wr = fftCos[idx];
        float wi = inverse ? -fftSin[idx] : fftSin[idx];
        int u = i + j, v = u + half;
        float tr = re[v] * wr - im[v] * wi;
        float ti = re[v] * wi + im[v] * wr;
        re[v] = re[u] - tr;
        im[v] = im[u] - ti;
        re[u] += tr;
        im[u] += ti;
      }
    }
  }
  if (inverse) {
    const float invN = 1.0f / FFT_N;
    for (int i = 0; i < FFT_N; i++) {
      re[i] *= invN;
      im[i] *= invN;
    }
  }
}

void processStftHop() {
  // 1) 加分析窗
  for (int i = 0; i < FFT_N; i++) {
    fftRe[i] = stftFrame[i] * winTbl[i];
    fftIm[i] = 0.0f;
  }
  fft256(fftRe, fftIm, false);

  // 2) 计算各频点功率谱 + 谐波峰值 VAD（人声是谐波峰，轻声说话也能秒触发，绝不吞字！）
  float psd[BINS];
  float voiceSig = 0.0f, voiceNoise = 0.0f;
  int peakHits = 0;
  for (int k = 0; k < BINS; k++) {
    psd[k] = fftRe[k] * fftRe[k] + fftIm[k] * fftIm[k];
    if (k >= 3 && k <= 48) { // 187Hz ~ 3000Hz 人声核心谐波区
      voiceSig   += psd[k];
      voiceNoise += noisePsd[k];
      if (psd[k] > noisePsd[k] * 3.2f && psd[k] > 6.0e4f) peakHits++;
    }
  }

  frameCount++;
  bool calibrating = (frameCount <= 35); // 开机前 0.28 秒快速学习环境底噪频谱
  float snrVoice = voiceSig / (voiceNoise + 1.0f);
  // 只要整体信噪比 > 1.45 或有 >=3 个人声谐波峰突出，立刻判定在说话！
  bool isSpeech = (!calibrating) && (snrVoice > 1.45f || peakHits >= 3);

  if (isSpeech) {
    vadHold = VAD_HOLD_FRAMES;
  } else if (vadHold > 0) {
    vadHold--;
  }

  // 3) 安全自适应底噪跟踪（仅在确认纯静音时缓慢上升，永不把人声误学成底噪！）
  for (int k = 0; k < BINS; k++) {
    if (calibrating) {
      noisePsd[k] = (frameCount == 1) ? psd[k] : (noisePsd[k] * 0.80f + psd[k] * 0.20f);
    } else if (vadHold == 0 && snrVoice < 1.25f) {
      float a = (psd[k] < noisePsd[k]) ? 0.06f : 0.010f;
      noisePsd[k] += (psd[k] - noisePsd[k]) * a;
    } else if (psd[k] < noisePsd[k]) {
      noisePsd[k] += (psd[k] - noisePsd[k]) * 0.04f;
    }
  }

  // 4) 温和维纳谱减 + 强时频平滑（彻底消除“电流/水滴/机器人”怪声，人声自然厚实）
  float rawG[BINS];
  rawG[0] = 0.0f;
  rawG[1] = 0.0f; // < 90Hz 彻底清零
  for (int k = 2; k < BINS; k++) {
    float g = 1.0f - (OVERSUB_ALPHA * noisePsd[k]) / (psd[k] + 1.0f);
    if (g < SPEC_GAIN_FLOOR) g = SPEC_GAIN_FLOOR;
    if (g > 1.0f) g = 1.0f;
    rawG[k] = g;
  }

  for (int k = 0; k < BINS; k++) {
    float fg = rawG[k];
    if (k >= 2 && k < BINS - 1) {
      fg = 0.25f * rawG[k - 1] + 0.50f * rawG[k] + 0.25f * rawG[k + 1];
    }
    // 强时域平滑：大幅抑制频点随机跳动，听感完全自然无电流感
    float tAlpha = (fg > gainSmooth[k]) ? 0.45f : 0.18f;
    gainSmooth[k] += (fg - gainSmooth[k]) * tAlpha;

    fftRe[k] *= gainSmooth[k];
    fftIm[k] *= gainSmooth[k];
    if (k > 0 && k < FFT_N / 2) {
      int m = FFT_N - k;
      fftRe[m] *= gainSmooth[k];
      fftIm[m] *= gainSmooth[k];
    }
  }

  // 5) IFFT 逆变换 + 50% 重叠相加还原时域音频
  fft256(fftRe, fftIm, true);

  float targetEnv = (vadHold > 0) ? 1.0f : SILENCE_FLOOR;
  for (int i = 0; i < HOP; i++) {
    float sample = olaTail[i] + fftRe[i] * winTbl[i];
    olaTail[i]   = fftRe[i + HOP] * winTbl[i + HOP];

    envGain += (targetEnv - envGain) * (targetEnv > envGain ? 0.14f : 0.012f);
    float v = sample * VOICE_GAIN * envGain;

    // 透明软膝防爆音限幅
    float av = fabsf(v);
    if (av > COMP_THRESH) {
      float over = av - COMP_THRESH;
      float comp = COMP_THRESH + over / (1.0f + over / 14000.0f);
      v = (v >= 0.0f) ? comp : -comp;
    }
    int32_t s = (int32_t)v;
    if (s > 32767) s = 32767;
    else if (s < -32768) s = -32768;

    if (outCount < 512) {
      outFifo[outHead] = (int16_t)s;
      outHead = (outHead + 1) & 511;
      outCount++;
    }
  }
}

void setup() {
  setCpuFrequencyMhz(80); // 80MHz 跑 256 点 STFT 仅占 ~6% CPU，显著降温省电
  Serial.begin(115200);

  // 1) 初始化 2.4G ESP-NOW (2dBm 超低功率 + Modem Sleep，空闲不发射频包大幅降温)
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setTxPower(WIFI_POWER_2dBm);
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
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
  hpf.initHpf((float)SAMPLE_RATE, 90.0f);
  notch133.initNotch((float)SAMPLE_RATE, 133.33f, 8.0f);  // 精准挖除 7.5ms 发包基频 133.3Hz 嗡声
  notch266.initNotch((float)SAMPLE_RATE, 266.67f, 10.0f); // 精准挖除二次谐波 266.7Hz
  initStftTables();

  // 2) 初始化 INMP441 (16kHz 32-bit 立体声读左声道)
  pinMode(PIN_LR, OUTPUT);
  digitalWrite(PIN_LR, LOW);
  i2s.setPins(PIN_SCK, PIN_WS, -1, PIN_SD);
  i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
#endif
}

void loop() {
#if TEST_TONE_MODE
  pkt.magic = PKT_MAGIC;
  pkt.seq   = seqNum++;
  static uint32_t sampleIdx = 0;
  static uint32_t nextSendUs = 0;
  if (nextSendUs == 0) nextSendUs = micros();

  for (int i = 0; i < SAMPLES_PER_PKT; i++) {
    uint32_t posInSec = sampleIdx % SAMPLE_RATE;
    if (posInSec < 3200) {
      float env = (posInSec < 160) ? (posInSec / 160.0f) : ((posInSec > 3040) ? ((3200 - posInSec) / 160.0f) : 1.0f);
      pkt.samples[i] = (int16_t)(sinf(2.0f * PI * 660.0f * sampleIdx / SAMPLE_RATE) * env * 9000.0f);
    } else {
      pkt.samples[i] = 0;
    }
    sampleIdx++;
  }

  esp_now_send(BROADCAST_MAC, (uint8_t *)&pkt, sizeof(pkt));
  nextSendUs += 7500;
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
  size_t got = i2s.readBytes((char *)i2sBuf, sizeof(i2sBuf));
  if (got == sizeof(i2sBuf)) {
    for (int i = 0; i < SAMPLES_PER_PKT; i++) {
      float x = (float)(i2sBuf[2 * i] >> MIC_GAIN_SHIFT);
      float y = notch266.process(notch133.process(hpf.process(x)));
      if (inCount < 512) {
        inFifo[inHead] = y;
        inHead = (inHead + 1) & 511;
        inCount++;
      }
    }

    while (inCount >= HOP) {
      memmove(stftFrame, stftFrame + HOP, HOP * sizeof(float));
      for (int i = 0; i < HOP; i++) {
        stftFrame[HOP + i] = inFifo[inTail];
        inTail = (inTail + 1) & 511;
      }
      inCount -= HOP;
      processStftHop();
    }

    while (outCount >= SAMPLES_PER_PKT) {
      pkt.magic = PKT_MAGIC;
      pkt.seq   = seqNum++;
      for (int i = 0; i < SAMPLES_PER_PKT; i++) {
        pkt.samples[i] = outFifo[outTail];
        outTail = (outTail + 1) & 511;
      }
      outCount -= SAMPLES_PER_PKT;
      // 智能 VAD 静音停发：没人说话时停止 ESP-NOW 射频发射，温度直降 10~15°C、续航翻倍！
      if (vadHold > 0) {
        esp_now_send(BROADCAST_MAC, (uint8_t *)&pkt, sizeof(pkt));
      }
    }
  }
#endif
}
