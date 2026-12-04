#include <Wire.h>
#include <ESP_I2S.h>
#include <math.h>

// ============================================================================
// 第 1 关硬件零库验货程序：0.96 寸 OLED + 鹿小班 MAX98357A 音频板一键双测
// 适用开发板：YD-ESP32-23 (ESP32-S3-N16R8)，无需安装任何第三方库！
//
// 杜邦线一对一接线表：
// 【1】0.96 寸 OLED (4 针 IIC) --> ESP32-S3-N16R8
//      GND --> GND
//      VCC --> 3V3
//      SCL --> 9
//      SDA --> 8
//
// 【2】鹿小班 MicroDeer 音频板 (仅接喇叭 5 根线，WS/SCK/SD 先空着)
//      VCC   --> 3V3   (千万接 3V3，安全保护同板 ICS43434 麦克风！)
//      GND   --> GND
//      LRCLK --> 15
//      BCLK  --> 16
//      DIN   --> 17
// ============================================================================

const int OLED_SDA  = 8;
const int OLED_SCL  = 9;

const int SPK_LRCLK = 15;
const int SPK_BCLK  = 16;
const int SPK_DIN   = 17;

uint8_t oledAddr = 0x3C;
bool oledFound = false;
uint8_t fb[128 * 8]; // 128x64 单色显存 (8 页 x 128 列)

I2SClass i2s;

// -------------------- 极简 5x7 像素字库 (仅需 "VIBE AI OK" 字符) --------------------
const uint8_t* getGlyph(char c) {
  static const uint8_t G_V[5] = {0x1F, 0x20, 0x40, 0x20, 0x1F};
  static const uint8_t G_I[5] = {0x00, 0x41, 0x7F, 0x41, 0x00};
  static const uint8_t G_B[5] = {0x7F, 0x49, 0x49, 0x49, 0x36};
  static const uint8_t G_E[5] = {0x7F, 0x49, 0x49, 0x49, 0x41};
  static const uint8_t G_A[5] = {0x7E, 0x11, 0x11, 0x11, 0x7E};
  static const uint8_t G_O[5] = {0x3E, 0x41, 0x41, 0x41, 0x3E};
  static const uint8_t G_K[5] = {0x7F, 0x08, 0x14, 0x22, 0x41};
  static const uint8_t G_SP[5]= {0x00, 0x00, 0x00, 0x00, 0x00};
  switch (c) {
    case 'V': return G_V; case 'I': return G_I; case 'B': return G_B;
    case 'E': return G_E; case 'A': return G_A; case 'O': return G_O;
    case 'K': return G_K; default:  return G_SP;
  }
}

void fbClear() { memset(fb, 0, sizeof(fb)); }

void fbPixel(int x, int y, bool on = true) {
  if (x < 0 || x >= 128 || y < 0 || y >= 64) return;
  if (on) fb[(y >> 3) * 128 + x] |= (1 << (y & 7));
  else    fb[(y >> 3) * 128 + x] &= ~(1 << (y & 7));
}

void fbRect(int x, int y, int w, int h) {
  for (int i = x; i < x + w; i++)
    for (int j = y; j < y + h; j++)
      fbPixel(i, j, true);
}

void fbText2x(int x, int y, const char* s) {
  while (*s) {
    const uint8_t* g = getGlyph(*s++);
    for (int col = 0; col < 5; col++) {
      for (int row = 0; row < 7; row++) {
        if (g[col] & (1 << row)) {
          fbRect(x + col * 2, y + row * 2, 2, 2);
        }
      }
    }
    x += 12;
  }
}

void oledCmd(uint8_t c) {
  Wire.beginTransmission(oledAddr);
  Wire.write(0x00);
  Wire.write(c);
  Wire.endTransmission();
}

void oledInit() {
  Wire.begin(OLED_SDA, OLED_SCL);
  Wire.setClock(400000);
  for (uint8_t addr : {(uint8_t)0x3C, (uint8_t)0x3D}) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      oledAddr = addr;
      oledFound = true;
      break;
    }
  }
  if (!oledFound) {
    Serial0.println("[OLED] 未检测到屏幕，请检查 GND/VCC/SCL(9)/SDA(8) 接线！");
    return;
  }
  Serial0.printf("[OLED] 检测成功！I2C 地址 = 0x%02X\n", oledAddr);

  // 兼容 SSD1306 / SSD1315 / SH1106 的页寻址初始化序列
  const uint8_t initSeq[] = {
    0xAE,       // 关显示
    0xD5, 0x80, // 时钟分频
    0xA8, 0x3F, // 64 行
    0xD3, 0x00, // 偏移 0
    0x40,       // 起始行 0
    0x8D, 0x14, // 开启内部电荷泵
    0x20, 0x02, // 页寻址模式 (SSD1306/1315/SH1106 全兼容!)
    0xA1,       // 左右正常
    0xC8,       // 上下正常
    0xDA, 0x12, // COM 配置
    0x81, 0xCF, // 高亮度
    0xD9, 0xF1,
    0xDB, 0x40,
    0xA4,       // 正常显示显存
    0xA6,       // 非反色
    0xAF        // 开显示
  };
  for (uint8_t c : initSeq) oledCmd(c);
}

void oledFlush() {
  if (!oledFound) return;
  for (uint8_t page = 0; page < 8; page++) {
    oledCmd(0xB0 + page);
    oledCmd(0x00);
    oledCmd(0x10);
    for (int col = 0; col < 128; col += 16) {
      Wire.beginTransmission(oledAddr);
      Wire.write(0x40);
      Wire.write(&fb[page * 128 + col], 16);
      Wire.endTransmission();
    }
  }
}

void drawVibeUI(const int bars[7]) {
  fbClear();
  // 外框细线
  for (int x = 0; x < 128; x++) { fbPixel(x, 0); fbPixel(x, 63); }
  for (int y = 0; y < 64; y++)  { fbPixel(0, y); fbPixel(127, y); }

  // 顶部标题 "VIBE AI"
  fbText2x(14, 7, "VIBE AI");
  // 右上角小电池图标
  fbRect(108, 8, 12, 7);
  fbRect(120, 10, 2, 3);

  // 分隔线
  for (int x = 6; x < 122; x += 2) fbPixel(x, 26);

  // 底部 7 根律动音频柱
  for (int i = 0; i < 7; i++) {
    int h = constrain(bars[i], 3, 28);
    fbRect(14 + i * 15, 58 - h, 10, h);
  }
  oledFlush();
}

// -------------------- MAX98357A 柔和正弦波播放 --------------------
void playNote(float freqHz, int durationMs) {
  const int sampleRate = 16000;
  const int totalSamples = (sampleRate * durationMs) / 1000;
  int16_t buf[256];
  int generated = 0;

  while (generated < totalSamples) {
    int chunk = min(256, totalSamples - generated);
    for (int i = 0; i < chunk; i++) {
      int idx = generated + i;
      // 柔和淡入淡出包络，避免“啪”的爆音
      float env = 1.0f;
      if (idx < 160) env = idx / 160.0f;
      else if (idx > totalSamples - 320) env = max(0.0f, (totalSamples - idx) / 320.0f);

      float s = (freqHz > 10.0f) ? sinf(2.0f * PI * freqHz * idx / sampleRate) : 0.0f;
      // 25% 舒适音量 (满分 32767 -> 约 7500)
      buf[i] = (int16_t)(s * env * 7500.0f);
    }
    i2s.write((uint8_t*)buf, chunk * sizeof(int16_t));
    generated += chunk;
  }
}

void setup() {
  Serial0.begin(115200);
  delay(400);
  Serial0.println("\n=== 第 1 关：OLED + MAX98357A 喇叭双测启动 ===");

  oledInit();

  // 初始化 I2S 音频输出: BCLK(16), LRCLK(15), DOUT->DIN(17), DIN(-1)
  i2s.setPins(SPK_BCLK, SPK_LRCLK, SPK_DIN, -1);
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO)) {
    Serial0.println("[SPK] I2S 初始化失败！");
  } else {
    Serial0.println("[SPK] I2S 功放初始化成功，即将播放开机音乐！");
  }
}

void loop() {
  // 轻快悦耳的开机和弦旋律 (C5 - E5 - G5 - C6 - G5 - E5 - C5)
  const float notes[]  = { 523.25, 659.25, 783.99, 1046.50, 783.99, 659.25, 523.25 };
  const int   durs[]   = { 220,    220,    220,    420,     200,    200,    450    };

  for (int k = 0; k < 7; k++) {
    int bars[7];
    for (int i = 0; i < 7; i++) {
      bars[i] = (i == k) ? 26 : (6 + ((i * 7 + k * 5) % 14));
    }
    drawVibeUI(bars);
    playNote(notes[k], durs[k]);
  }

  // 静音等待 2.5 秒后循环，屏幕继续轻微呼吸律动
  for (int t = 0; t < 10; t++) {
    int bars[7] = { 5, 8, 12, 16, 12, 8, 5 };
    bars[t % 7] += 8;
    drawVibeUI(bars);
    playNote(0, 250);
  }
}
