# Heisell Voice

基于 Xiaozhi ESP32 项目定制的 ESP32 AI 语音助手固件。它可以把支持的 ESP32 开发板变成一个可语音交互的智能设备，支持唤醒词、语音对话、屏幕显示、摄像头、传感器和设备端控制能力。

[English](README.md) | [日本語](README_ja.md)

## 这个项目能做什么

- 通过 Xiaozhi 协议接入大模型语音交互
- 使用 ESP-SR 实现离线语音唤醒
- 支持流式 ASR + LLM + TTS 语音对话
- 支持 OPUS 音频编解码
- 支持 Wi-Fi 网络和 ML307 / EC801E Cat.1 4G 网络
- 支持 WebSocket 或 MQTT + UDP 通信协议
- 支持 OLED / LCD 状态显示和表情显示
- 支持电量显示和电源管理，具体取决于开发板
- 支持 3D Speaker 声纹识别能力
- 支持设备端 MCP 控制扬声器、灯光、电机、GPIO 等硬件动作
- 支持云端 MCP 扩展智能家居、桌面操作、知识搜索、邮件等能力
- 支持自定义唤醒词、字体、表情和聊天背景资源
- 支持多语言设备界面，包括中文、英文、日文、韩文、德文、法文、西班牙文等

## 支持硬件

本固件支持多种 ESP32 系列芯片和开发板，包括 ESP32、ESP32-C3、ESP32-C5、ESP32-C6、ESP32-S3、ESP32-P4 等。

常见支持类型：

- 面包板 DIY ESP32 / ESP32-S3 语音助手
- 带麦克风、扬声器、显示屏的 ESP32-S3 开发板
- ESP32-C3 小型语音设备
- M5Stack CoreS3 / AtomS3R 类设备
- ESP-BOX 系列开发板
- Waveshare ESP32 显示屏开发板
- Seeed / SenseCAP 类 ESP32-S3 设备
- 通过 `main/boards/` 自定义配置的开发板

自定义硬件可以参考 `main/boards/` 下的板级配置，以及 `docs/custom-board_zh.md` 自定义开发板文档。

## 工作流程

```text
用户语音
   ↓
麦克风 + 唤醒词检测
   ↓
ESP32 固件
   ↓
WebSocket 或 MQTT + UDP
   ↓
Xiaozhi 服务 / AI 模型服务
   ↓
TTS 语音回复
   ↓
扬声器 + 屏幕 + 设备动作
```

设备会采集语音输入，将音频发送到配置好的 Xiaozhi 服务，接收 AI 回复，播放语音，更新屏幕，并可以执行设备端 MCP 指令。

## 项目结构

```text
.
├── main/                  主固件代码和开发板配置
├── components/            项目组件
├── managed_components/    ESP-IDF 托管依赖
├── docs/                  协议、开发板和开发文档
├── partitions/            分区表配置
├── assets/                可选 UI 和语音助手资源
├── CMakeLists.txt         ESP-IDF 项目入口
├── sdkconfig.defaults*    不同 ESP32 目标的默认配置
└── README.md              项目说明
```

## 环境要求

- ESP-IDF 5.4 或以上版本
- ESP-IDF 所需 Python 环境
- 支持的 ESP32 系列开发板
- 用于烧录和串口监视的 USB 数据线
- Wi-Fi 或受支持的 4G 模块，取决于开发板
- Xiaozhi 服务或兼容的自部署服务

推荐使用 Linux 编译，速度更快；Windows 和 macOS 也可以通过 ESP-IDF 使用。

## 快速开始

### 1. 安装 ESP-IDF

安装 ESP-IDF 5.4 或以上版本，并确保终端已经加载 ESP-IDF 环境。

可以使用：

- ESP-IDF 命令行工具
- VS Code + ESP-IDF 插件
- Cursor + ESP-IDF 插件

### 2. 克隆仓库

```bash
git clone <你的仓库地址>
cd xiaozhi_full
```

上传到你自己的 GitHub 后，把 `<你的仓库地址>` 替换成你的仓库链接。

### 3. 选择目标芯片

根据你的开发板选择对应芯片。

例如 ESP32-S3：

```bash
idf.py set-target esp32s3
```

其他可选目标：

```bash
idf.py set-target esp32
idf.py set-target esp32c3
idf.py set-target esp32c5
idf.py set-target esp32c6
idf.py set-target esp32p4
```

### 4. 配置开发板

打开 ESP-IDF 配置菜单：

```bash
idf.py menuconfig
```

然后配置：

```text
Xiaozhi Assistant
├── Board Type
├── Default Language
├── Flash Assets
└── Default OTA URL
```

选择与你硬件匹配的开发板类型。如果使用自定义硬件，可以在 `main/boards/` 下创建或修改板级配置。

### 5. 编译固件

```bash
idf.py build
```

### 6. 烧录设备

连接开发板 USB，然后烧录：

```bash
idf.py -p <PORT> flash
```

示例：

```bash
idf.py -p COM3 flash
idf.py -p /dev/ttyUSB0 flash
```

### 7. 打开串口监视器

```bash
idf.py -p <PORT> monitor
```

退出串口监视器：

```text
Ctrl + ]
```

## 设备使用流程

烧录完成后：

1. 给设备上电。
2. 连接 Wi-Fi，或配置支持的 4G 模块。
3. 在 Xiaozhi 服务中注册或配置设备。
4. 测试唤醒词。
5. 对设备说话，确认语音播放、屏幕显示和设备动作是否正常。

## 开发板和网页 / 服务器通话的实现位置

本固件已经包含开发板与网页/服务器侧语音服务通话所需的核心代码。这里说的“网页通话”主要是指 ESP32 开发板通过 WebSocket 或 MQTT + UDP 接入兼容 Xiaozhi 协议的后端服务；浏览器网页也连接同一个后端服务。后端负责转发或处理音频、文本、MCP 指令、摄像头结果和传感器数据。

### 通话链路

```text
开发板
  麦克风 / 扬声器 / 摄像头 / 传感器
        ↓
main/application.cc
  打开音频通道并转发音频包
        ↓
main/protocols/protocol.h
  协议接口和音频包格式
        ↓
main/protocols/websocket_protocol.cc
  WebSocket 音频 + JSON 控制通道
        ↓
兼容 Xiaozhi 协议的网页/服务器后端
        ↓
浏览器网页 / Web 控制台 / AI 服务
```

### 关键代码位置

| 作用 | 文件 | 说明 |
| --- | --- | --- |
| 选择 WebSocket 或 MQTT 协议 | `main/application.cc` | `Application::InitializeProtocol()` 会根据 OTA/服务器配置选择 `MqttProtocol` 或 `WebsocketProtocol`。 |
| 发送麦克风音频到服务器 | `main/application.cc` | 主循环从 `audio_service_` 取出音频包，然后调用 `protocol_->SendAudio(...)` 发送。 |
| 接收服务器语音回复 | `main/application.cc` | `protocol_->OnIncomingAudio(...)` 把收到的音频包放入解码/播放队列。 |
| 通用音频包和控制接口 | `main/protocols/protocol.h` / `main/protocols/protocol.cc` | 定义 `AudioStreamPacket`、监听状态消息、MCP 消息、打断消息和基础 `Protocol` 接口。 |
| WebSocket 语音通道 | `main/protocols/websocket_protocol.cc` | 连接 WebSocket 地址，发送 `hello`，发送 OPUS 二进制音频，接收 OPUS 二进制音频和 JSON 控制消息。 |
| MQTT + UDP 语音通道 | `main/protocols/mqtt_protocol.cc` | MQTT 负责控制消息，UDP 负责加密 OPUS 音频流。 |
| 服务器连接配置下发 | `main/ota.cc` | 从 OTA/服务器 JSON 中读取 `mqtt` 和 `websocket` 配置，并保存连接参数。 |
| MCP 设备控制 | `main/mcp_server.cc` | 向服务器/AI 侧暴露设备工具，例如摄像头拍照和其他硬件动作。 |
| Seeed 板子音频/摄像头入口 | `main/boards/seeed/xiao-esp32s3-sense/xiao_esp32s3_sense_board.cc` | 提供自定义板子的麦克风、扬声器、显示屏、摄像头和电源策略。 |
| Seeed 传感器和上报逻辑 | `main/boards/seeed/xiao-esp32s3-sense/sensor_hub.cc` | 读取 PIR/HCHO/BME680 数据，可进行环境数据上报，也可通过 MCP 工具暴露传感器信息。 |
| 协议文档 | `docs/websocket_zh.md`、`docs/mqtt-udp_zh.md`、`docs/mcp-protocol_zh.md` | 说明开发板期望的服务器通信协议。 |

### WebSocket 通话代码重点

`main/protocols/websocket_protocol.cc` 是最直接体现开发板与网页/服务器语音通话的文件：

- `OpenAudioChannel()` 从设置中读取 WebSocket URL 和 token。
- 设置 `Authorization`、`Protocol-Version`、`Device-Id`、`Client-Id` 等请求头。
- 发送 `hello` JSON，声明 `transport: websocket` 和 OPUS 音频参数。
- `SendAudio(...)` 把麦克风 OPUS 帧作为 WebSocket 二进制数据发送出去。
- `OnData(...)` 接收服务器返回的 OPUS 二进制音频和 JSON 控制消息。
- `ParseServerHello(...)` 读取服务器返回的采样率、帧时长等音频参数。

### 网页端需要做什么

如果要实现“网页和开发板通话”，通常不是让网页直接连 ESP32，而是让网页和 ESP32 都连接同一个后端服务。后端负责：

1. 接收 ESP32 的 WebSocket 或 MQTT + UDP 连接。
2. 接收浏览器网页连接。
3. 转发或处理音频/文本消息。
4. 接入 ASR、LLM、TTS 服务。
5. 把 OPUS 音频或 JSON/MCP 指令发回开发板。

开发板期望的 WebSocket 协议见 `docs/websocket_zh.md`。

## 自定义内容

可以根据硬件和需求自定义：


- 开发板引脚映射
- 音频 Codec 配置
- 显示屏驱动和布局
- 默认语言
- 唤醒词资源
- 字体和表情资源
- 通信协议
- 设备端 MCP 指令
- OTA 服务器地址

常用位置：

```text
main/boards/                 开发板配置
auto-generated sdkconfig     menuconfig 生成配置
main/Kconfig.projbuild       menuconfig 选项
assets/                      自定义资源
partitions/                  分区表
docs/custom-board_zh.md      自定义开发板指南
docs/websocket_zh.md         WebSocket 协议
docs/mqtt-udp_zh.md          MQTT + UDP 协议
docs/mcp-protocol_zh.md      设备端 MCP 协议
docs/mcp-usage_zh.md         MCP 使用说明
```

## Seeed XIAO ESP32S3 Sense 定制板

本仓库包含 Seeed XIAO ESP32S3 Sense 的定制板级配置：

```text
main/boards/seeed/xiao-esp32s3-sense/
```

该配置支持：

- XIAO ESP32S3 Sense
- 板载 PDM 麦克风
- OV2640 摄像头
- SSD1306 OLED 显示屏
- MAX98357A I2S 功放和扬声器
- Grove PIR 人体感应
- Grove HCHO 甲醛模拟传感器
- 可选 BME680 环境传感器
- 环境数据周期上报
- 摄像头解释接口占位配置

详细说明见：

```text
main/boards/seeed/xiao-esp32s3-sense/README.md
```

公开仓库中已将上报服务地址和 token 留空。使用时请在本地 `config.h` 中配置自己的服务地址，不要把私有 token 上传到公开仓库。

## GitHub 上传注意事项

上传 GitHub 前，避免提交以下生成文件或本地配置：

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

这些内容已经在项目 `.gitignore` 中处理。

推荐保留：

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

## 文档

- [自定义开发板指南](docs/custom-board_zh.md)
- [MCP 使用说明](docs/mcp-usage_zh.md)
- [MCP 协议](docs/mcp-protocol_zh.md)
- [MQTT + UDP 协议](docs/mqtt-udp_zh.md)
- [WebSocket 协议](docs/websocket_zh.md)

## 许可证

本项目遵循仓库中的许可证。详情见 [LICENSE](LICENSE)。

## 致谢

本固件基于开源 Xiaozhi ESP32 项目和相关 ESP-IDF 组件定制，适合用于 ESP32 AI 硬件学习、自定义开发和个人语音助手设备制作。
