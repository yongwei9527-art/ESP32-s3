# Seeed XIAO ESP32S3 Sense Board

This board profile targets the Seeed Studio XIAO ESP32S3 Sense module and adds voice assistant, OLED display, camera, PIR, and environmental sensor support for the Heisell Voice firmware.

## Hardware

Recommended hardware:

- Seeed Studio XIAO ESP32S3 Sense
- Onboard PDM microphone
- OV2640 camera module from the Sense expansion board
- 128x64 SSD1306 OLED display on I2C
- MAX98357A I2S amplifier and speaker
- Grove PIR sensor
- Grove HCHO analog sensor
- Optional BME680 environmental sensor on I2C

## Pin Mapping

| Function | GPIO | Notes |
| --- | --- | --- |
| PDM microphone SCK | GPIO42 | Onboard microphone clock |
| PDM microphone DIN | GPIO41 | Onboard microphone data |
| Speaker DIN | GPIO7 | MAX98357A DIN, XIAO D8 |
| Speaker BCLK | GPIO8 | MAX98357A BCLK, XIAO D9 |
| Speaker LRCK / WS | GPIO9 | MAX98357A LRC, XIAO D10 |
| Built-in LED | GPIO21 | Status LED |
| Boot button | GPIO0 | Chat toggle / Wi-Fi config during startup |
| OLED SDA | GPIO5 | I2C1 data |
| OLED SCL | GPIO6 | I2C1 clock |
| PIR sensor | GPIO2 | XIAO D1 / A1 |
| HCHO analog sensor | GPIO1 | XIAO A0 |
| Camera XCLK | GPIO10 | OV2640 |
| Camera SIOD | GPIO40 | OV2640 SCCB SDA |
| Camera SIOC | GPIO39 | OV2640 SCCB SCL |
| Camera PCLK | GPIO13 | OV2640 |
| Camera VSYNC | GPIO38 | OV2640 |
| Camera HREF | GPIO47 | OV2640 |
| Camera D0-D7 | GPIO15, GPIO17, GPIO18, GPIO16, GPIO14, GPIO12, GPIO11, GPIO48 | OV2640 data bus |

## Features

- Wi-Fi voice assistant firmware
- PDM microphone input
- I2S speaker output through MAX98357A
- SSD1306 OLED status display
- OV2640 camera capture support
- PIR motion detection
- HCHO air-quality reading through ADC
- Optional BME680 temperature, humidity, pressure, and gas readings
- Periodic environmental report support
- MCP tools for sensor and device interaction

## Build Configuration

Use the ESP32-S3 target:

```bash
idf.py set-target esp32s3
```

Then open menu configuration:

```bash
idf.py menuconfig
```

Select the board under:

```text
Xiaozhi Assistant
└── Board Type
    └── Seeed XIAO ESP32S3 Sense
```

The build profile in `config.json` enables:

```text
CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions/v2/8m.csv"
CONFIG_LANGUAGE_ZH_CN=y
CONFIG_OLED_SSD1306_128X64=y
CONFIG_SPIRAM_MODE_OCT=y
CONFIG_CAMERA_OV2640=y
```

## Build and Flash

```bash
idf.py build
idf.py -p <PORT> flash monitor
```

Examples:

```bash
idf.py -p COM3 flash monitor
idf.py -p /dev/ttyUSB0 flash monitor
```

## Board-to-Web / Server Communication Code

This board profile connects to the common Xiaozhi communication stack through the `Board` interface.

Important implementation points:

| Purpose | File | Notes |
| --- | --- | --- |
| Board registration | `xiao_esp32s3_sense_board.cc` | `DECLARE_BOARD(XiaoEsp32s3SenseBoard)` registers this board profile. |
| Microphone and speaker | `xiao_esp32s3_sense_board.cc` | `GetAudioCodec()` returns `NoAudioCodecSimplexPdm`, using the onboard PDM microphone and MAX98357A speaker pins. |
| Camera access | `xiao_esp32s3_sense_board.cc` | `GetCamera()` exposes the OV2640 camera to the common MCP camera tool. |
| Sensor data | `sensor_hub.cc` / `sensor_hub.h` | Reads PIR, HCHO, chip temperature, and optional BME680 data. |
| MCP sensor tools | `sensor_hub.cc` | `RegisterMcpTools()` exposes sensor information to the AI/server side. |
| Common voice channel | `../../protocols/websocket_protocol.cc` | Sends and receives OPUS audio through WebSocket. |
| Common protocol interface | `../../protocols/protocol.h` | Defines `AudioStreamPacket` and listen/MCP control messages. |
| Application routing | `../../application.cc` | Moves audio packets between `audio_service_` and the selected protocol. |

For a browser/web page scenario, this board does not normally talk directly to the browser. The board connects to a Xiaozhi-compatible backend through WebSocket or MQTT + UDP, and the browser page connects to the same backend.

```text
XIAO ESP32S3 Sense
  mic / speaker / camera / sensors
        ↓
xiao_esp32s3_sense_board.cc
        ↓
application.cc + websocket_protocol.cc
        ↓
Xiaozhi-compatible backend
        ↓
Browser page / web console / AI service
```

See the root `README.md` or `README_zh.md` for the full code map.

## Optional Server Configuration

The public repository keeps report and vision URLs empty by default.

If you want to enable periodic environmental uploads or camera explanation fallback, configure these values in `config.h` before building:

```c
#define ENV_PERIODIC_REPORT_URL "https://your-server.example/api/report"
#define ENV_PERIODIC_REPORT_AUTH_BEARER "your-token"
#define ENV_PERIODIC_REPORT_DEVICE_ID "your-device-id"

#define CAMERA_EXPLAIN_URL "https://your-server.example/api/vision"
#define CAMERA_EXPLAIN_AUTH_BEARER "your-token"
```

Do not commit private tokens or internal server URLs to a public repository.

## HCHO Calibration

The HCHO sensor uses the WSP2110 curve settings in `config.h`:

```c
#define HCHO_R0 34.75f
#define HCHO_CURVE_A 0.0827f
#define HCHO_CURVE_B -0.4807f
```

For accurate readings, calibrate `HCHO_R0` with your own sensor module in clean air.

To run calibration-only firmware, set:

```c
#define HCHO_CALIBRATION_ONLY 1
```

Then rebuild and flash.

## Notes

- The OLED and sensor bus uses I2C1 so camera SCCB can use I2C0.
- If the OLED is not detected, the firmware falls back to `NoDisplay`.
- The HCHO sensor has a warm-up period after boot.
- PIR notifications are rate-limited to avoid repeated reports.
