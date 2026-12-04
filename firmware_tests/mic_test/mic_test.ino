#include <ESP_I2S.h>

// 引脚定义 (对应 YD-ESP32-S3 丝印数字)
// INMP441: VDD->3V3, GND->GND, SCK->4, WS->5, SD->6, L/R->7(或GND)
const int PIN_SCK = 4;
const int PIN_WS  = 5;
const int PIN_SD  = 6;
const int PIN_LR  = 7; // 如果 L/R 直接插在 GND，这一脚空着也没影响

I2SClass i2s;

void setup() {
  // 直接指定 UART0 (CH343 串口)，无论 USB CDC On Boot 开或关都能在 COM3 看到数据
  Serial0.begin(115200);
  delay(500);

  // 把 GPIO 7 拉低作为 L/R 的 GND (左声道)
  pinMode(PIN_LR, OUTPUT);
  digitalWrite(PIN_LR, LOW);

  // 引脚顺序: BCLK(SCK), WS, DOUT(-1不用), DIN(SD)
  i2s.setPins(PIN_SCK, PIN_WS, -1, PIN_SD);

  // 改用双声道同时读取 L/R 两个声道，防止声道选错导致全 0
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
    Serial0.println("I2S 初始化失败，请检查开发板是否选了 ESP32S3 Dev Module！");
    while (1) {
      delay(1000);
    }
  }
  Serial0.println("INMP441 双声道诊断模式已启动...");
}

void loop() {
  int32_t pair[2] = {0, 0};
  int32_t peakL = 0, peakR = 0;

  for (int i = 0; i < 256; i++) {       
    if (i2s.readBytes((char*)pair, sizeof(pair)) == sizeof(pair)) {
      int32_t vL = abs(pair[0] >> 14);
      int32_t vR = abs(pair[1] >> 14);
      if (vL > peakL) peakL = vL;
      if (vR > peakR) peakR = vR;
    }
  }
  Serial0.print("L:");
  Serial0.print(peakL);
  Serial0.print("  R:");
  Serial0.println(peakR);
}
