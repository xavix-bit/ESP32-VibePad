# ⌨️🎙️ ESP32-VibePad

> 博朗 / Dieter Rams 工业风全无线 AI Vibe Coding 宏键盘 + 可拔插磁吸自动充电无线领夹麦（基于 2.4G ESP-NOW「1 拖 2」免驱 USB 三合一架构）。

![ESP32-VibePad 实拍效果图](keycaps/00_整机透明双层键帽实拍效果图.jpg)

## ✨ 核心特性
- **免驱 USB 三合一接收器（`ESP32-S3-Zero`）**：插上 Windows / macOS 即刻识别为 **USB 键盘 + USB 鼠标（滚轮）+ USB 麦克风**，零后台常驻软件。
- **博朗风三明治撞色机身**：`104 × 96 mm` 7° 悬浮内收底座，4 件套 100% 零支撑纯原生 OpenSCAD 设计（`hardware/vibe_coding_macropad.scad`）。
- **可拔插 2P 磁吸无线迷你麦（`Seeed XIAO ESP32S3` + `INMP441`）**：平时吸附在键盘顶部凹槽与键盘一根 Type-C 线同充；打游戏/开会时拔下磁吸在衣领上（DJI Mic 佩戴法），彻底告别键盘敲击噪声。
- **8 颗定制透明双层 1U 键帽**：
  - 第一排：`语音麦克风 (Typeless)` | `Gemini` | `Claude` | `OpenAI`
  - 第二排：`Cursor` | `Vibe Coding >_` | `Git 分支` | `Enter ⏎`
- **金属旋钮 + 0.96 寸 OLED 联动**：
  - 短按切 3 档：`SCROLL`（丝滑滚轮） ↔ `VOLUME`（音量/双击静音） ↔ `POWER / SYS`（**左拧 3 格自动锁屏，右拧 3 格直连 Wi-Fi 发 Wake-on-LAN 魔术封包远程开机**）
  - 长按 0.8s 进 OLED 设置菜单：一键切换 **`WIN / MAC`** 双系统预设（断电记忆）、滚轮速度与麦克风增益。
- **单文件网页版双系统改键驱动（Chrome / Edge WebSerial）**：独立 `🪟 Windows` / `🍎 macOS` 双标签页 + `Ctrl ↔ ⌘Cmd` 一键同步 + WoL 远程开机参数配置，全部永久保存至 ESP32-S3 NVS 闪存。

## 📁 目录结构
- `hardware/`：宏键盘与迷你无线麦 OpenSCAD 3D 模型
- `keycaps/`：全套 8 颗 1:1 定制键帽印刷原图与预览图
- `firmware_tests/`：已实测通过的 INMP441 / 免驱 USB 麦克风 / OLED 基础验证固件
