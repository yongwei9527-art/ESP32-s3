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
