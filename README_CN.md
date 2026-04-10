# 多功能雪花灯 ❄️

**中文 | [English](README.md)**

一款基于 **ESP32-S3** 的多功能智能雪花灯，支持语音、触摸、APP 多种控制方式，集氛围灯、小夜灯、自拍神器等功能于一体。

**硬件设计（PCB & 原理图）：** [立创开源硬件平台](https://oshwhub.com/it_zzc/snowflake)

## 功能特性

### 灯光

- **可调色温灯条** — 6 路 PWM（冷暖各三路），支持亮度和色温调节
- **RGB 灯环** — 12 颗 WS2812 全彩 LED，支持 HSV 颜色控制
- **状态指示灯** — 1 颗 WS2812，用于系统状态反馈
- **场景特效** — 彩虹旋转、双向追逐、呼吸、旋转箭头、波浪扩散、呼吸灯环、雷达扫描、三灯追逐
- **音乐律动** — 通过 I2S 麦克风实时采集音频，灯环随节奏变化

### 控制方式

- **语音控制** — 唤醒词（"小爱同学"）+ 中文离线语音命令识别（ESP-SR WakeNet + MultiNet）
- **触摸控制** — 7 个电容触摸按键，控制亮度、色温、模式切换及恢复出厂设置
- **Web 控制** — 内置 Web 服务器，提供响应式单页控制面板（SPIFFS）
- **Apple HomeKit** — 完整的 HAP 灯具配件，支持亮度、色相、饱和度调节
- **蓝牙自拍** — BLE HID 蓝牙遥控快门，支持拍照和录像
- **巴法云 MQTT** — 可选的云端控制，通过 [巴法云](https://bemfa.com) 接入（默认关闭）

### 智能小夜灯

- 通过 SNTP 网络对时，支持配置入睡/起床时间窗口
- **Wi-Fi CSI 人体感应** — 基于 Wi-Fi 信号分析的雷达式人体存在检测，触发起夜灯
- 起床闹钟功能，支持蜂鸣器 + 灯光动画提醒

## 硬件

| 组件 | GPIO | 说明 |
|------|------|------|
| WS2812 灯环 | 40 | 12 颗 RGB LED |
| WS2812 指示灯 | 39 | 1 颗状态 LED |
| PWM 灯条（冷/暖） | 12, 13, 38, 45, 46, 8 | 6 路可调色温 |
| 蜂鸣器 | 15 | 无源蜂鸣器 |
| I2S 麦克风 | SD:10, CLK:11, WS:14 | 数字 MEMS 麦克风 |
| 触摸按键 | 1, 2, 3, 4, 5, 6, 9 | 7 个电容触摸 |

**主控：** ESP32-S3 @ 240 MHz，8 MB Flash（QIO 80 MHz），Octal PSRAM

## 工程结构

```
├── CMakeLists.txt              # ESP-IDF 工程配置
├── partitions.csv              # 自定义分区表（OTA、SPIFFS、模型）
├── sdkconfig.defaults          # 默认 Kconfig（ESP32-S3、CSI、BLE、语音）
├── components/
│   └── esp-csi/                # Wi-Fi CSI 雷达（预编译库）
│       ├── CMakeLists.txt
│       ├── include/esp_radar.h
│       └── lib/esp32s3/libesp_csi.a
└── main/
    ├── idf_component.yml       # 组件依赖（dream-inception、HomeKit）
    ├── app_main.c              # 应用入口，功能调度
    ├── light_driver.c/h        # LED 灯条 + 灯环 + 指示灯驱动
    ├── csi_detect.c/h          # Wi-Fi CSI 人体感应
    ├── wireless_control.h      # 无线控制接口声明
    ├── wireless_control_webserver.c   # HTTP REST API + SPIFFS Web 服务器
    ├── wireless_control_homekit.c     # Apple HomeKit 配件
    ├── wireless_control_bemfa.c       # 巴法云 MQTT（可选）
    └── web_front/              # Web 前端（HTML/CSS/JS）
        ├── index.html
        ├── style.css
        └── script.js
```

## 组件依赖

| 组件 | 来源 |
|------|------|
| `dream-inception/led` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/speech` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/touchpad` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/wifi` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/ble` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/audio` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/utils` | [software_common](https://github.com/dream-inception/software_common) |
| HomeKit (HAP) | [esp-homekit-sdk](https://github.com/espressif/esp-homekit-sdk) |
| Wi-Fi CSI 雷达 | 预编译库，位于 `components/esp-csi/` |

## 编译 & 烧录

### 前置条件

- [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) >= v5.1

### 步骤

```bash
# 配置 ESP-IDF 环境
source $IDF_PATH/export.sh

# 编译
idf.py build

# 烧录（将 PORT 替换为你的串口号）
idf.py -p PORT flash

# 查看串口日志
idf.py -p PORT monitor
```

## Web API

内置 Web 服务器提供以下 REST 接口：

| 方法 | 接口 | 说明 |
|------|------|------|
| GET | `/device-status` | 获取设备状态（Wi-Fi、BLE、HomeKit、CSI） |
| POST | `/network-config` | 配置 Wi-Fi（SSID、密码） |
| POST | `/white-settings` | 设置灯条亮度、色温、开关 |
| POST | `/color-settings` | 设置灯环 HSV 颜色 |
| POST | `/scene-selection` | 切换场景特效 |
| POST | `/nightlight-config` | 配置小夜灯时间和 CSI 感应 |
| POST | `/page-switch` | 通知当前页面 |

## HomeKit 配对

- **配对码：** `111-22-111`
- **Setup ID：** `ES34`
- 设备作为灯具配件广播，支持亮度、色相、饱和度调节。

## Wi-Fi CSI 人体感应

雪花灯利用 Wi-Fi 信道状态信息（CSI）实现雷达式人体感应。在小夜灯模式下开启后，通过分析设备与路由器之间 Wi-Fi 信号的细微变化来检测人体移动，无需额外传感器。

## 许可证

GPL-3.0
