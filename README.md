# Heisell Voice

An ESP32-based AI voice assistant firmware built on the Xiaozhi ESP32 project. It turns supported ESP32 development boards into an interactive voice device with wake word detection, speech conversation, display output, and device-side control capabilities.

[中文](README_zh.md) | [日本語](README_ja.md)

## What It Can Do

- Voice interaction with large language models through the Xiaozhi protocol
- Offline wake word detection with ESP-SR
- Streaming ASR + LLM + TTS voice conversation
- OPUS audio encoding and decoding
- Wi-Fi networking and ML307 / EC801E Cat.1 4G networking
- WebSocket or MQTT + UDP communication
- OLED / LCD display output with emoji and status display
- Battery display and power management on supported boards
- Speaker recognition support through 3D Speaker
- Device-side MCP control for speaker, LED, motor, GPIO, and other hardware actions
- Cloud-side MCP extension for smart home control, desktop operation, knowledge search, email, and more
- Custom wake words, fonts, emojis, and chat backgrounds through asset customization
- Multi-language device UI support, including Chinese, English, Japanese, Korean, German, French, Spanish, and more

## Supported Hardware

This firmware supports many ESP32-series boards, including ESP32, ESP32-C3, ESP32-C5, ESP32-C6, ESP32-S3, and ESP32-P4 based devices.

Common supported device types include:

- Breadboard DIY ESP32 / ESP32-S3 voice assistant builds
- ESP32-S3 boards with microphone, speaker, and display
- ESP32-C3 compact voice devices
- M5Stack CoreS3 / AtomS3R style boards
- ESP-BOX series boards
- Waveshare ESP32 display boards
- Seeed / SenseCAP style ESP32-S3 devices
- Custom boards configured through the project board system

For custom hardware, see the board configuration files under `main/boards/` and the custom board guide in `docs/custom-board.md`.

## How It Works

```text
User voice
   ↓
Microphone + wake word detection
   ↓
ESP32 firmware
   ↓
WebSocket or MQTT + UDP
   ↓
Xiaozhi server / AI model service
   ↓
TTS audio response
   ↓
Speaker + display + device actions
```

The device captures voice input, sends audio to the configured Xiaozhi service, receives AI responses, plays generated speech, updates the display, and can execute device-side MCP commands.

## Project Structure

```text
.
├── main/                  Main firmware source code and board configurations
├── components/            Project components
├── managed_components/    ESP-IDF managed dependencies
├── docs/                  Protocol, board, and developer documentation
├── partitions/            Partition table configurations
├── assets/                Optional UI and voice assistant assets
├── CMakeLists.txt         ESP-IDF project entry
├── sdkconfig.defaults*    Default build configurations for ESP32 targets
└── README.md              Project overview
```

## Requirements

- ESP-IDF 5.4 or later
- Python environment required by ESP-IDF
- A supported ESP32-series development board
- USB cable for flashing and serial monitor
- Wi-Fi or supported 4G module, depending on the selected board
- Xiaozhi server access or a compatible self-hosted server

Linux is recommended for faster builds, but Windows and macOS can also be used with ESP-IDF.

## Quick Start

### 1. Install ESP-IDF

Install ESP-IDF 5.4 or later and make sure the ESP-IDF environment is loaded in your terminal.

You can use either:

- ESP-IDF command line tools
- VS Code with the ESP-IDF extension
- Cursor with the ESP-IDF extension

### 2. Clone This Repository

```bash
git clone <your-repository-url>
cd xiaozhi_full
```

If you upload this project to your own GitHub repository, replace `<your-repository-url>` with your repository URL.

### 3. Select Target Chip

Choose the chip target that matches your board.

Examples:

```bash
idf.py set-target esp32s3
```

Other possible targets include:

```bash
idf.py set-target esp32
idf.py set-target esp32c3
idf.py set-target esp32c5
idf.py set-target esp32c6
idf.py set-target esp32p4
```

### 4. Configure the Board

Open the ESP-IDF menu configuration:

```bash
idf.py menuconfig
```

Then configure:

```text
Xiaozhi Assistant
├── Board Type
├── Default Language
├── Flash Assets
└── Default OTA URL
```

Select the board type that matches your hardware. If you are using custom hardware, create or modify a board configuration under `main/boards/`.

### 5. Build the Firmware

```bash
idf.py build
```

### 6. Flash the Device

Connect the board through USB, then flash it:

```bash
idf.py -p <PORT> flash
```

Examples:

```bash
idf.py -p COM3 flash
idf.py -p /dev/ttyUSB0 flash
```

### 7. Open Serial Monitor

```bash
idf.py -p <PORT> monitor
```

Exit the monitor with:

```text
Ctrl + ]
```

## Device Setup

After flashing:

1. Power on the device.
2. Connect it to Wi-Fi or configure the supported 4G module.
3. Register or configure the device on the Xiaozhi service.
4. Test wake word detection.
5. Speak to the device and verify audio playback, display output, and device actions.

## Board-to-Web / Server Voice Communication

The firmware already contains the code needed for the development board to talk with a web/server-side voice service. In this project, "web communication" mainly means that the ESP32 device connects to a Xiaozhi-compatible backend over WebSocket or MQTT + UDP. A browser/web app can then talk to the same backend, while the board exchanges audio, text events, MCP commands, camera results, and sensor data through the protocol layer.

### Communication Flow

```text
Development board
  microphone / speaker / camera / sensors
        ↓
main/application.cc
  opens the audio channel and moves audio packets
        ↓
main/protocols/protocol.h
  shared protocol interface and audio packet format
        ↓
main/protocols/websocket_protocol.cc
  WebSocket audio + JSON control channel
        ↓
Xiaozhi-compatible web/server backend
        ↓
Browser page / web console / AI service
```

### Key Code Locations

| Purpose | File | What it does |
| --- | --- | --- |
| Select WebSocket or MQTT protocol | `main/application.cc` | `Application::InitializeProtocol()` chooses `MqttProtocol` or `WebsocketProtocol` according to OTA/server config. |
| Send microphone audio to server | `main/application.cc` | The main loop pops packets from `audio_service_` and calls `protocol_->SendAudio(...)`. |
| Receive server audio reply | `main/application.cc` | `protocol_->OnIncomingAudio(...)` sends received audio packets into the decode/playback queue. |
| Shared packet and control interface | `main/protocols/protocol.h` / `main/protocols/protocol.cc` | Defines `AudioStreamPacket`, listen-state messages, MCP messages, abort messages, and the base `Protocol` API. |
| WebSocket voice channel | `main/protocols/websocket_protocol.cc` | Connects to the WebSocket URL, sends `hello`, sends OPUS binary audio, receives OPUS binary audio, and parses JSON control messages. |
| MQTT + UDP voice channel | `main/protocols/mqtt_protocol.cc` | Uses MQTT for control messages and encrypted UDP packets for OPUS audio streaming. |
| Server config download | `main/ota.cc` | Reads `mqtt` and `websocket` sections from OTA/server JSON and stores the connection settings. |
| MCP device control | `main/mcp_server.cc` | Exposes device tools such as camera capture and other hardware actions to the server/AI side. |
| Seeed board audio/camera entry | `main/boards/seeed/xiao-esp32s3-sense/xiao_esp32s3_sense_board.cc` | Provides microphone, speaker, display, camera, and power behavior for the custom board. |
| Seeed sensor and report logic | `main/boards/seeed/xiao-esp32s3-sense/sensor_hub.cc` | Reads PIR/HCHO/BME680 data and can report environment data or expose sensor information through MCP tools. |
| Protocol documentation | `docs/websocket.md`, `docs/mqtt-udp.md`, `docs/mcp-protocol.md` | Documents the server-side protocol expected by the board. |

### WebSocket Voice Channel Details

`main/protocols/websocket_protocol.cc` is the most direct place to see board-to-web/server voice communication:

- `OpenAudioChannel()` reads the WebSocket URL and token from settings.
- It sets headers such as `Authorization`, `Protocol-Version`, `Device-Id`, and `Client-Id`.
- It sends a `hello` JSON message declaring `transport: websocket` and OPUS audio parameters.
- `SendAudio(...)` sends microphone OPUS frames as binary WebSocket data.
- `OnData(...)` receives binary OPUS audio replies and JSON control messages from the server.
- `ParseServerHello(...)` reads server audio parameters such as sample rate and frame duration.

### What a Web Page Needs

To make a browser page communicate with this board, the web page should normally connect to the same backend service, not directly to the ESP32. The backend is responsible for:

1. Accepting the ESP32 WebSocket or MQTT + UDP connection.
2. Accepting the browser/web page connection.
3. Relaying or processing audio/text messages.
4. Running ASR, LLM, and TTS services.
5. Sending OPUS audio or JSON/MCP commands back to the board.

For the WebSocket protocol expected by the board, see `docs/websocket.md`.

## Customization

You can customize:

- Board pin mapping
- Audio codec configuration
- Display driver and layout
- Default language
- Wake word assets
- Fonts and emoji assets
- Communication protocol
- Device-side MCP commands
- OTA server URL

Useful locations:

```text
main/boards/                 Board-specific configuration
main/Kconfig.projbuild       Menuconfig options
assets/                      Custom assets
partitions/                  Partition tables
docs/custom-board.md         Custom board guide
docs/websocket.md            WebSocket protocol
docs/mqtt-udp.md             MQTT + UDP protocol
docs/mcp-protocol.md         Device MCP protocol
docs/mcp-usage.md            MCP usage guide
```

## GitHub Upload Notes

Before uploading to GitHub, avoid committing generated or local files such as:

```text
build/
sdkconfig
sdkconfig.old
dependencies.lock
.vscode/
.env
releases/
*.bin
*.zip
```

These are already covered by the project `.gitignore`.

Recommended files to keep:

```text
README.md
README_zh.md
README_ja.md
LICENSE
CMakeLists.txt
sdkconfig.defaults*
main/
components/
managed_components/
docs/
partitions/
.gitattributes
.gitignore
```

## Documentation

- [Custom Board Guide](docs/custom-board.md)
- [MCP Usage Guide](docs/mcp-usage.md)
- [MCP Protocol](docs/mcp-protocol.md)
- [MQTT + UDP Protocol](docs/mqtt-udp.md)
- [WebSocket Protocol](docs/websocket.md)

## License

This project follows the license included in this repository. See [LICENSE](LICENSE) for details.

## Credits

This firmware is based on the open-source Xiaozhi ESP32 project and related ESP-IDF components. It is intended for ESP32 AI hardware learning, customization, and personal voice assistant device development.
