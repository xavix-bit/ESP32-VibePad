// ============================================================================
// ESP32-VibePad 2.4G 无线迷你麦发送端 v1.3.2 (烧录到 Seeed XIAO ESP32S3)
//
// ✨ v1.3.2 终极版：
//   - 256 点 STFT 维纳谱减 + 90Hz 高通 + 133/266Hz 窄带陷波 + -46dB 纯黑静音底噪
//   - 80MHz 低温省电 + WIFI_PS_MIN_MODEM + 智能 VAD 静音停发 + 15 分钟无声自动 Deep Sleep
//   - 无线云端 OTA 后台 (http://vibemic.local)：3 秒内连续开关机 3 次自动进入！
//     支持浏览器代拉云端一键升级、2.4G Wi-Fi 扫描、网页在线调音量/降噪/休眠时长
//
// Arduino IDE 烧录设置：
//   Board: XIAO_ESP32S3 | USB Mode: Hardware CDC and JTAG
// ============================================================================

#define TEST_TONE_MODE 0

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_sleep.h>
#include <ESP_I2S.h>
#include <math.h>
#include "ota_config.h"

const char*    FW_VER          = "v1.3.4";
const uint8_t  WIFI_CH         = 6;
const uint16_t PKT_MAGIC       = 0xA55A;
const int      SAMPLES_PER_PKT = 120; // 7.5 ms @ 16kHz
const uint32_t SAMPLE_RATE     = 16000;

// Seeed XIAO ESP32S3 引脚映射 (D1..D4 = GPIO 2,3,4,5)
const int PIN_SCK = 2;  // D1
const int PIN_WS  = 3;  // D2
const int PIN_SD  = 4;  // D3
const int PIN_LR  = 5;  // D4
const int PIN_LED = 21; // XIAO ESP32S3 板载橙色 LED (低电平点亮)

// 音频增益与降噪参数 (支持网页后台在线微调并保存至 NVS)
const int   MIC_GAIN_SHIFT  = 14;
float       voiceGain       = 2.15f;   // 1.0 ~ 4.0
float       oversubAlpha    = 1.65f;   // 1.0 ~ 2.4
int         sleepMinutes    = 15;      // 0=关闭自动休眠, 默认 15 分钟
const float COMP_THRESH     = 12000.0f;
const float SPEC_GAIN_FLOOR = 0.10f;
const float SILENCE_FLOOR   = 0.005f;  // -46dB 纯黑静音底噪
const int   VAD_HOLD_FRAMES = 75;      // 75 * 8ms = 600ms 尾音保持

// 256-pt STFT (50% overlap, 128-sample hop = 8.0ms)
static constexpr int FFT_N = 256;
static constexpr int HOP   = 128;
static constexpr int BINS  = FFT_N / 2 + 1;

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

Preferences prefs;
WebServer   web(80);
bool        otaMode      = false;
bool        bootCleared  = false;
uint32_t    bootMs       = 0;
uint32_t    lastVoiceMs  = 0;
String      wifiSsid     = "";
String      wifiPass     = "";
String      otaUrl       = "";

I2SClass i2s;
int32_t i2sBuf[SAMPLES_PER_PKT * 2];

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

float   inFifo[512];
int     inHead = 0, inTail = 0, inCount = 0;
int16_t outFifo[512];
int     outHead = 0, outTail = 0, outCount = 0;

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

void blinkLed(int times, int onMs, int offMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(PIN_LED, LOW);  delay(onMs);
    digitalWrite(PIN_LED, HIGH); delay(offMs);
  }
}

void initStftTables() {
  for (int i = 0; i < FFT_N; i++) {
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
  for (int i = 1, j = 0; i < FFT_N; i++) {
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) {
      float tr = re[i]; re[i] = re[j]; re[j] = tr;
      float ti = im[i]; im[i] = im[j]; im[j] = ti;
    }
  }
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
    for (int i = 0; i < FFT_N; i++) { re[i] *= invN; im[i] *= invN; }
  }
}

void processStftHop() {
  for (int i = 0; i < FFT_N; i++) {
    fftRe[i] = stftFrame[i] * winTbl[i];
    fftIm[i] = 0.0f;
  }
  fft256(fftRe, fftIm, false);

  float psd[BINS];
  float voiceSig = 0.0f, voiceNoise = 0.0f;
  int peakHits = 0;
  for (int k = 0; k < BINS; k++) {
    psd[k] = fftRe[k] * fftRe[k] + fftIm[k] * fftIm[k];
    if (k >= 3 && k <= 48) {
      voiceSig   += psd[k];
      voiceNoise += noisePsd[k];
      if (psd[k] > noisePsd[k] * 3.4f && psd[k] > 7.5e4f) peakHits++;
    }
  }

  frameCount++;
  bool calibrating = (frameCount <= 35);
  float snrVoice = voiceSig / (voiceNoise + 1.0f);
  bool isSpeech = (!calibrating) && (snrVoice > 1.55f || peakHits >= 3);

  if (isSpeech) {
    vadHold = VAD_HOLD_FRAMES;
    lastVoiceMs = millis();
  } else if (vadHold > 0) {
    vadHold--;
  }

  for (int k = 0; k < BINS; k++) {
    if (calibrating) {
      noisePsd[k] = (frameCount == 1) ? psd[k] : (noisePsd[k] * 0.80f + psd[k] * 0.20f);
    } else if (vadHold == 0 && snrVoice < 1.30f) {
      float a = (psd[k] < noisePsd[k]) ? 0.06f : 0.012f;
      noisePsd[k] += (psd[k] - noisePsd[k]) * a;
    } else if (psd[k] < noisePsd[k]) {
      noisePsd[k] += (psd[k] - noisePsd[k]) * 0.04f;
    }
  }

  float rawG[BINS];
  rawG[0] = 0.0f;
  rawG[1] = 0.0f;
  for (int k = 2; k < BINS; k++) {
    float g = 1.0f - (oversubAlpha * noisePsd[k]) / (psd[k] + 1.0f);
    if (g < SPEC_GAIN_FLOOR) g = SPEC_GAIN_FLOOR;
    if (g > 1.0f) g = 1.0f;
    rawG[k] = g;
  }

  for (int k = 0; k < BINS; k++) {
    float fg = rawG[k];
    if (k >= 2 && k < BINS - 1) fg = 0.25f * rawG[k - 1] + 0.50f * rawG[k] + 0.25f * rawG[k + 1];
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

  fft256(fftRe, fftIm, true);

  float targetEnv = (vadHold > 0) ? 1.0f : SILENCE_FLOOR;
  for (int i = 0; i < HOP; i++) {
    float sample = olaTail[i] + fftRe[i] * winTbl[i];
    olaTail[i]   = fftRe[i + HOP] * winTbl[i + HOP];

    envGain += (targetEnv - envGain) * (targetEnv > envGain ? 0.15f : 0.016f);
    float v = sample * voiceGain * envGain;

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

// -------------------- 无线 OTA 与音质调参后台 (http://vibemic.local) --------------------
void enterMicSetupMode() {
  otaMode = true;
  setCpuFrequencyMhz(160);
  blinkLed(4, 60, 60);

  bool ok = false;
  if (!wifiSsid.isEmpty()) {
    WiFi.mode(WIFI_STA);
    WiFi.setTxPower(WIFI_POWER_7dBm); // 适配 250mAh 小电池，防止大电流峰值拉低电压导致连网失败
    WiFi.begin(wifiSsid.c_str(), wifiPass.c_str());
    // 延长至 14 秒等待中文 SSID + 路由器 DHCP 分配完成，减少误掉回 AP 模式
    for (int i = 0; i < 70 && WiFi.status() != WL_CONNECTED; i++) {
      digitalWrite(PIN_LED, (i & 1) ? HIGH : LOW);
      delay(200);
    }
    ok = (WiFi.status() == WL_CONNECTED);
  }
  if (ok) {
    MDNS.begin("vibemic");
  } else {
    WiFi.mode(WIFI_AP_STA);
    WiFi.setTxPower(WIFI_POWER_7dBm);
    WiFi.softAP("VibePad-Mic-Setup");
  }
  digitalWrite(PIN_LED, LOW); // 后台模式常亮提示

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
    String html = R"VMHTML(<!doctype html><html lang="zh-CN" class="dark-theme"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>VibeMic 无线后台</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link href="https://fonts.googleapis.com/css2?family=JetBrains+Mono:wght@500;600;700&family=Noto+Sans+SC:wght@400;500;600;700&family=Nunito:wght@600;700;800&display=swap" rel="stylesheet">
<style>
:root{--bg:#111111;--card:#1F1F1F;--card2:rgba(255,255,255,.06);--elev:#2B2B2B;--bd:rgba(255,255,255,.10);--bd2:rgba(255,255,255,.24);--ink:#FFFFFF;--ink2:rgba(255,255,255,.64);--muted:rgba(255,255,255,.42);--pri:#E55F2E;--pri-hv:#F06D3E;--pri-s:rgba(229,95,46,.15);--ok:#11C468;--ok-s:rgba(17,196,104,.15);--nav:linear-gradient(90deg,#1C365B 0%,#3950AE 53%,#713A7E 100%);--plinth:linear-gradient(180deg,rgba(239,241,255,.09) 0%,rgba(255,255,255,0) 100%);--mono:"JetBrains Mono",ui-monospace,Menlo,Consolas,monospace}
*{box-sizing:border-box}body{margin:0;min-height:100dvh;font-family:"Nunito","Noto Sans SC","HarmonyOS Sans SC","PingFang SC",sans-serif;font-variant-numeric:tabular-nums;background:var(--bg);color:var(--ink)}
button,input,select{font-family:inherit;color:inherit}button{cursor:pointer}
.ic{width:17px;height:17px;fill:none;stroke:currentColor;stroke-width:1.8;stroke-linecap:round;stroke-linejoin:round;flex-shrink:0}
.shell{display:flex;min-height:100dvh;padding:16px;gap:16px;max-width:960px;margin:0 auto}
.rail{width:206px;flex-shrink:0;background:var(--card);border:1px solid var(--bd);border-radius:14px;padding:18px 12px 14px;display:flex;flex-direction:column}
.wm{text-align:center;font-size:20px;font-weight:800;letter-spacing:-.03em;padding:2px 0 16px}.wm span{color:var(--pri)}
.dev-box{padding:11px 12px;border-radius:11px;background:var(--card2);border:1px solid var(--bd);margin-bottom:14px}
.dev-box b{display:block;font-size:12.5px}.dev-box span{display:block;font-size:11px;color:var(--ok);font-family:var(--mono);margin-top:3px}
.navs{display:flex;flex-direction:column;gap:4px;flex:1}
.nav{width:100%;height:40px;padding:0 12px;border-radius:10px;border:none;background:transparent;color:var(--ink2);font-size:13px;font-weight:700;display:flex;align-items:center;gap:10px;text-align:left}
.nav:hover{background:var(--card2);color:var(--ink)}.nav.active{background:var(--nav);color:#fff}
.ver{text-align:center;font-size:11px;color:var(--muted);font-family:var(--mono);padding-top:10px;border-top:1px solid var(--bd)}
.main{flex:1;min-width:0;display:flex;flex-direction:column;gap:14px}
.topbar{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:6px 4px}
.topbar h2{margin:0;font-size:20px;font-weight:800}
.pane{display:none}.pane.active{display:block}
.card{background:var(--card);border:1px solid var(--bd);border-radius:16px;padding:20px}
.plinth{border-radius:14px;background:var(--plinth);padding:18px;border:1px solid var(--bd);margin-bottom:14px}
.vgrid{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:8px}
.vnum{font-family:var(--mono);font-size:22px;font-weight:700}
.tag{font-family:var(--mono);font-size:11px;font-weight:700;padding:3px 9px;border-radius:6px;background:var(--card2);color:var(--ink2);border:1px solid var(--bd)}
.tag.ok{background:var(--ok-s);color:var(--ok);border-color:rgba(17,196,104,.3)}.tag.new{background:var(--pri-s);color:var(--pri);border-color:rgba(229,95,46,.35)}
label{display:block;font-size:12px;font-weight:700;color:var(--ink2);margin:14px 0 6px}label:first-of-type{margin-top:0}
input[type=text],input[type=password],select{width:100%;height:42px;padding:0 13px;border-radius:10px;border:1px solid var(--bd2);background:var(--elev);font-size:13.5px;outline:none}
input[type=range]{width:100%;accent-color:var(--pri)}
.row{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
.btn{height:40px;padding:0 20px;border-radius:999px;border:none;background:var(--pri);color:#fff;font-weight:700;font-size:13px;display:inline-flex;align-items:center;justify-content:center;gap:6px;white-space:nowrap}
.btn:hover{background:var(--pri-hv)}.btn:disabled{opacity:.5;cursor:not-allowed}
.btn.sec{background:var(--card2);color:var(--ink);border:1px solid var(--bd)}.btn.ok{background:var(--ok)}.btn.sm{height:34px;padding:0 14px;font-size:12.5px}
.muted{font-size:12.5px;color:var(--ink2);line-height:1.6}
.prog{display:none;margin-top:14px}.prog.show{display:block}
.pbar{height:8px;border-radius:99px;background:var(--card2);overflow:hidden;border:1px solid var(--bd)}
.pfill{height:100%;width:0%;background:var(--pri);border-radius:99px;transition:width .18s}
.ptxt{display:flex;justify-content:space-between;font-size:12px;color:var(--ink2);font-family:var(--mono);margin-top:6px}
.wlist{margin:10px 0 4px;display:grid;gap:6px;max-height:200px;overflow-y:auto}
.witem{display:flex;align-items:center;justify-content:space-between;padding:10px 13px;border-radius:10px;background:var(--card2);border:1px solid var(--bd);cursor:pointer;font-size:13px}
.witem:hover{border-color:var(--pri);background:var(--pri-s)}
.dropzone{border:1.5px dashed var(--bd2);border-radius:12px;padding:16px;text-align:center;background:var(--card2);cursor:pointer;display:block}.dropzone input{display:none}
details{margin-top:14px}summary{font-size:12.5px;font-weight:700;color:var(--muted);cursor:pointer}
.toast{position:fixed;bottom:20px;left:50%;transform:translateX(-50%) translateY(14px);background:#2B2B2B;color:#fff;padding:10px 18px;border-radius:12px;font-size:13px;font-weight:600;opacity:0;pointer-events:none;transition:.2s;z-index:99;border:1px solid rgba(255,255,255,.14)}
.toast.show{opacity:1;transform:translateX(-50%) translateY(0)}
@media(max-width:740px){.shell{flex-direction:column;padding:12px}.rail{width:100%;padding:12px}.dev-box,.ver{display:none}.navs{flex-direction:row}.nav{justify-content:center;padding:0 8px}}
</style></head><body><div class="shell">
<aside class="rail">
  <div class="wm">Vibe<span>Mic</span></div>
  <div class="dev-box"><b>)VMHTML" + staState + R"VMHTML(</b><span>)VMHTML" + curIp + R"VMHTML(</span></div>
  <nav class="navs">
    <button class="nav active" data-t="ota" onclick="goTab('ota')">无线升级</button>
    <button class="nav" data-t="dsp" onclick="goTab('dsp')">音质与休眠</button>
    <button class="nav" data-t="wifi" onclick="goTab('wifi')">Wi-Fi 配网</button>
  </nav>
  <div class="ver">MiniMic )VMHTML" + String(FW_VER) + R"VMHTML(</div>
</aside>
<main class="main">
  <div class="topbar">
    <h2 id="pageTitle">迷你麦无线升级</h2>
    <button class="btn sec sm" onclick="exitSetup()">回到麦克风模式</button>
  </div>

  <div class="pane active" id="p-ota">
    <div class="card">
      <div class="plinth">
        <div class="vgrid">
          <div><div class="muted">当前固件</div><div class="vnum">)VMHTML" + String(FW_VER) + R"VMHTML(</div></div>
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
          <input type="text" id="otaUrl" value=")VMHTML" + otaUrl + R"VMHTML(" placeholder="https://your-domain.example/version.json" style="flex:1">
          <button class="btn sec sm" onclick="saveFields({ota:gid('otaUrl').value.trim()},false)">保存</button>
        </div>
        <label>本地 .bin 固件上传</label>
        <label class="dropzone">
          <input type="file" id="binFile" accept=".bin" onchange="uploadLocalBin(this.files[0])">
          <div style="font-weight:700;font-size:13.5px">点击选择本地 tx_minimic.bin</div>
        </label>
      </details>
    </div>
  </div>

  <div class="pane" id="p-dsp">
    <div class="card">
      <label>人声拾音增益：<span id="gVal" class="tag">)VMHTML" + String(voiceGain, 2) + R"VMHTML(</span></label>
      <input type="range" id="gain" min="1.0" max="4.0" step="0.05" value=")VMHTML" + String(voiceGain, 2) + R"VMHTML(" oninput="gid('gVal').textContent=Number(this.value).toFixed(2)">
      <label>频域降噪强度：<span id="aVal" class="tag">)VMHTML" + String(oversubAlpha, 2) + R"VMHTML(</span></label>
      <input type="range" id="alpha" min="1.0" max="2.4" step="0.05" value=")VMHTML" + String(oversubAlpha, 2) + R"VMHTML(" oninput="gid('aVal').textContent=Number(this.value).toFixed(2)">
      <label>无声自动深休眠（防忘关开关，唤醒只需重拨开关）</label>
      <select id="smin">
        <option value="0")VMHTML" + String(sleepMinutes == 0 ? " selected" : "") + R"VMHTML(>关闭自动深休眠</option>
        <option value="5")VMHTML" + String(sleepMinutes == 5 ? " selected" : "") + R"VMHTML(>5 分钟无声休眠</option>
        <option value="10")VMHTML" + String(sleepMinutes == 10 ? " selected" : "") + R"VMHTML(>10 分钟无声休眠</option>
        <option value="15")VMHTML" + String(sleepMinutes == 15 ? " selected" : "") + R"VMHTML(>15 分钟无声休眠 (推荐)</option>
        <option value="30")VMHTML" + String(sleepMinutes == 30 ? " selected" : "") + R"VMHTML(>30 分钟无声休眠</option>
      </select>
      <div class="row" style="margin-top:16px">
        <button class="btn" style="flex:1" onclick="saveFields({gain:gid('gain').value,alpha:gid('alpha').value,smin:gid('smin').value},true)">保存并重启生效</button>
      </div>
    </div>
  </div>

  <div class="pane" id="p-wifi">
    <div class="card">
      <div class="row" style="justify-content:space-between;margin-bottom:8px">
        <span class="tag">)VMHTML" + staState + R"VMHTML(</span>
        <button class="btn sec sm" id="scanBtn" onclick="scanWifi()">扫描 2.4G Wi-Fi</button>
      </div>
      <div id="wList" class="wlist"></div>
      <label>Wi-Fi 名称 (SSID)</label>
      <input type="text" id="ssid" value=")VMHTML" + wifiSsid + R"VMHTML(" placeholder="点上方扫描直接选择">
      <label>Wi-Fi 密码</label>
      <input type="password" id="pass" value=")VMHTML" + wifiPass + R"VMHTML(" placeholder="输入 Wi-Fi 密码">
      <div class="row" style="margin-top:16px">
        <button class="btn" style="flex:1" onclick="saveFields({ssid:gid('ssid').value.trim(),pass:gid('pass').value},true)">保存并重启连网</button>
      </div>
    </div>
  </div>
</main></div><div class="toast" id="toast"></div>
<script>
const CUR_VER=')VMHTML" + String(FW_VER) + R"VMHTML(';
const TITLES={ota:'迷你麦无线升级',dsp:'音质与自动休眠',wifi:'2.4G Wi-Fi 配网'};
const gid=id=>document.getElementById(id);let binUrl='';
function toast(m){const t=gid('toast');t.textContent=m;t.classList.add('show');clearTimeout(window._t);window._t=setTimeout(()=>t.classList.remove('show'),2400);}
function goTab(k){
  document.querySelectorAll('.pane').forEach(e=>e.classList.toggle('active',e.id==='p-'+k));
  document.querySelectorAll('.nav[data-t]').forEach(e=>e.classList.toggle('active',e.dataset.t===k));
  gid('pageTitle').textContent=TITLES[k]||'无线后台';
  if(k==='wifi'&&!gid('wList').children.length) scanWifi();
}
async function saveFields(obj,reboot){
  const p=new URLSearchParams();Object.entries(obj).forEach(([k,v])=>p.append(k,v));
  if(reboot) p.append('reboot','1');
  try{const r=await fetch('/api/save',{method:'POST',body:p});toast(r.ok?(reboot?'已保存，迷你麦正在重启...':'已保存'):'保存失败');}
  catch(e){toast('请求失败：'+e.message);}
}
async function exitSetup(){toast('正在重启回到无线麦克风模式...');fetch('/api/exit',{method:'POST'}).catch(()=>{});}
async function scanWifi(){
  const btn=gid('scanBtn'),el=gid('wList');btn.disabled=true;btn.textContent='扫描中...';
  try{
    const list=await (await fetch('/api/scan')).json();list.sort((a,b)=>b.r-a.r);
    el.innerHTML=list.length?list.map(w=>`<div class="witem" onclick="gid('ssid').value='${w.s.replace(/'/g,"\\'")}';gid('pass').focus()"><b>${w.s}</b><span class="tag">${w.r}dBm</span></div>`).join(''):'<div class="muted">未搜到 2.4G Wi-Fi</div>';
  }catch(e){el.innerHTML='<div class="muted">扫描失败</div>';}
  btn.disabled=false;btn.textContent='重新扫描';
}
async function checkCloud(){
  const u=gid('otaUrl').value.trim(),b=gid('otaBadge');
  if(!u){b.textContent='未配置';return;}
  b.className='tag';b.textContent='检查中';
  try{
    const d=await (await fetch(u+'?t='+Date.now())).json();
    binUrl=d.micUrl||'';
    gid('cloudVer').textContent=d.version||'--';
    gid('otaNote').textContent=(d.notes||'最新稳定版')+(d.builtAt?'  '+d.builtAt:'');
    const hasNew=d.version&&d.version!==CUR_VER;
    b.className='tag '+(hasNew?'new':'ok');b.textContent=hasNew?'发现新版本':'已是最新';
    gid('otaGo').style.display=binUrl?'inline-flex':'none';
    gid('otaGo').textContent=hasNew?('一键升级到 '+d.version):('重新刷入 '+d.version);
  }catch(e){b.className='tag';b.textContent='离线';gid('otaNote').textContent='若当前为 AP 热点模式，请先切到「Wi-Fi 配网」连上家里网络。';}
}
function pushBlob(blob){
  return new Promise((res,rej)=>{
    const prog=gid('otaProg'),fill=gid('otaFill'),step=gid('otaStep'),pct=gid('otaPct');
    prog.classList.add('show');step.textContent='正在写入迷你麦 Flash...';
    const fd=new FormData();fd.append('fw',blob,'tx_minimic.bin');
    const xhr=new XMLHttpRequest();xhr.open('POST','/ota?size='+blob.size);
    xhr.upload.onprogress=e=>{if(e.lengthComputable){const p=Math.round(e.loaded*100/e.total);fill.style.width=p+'%';pct.textContent=p+'%';}};
    xhr.onload=()=>{if(xhr.status===200){fill.style.width='100%';pct.textContent='100%';step.textContent='升级完成，正在重启...';setTimeout(()=>{fill.style.background='var(--ok)';step.textContent='升级成功，已回到无线麦克风模式（可关闭本页）';},3000);res();}else rej(new Error(xhr.responseText||'HTTP '+xhr.status));};
    xhr.onerror=()=>rej(new Error('传输中断'));xhr.send(fd);
  });
}
async function startCloudOta(){
  if(!binUrl) return;const btn=gid('otaGo');btn.disabled=true;
  gid('otaProg').classList.add('show');gid('otaStep').textContent='拉取云端固件...';gid('otaFill').style.width='15%';gid('otaPct').textContent='15%';
  try{const r=await fetch(binUrl+'?t='+Date.now());if(!r.ok)throw new Error('HTTP '+r.status);await pushBlob(await r.blob());toast('升级完成，即将重启');}
  catch(e){toast('失败：'+e.message);btn.disabled=false;}
}
async function uploadLocalBin(f){if(!f)return;try{await pushBlob(f);toast('上传完成，正在重启');}catch(e){toast('失败：'+e.message);}}
checkCloud();
</script></body></html>)VMHTML";
    web.send(200, "text/html", html);
  });

  web.on("/api/save", HTTP_POST, []() {
    bool wifiChanged = web.hasArg("ssid");
    if (wifiChanged)         { wifiSsid = web.arg("ssid"); prefs.putString("ssid", wifiSsid); }
    if (web.hasArg("pass"))  { wifiPass = web.arg("pass"); prefs.putString("pass", wifiPass); }
    if (web.hasArg("ota") && web.arg("ota").length() > 0) { otaUrl = web.arg("ota"); prefs.putString("ota", otaUrl); }
    if (web.hasArg("gain"))  { voiceGain = constrain(web.arg("gain").toFloat(), 1.0f, 4.0f); prefs.putFloat("gain", voiceGain); }
    if (web.hasArg("alpha")) { oversubAlpha = constrain(web.arg("alpha").toFloat(), 1.0f, 2.4f); prefs.putFloat("alpha", oversubAlpha); }
    if (web.hasArg("smin"))  { sleepMinutes = constrain(web.arg("smin").toInt(), 0, 60); prefs.putInt("smin", sleepMinutes); }
    bool reboot = web.hasArg("reboot") && web.arg("reboot") == "1";
    // 配完 Wi-Fi 重启后自动留在后台连家里网，无需再手动三拨开关
    if (reboot && wifiChanged) prefs.putUChar("bc", 3);
    web.send(200, "application/json", "{\"ok\":true}");
    if (reboot) { delay(400); ESP.restart(); }
  });

  web.on("/api/exit", HTTP_POST, []() {
    web.send(200, "text/plain", "BYE");
    delay(400);
    ESP.restart();
  });

  web.on("/ota", HTTP_POST,
    []() { web.send(200, "text/plain", Update.hasError() ? "OTA FAILED" : "OTA OK"); delay(600); ESP.restart(); },
    []() {
      HTTPUpload& up = web.upload();
      if (up.status == UPLOAD_FILE_START) {
        size_t sz = (size_t)web.arg("size").toInt();
        Update.begin(sz > 0 ? sz : UPDATE_SIZE_UNKNOWN);
      } else if (up.status == UPLOAD_FILE_WRITE) {
        Update.write(up.buf, up.currentSize);
      } else if (up.status == UPLOAD_FILE_END) {
        Update.end(true);
      }
    }
  );

  web.begin();
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH); // 灭灯

  prefs.begin("vpmic", false);
  wifiSsid     = prefs.getString("ssid", "");
  wifiPass     = prefs.getString("pass", "");
  otaUrl       = prefs.getString("ota", DEFAULT_OTA_URL);
  if (otaUrl.isEmpty() && strlen(DEFAULT_OTA_URL) > 0) otaUrl = DEFAULT_OTA_URL;
  voiceGain    = constrain(prefs.getFloat("gain", 2.15f), 1.0f, 4.0f);
  oversubAlpha = constrain(prefs.getFloat("alpha", 1.65f), 1.0f, 2.4f);
  sleepMinutes = constrain(prefs.getInt("smin", 15), 0, 60);

  // 3 秒内连续开关机 3 次 -> 自动进入无线 OTA & 调参后台
  uint8_t bc = prefs.getUChar("bc", 0) + 1;
  if (bc >= 3) {
    prefs.putUChar("bc", 0);
    enterMicSetupMode();
    return;
  }
  prefs.putUChar("bc", bc);
  bootMs = millis();

  setCpuFrequencyMhz(80);
  Serial.begin(115200);
  blinkLed(2, 55, 65); // 开机轻闪 2 下提示有电，随后息灯省电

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
  notch133.initNotch((float)SAMPLE_RATE, 133.33f, 8.0f);
  notch266.initNotch((float)SAMPLE_RATE, 266.67f, 10.0f);
  initStftTables();

  pinMode(PIN_LR, OUTPUT);
  digitalWrite(PIN_LR, LOW);
  i2s.setPins(PIN_SCK, PIN_WS, -1, PIN_SD);
  i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH);
#endif
  lastVoiceMs = millis();
}

void loop() {
  if (otaMode) {
    web.handleClient();
    static bool mdnsStarted = false;
    if (!mdnsStarted && WiFi.status() == WL_CONNECTED) {
      mdnsStarted = true;
      MDNS.begin("vibemic");
    }
    delay(2);
    return;
  }

  // 正常开机稳定运行 3.5 秒后清零连击计数
  if (!bootCleared && (millis() - bootMs > 3500)) {
    bootCleared = true;
    prefs.putUChar("bc", 0);
  }

  // 超过设定分钟数无人说话 -> 自动进入 Deep Sleep (14uA 极低功耗，重拨开关唤醒)
  if (sleepMinutes > 0 && (millis() - lastVoiceMs > (uint32_t)sleepMinutes * 60000UL)) {
    i2s.end();
    esp_now_deinit();
    WiFi.mode(WIFI_OFF);
    digitalWrite(PIN_LED, HIGH);
    esp_deep_sleep_start();
  }

#if !TEST_TONE_MODE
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
      if (vadHold > 0) {
        esp_now_send(BROADCAST_MAC, (uint8_t *)&pkt, sizeof(pkt));
      }
    }
  }
#endif
}
