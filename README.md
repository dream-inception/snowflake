# Snowflake Light ❄️

**[中文](README_CN.md) | English**

A multifunctional smart light based on **ESP32-S3**, featuring voice control, touch interaction, Wi-Fi CSI motion detection, Apple HomeKit, and a web control panel.

**Hardware design (PCB & schematic):** [OSHWHUB](https://oshwhub.com/it_zzc/snowflake)

## Features

### Lighting

- **Tunable white bar** — 6-channel PWM (warm/cold pairs), adjustable brightness and color temperature
- **RGB ring** — 12x WS2812 addressable LEDs with HSV color control
- **Status indicator** — 1x WS2812 for system state feedback
- **Scene effects** — Rainbow spin, bidirectional chase, breathing, rotating arrow, ring wave, breathing ring, radar scan, three-light chase
- **Music reactive** — Real-time audio visualization on the ring via I2S microphone

### Control

- **Voice** — Wake word + Chinese command recognition (ESP-SR WakeNet + MultiNet)
- **Touch** — 7 capacitive touch buttons for brightness, color temperature, mode switching, and factory reset
- **Web UI** — Built-in web server with a responsive SPA control panel (SPIFFS)
- **Apple HomeKit** — Full HAP light accessory with brightness, hue, and saturation
- **BLE HID** — Bluetooth remote shutter for phone camera (photo & video)
- **Bemfa MQTT** — Optional cloud control via [Bemfa](https://bemfa.com) (disabled by default)

### Smart Nightlight

- Configurable sleep/wake time windows via SNTP
- **Wi-Fi CSI motion detection** — Radar-based human presence sensing triggers wake light
- Wake alarm with buzzer and light animation

## Hardware

| Component | GPIO | Description |
|-----------|------|-------------|
| WS2812 Ring | 40 | 12 RGB LEDs |
| WS2812 Indicator | 39 | 1 status LED |
| PWM Bar (warm/cold) | 12, 13, 38, 45, 46, 8 | 6-channel tunable white |
| Buzzer | 15 | Passive buzzer |
| I2S Microphone | SD:10, CLK:11, WS:14 | Digital MEMS mic |
| Touch Buttons | 1, 2, 3, 4, 5, 6, 9 | 7 capacitive touch pads |

**MCU:** ESP32-S3 @ 240 MHz, 8 MB Flash (QIO 80 MHz), Octal PSRAM

## Project Structure

```
├── CMakeLists.txt              # ESP-IDF project configuration
├── partitions.csv              # Custom partition table (OTA, SPIFFS, models)
├── sdkconfig.defaults          # Default Kconfig (ESP32-S3, CSI, BLE, speech)
├── components/
│   └── esp-csi/                # Wi-Fi CSI radar (prebuilt library)
│       ├── CMakeLists.txt
│       ├── include/esp_radar.h
│       └── lib/esp32s3/libesp_csi.a
└── main/
    ├── idf_component.yml       # Dependencies (dream-inception, HomeKit)
    ├── app_main.c              # Application entry, orchestration
    ├── light_driver.c/h        # LED bar + ring + indicator driver
    ├── csi_detect.c/h          # Wi-Fi CSI motion detection
    ├── wireless_control.h      # Control interface declarations
    ├── wireless_control_webserver.c   # HTTP REST API + SPIFFS web server
    ├── wireless_control_homekit.c     # Apple HomeKit accessory
    ├── wireless_control_bemfa.c       # Bemfa MQTT (optional)
    └── web_front/              # Web UI (HTML/CSS/JS)
        ├── index.html
        ├── style.css
        └── script.js
```

## Dependencies

| Component | Source |
|-----------|--------|
| `dream-inception/led` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/speech` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/touchpad` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/wifi` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/ble` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/audio` | [software_common](https://github.com/dream-inception/software_common) |
| `dream-inception/utils` | [software_common](https://github.com/dream-inception/software_common) |
| HomeKit (HAP) | [esp-homekit-sdk](https://github.com/espressif/esp-homekit-sdk) |
| Wi-Fi CSI Radar | Prebuilt library in `components/esp-csi/` |

## Build & Flash

### Prerequisites

- [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) >= v5.1

### Steps

```bash
# Set up ESP-IDF environment
source $IDF_PATH/export.sh

# Build the project
idf.py build

# Flash to device (replace PORT with your serial port)
idf.py -p PORT flash

# Monitor serial output
idf.py -p PORT monitor
```

## Web API

The built-in web server provides the following REST endpoints:

| Method | Endpoint | Description |
|--------|----------|-------------|
| GET | `/device-status` | Device status (Wi-Fi, BLE, HomeKit, CSI) |
| POST | `/network-config` | Set Wi-Fi SSID and password |
| POST | `/white-settings` | Set bar brightness, color temperature, on/off |
| POST | `/color-settings` | Set ring HSV color |
| POST | `/scene-selection` | Switch scene effect |
| POST | `/nightlight-config` | Configure nightlight schedule and CSI |
| POST | `/page-switch` | Notify current UI page |

## HomeKit Setup

- **Setup code:** `111-22-111`
- **Setup ID:** `ES34`
- The device advertises as a light bulb accessory with brightness, hue, and saturation.

## Wi-Fi CSI Motion Detection

The snowflake light uses Wi-Fi Channel State Information (CSI) for radar-based motion detection. When enabled in nightlight mode, it can detect human movement without any additional sensors by analyzing Wi-Fi signal variations between the device and the router.

## License

GPL-3.0
