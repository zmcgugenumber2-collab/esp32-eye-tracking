# ESP32 实时人眼追踪交互系统

> 基于 ESP32-CAM + ESP32 + TFT 显示屏的实时人脸坐标追踪与动态眼球渲染系统。
> 对应简历项目：**基于 ESP32 的眼睛交互系统（2025.08 – 2025.10）**

![架构](docs/architecture.svg)

## 1. 项目简介

系统让一块 TFT 屏上的「眼睛」实时凝视镜头前的人脸：

1. **ESP32-CAM** 采集视频流，运行板载人脸检测，通过 HTTP `/status` 接口输出人脸中心坐标；
2. **Python 桥接程序**（`host/face_bridge.py`）周期拉取坐标，做范围映射与异常过滤后经 UART 下发；
3. **ESP32 主控** 通过串口行缓冲接收 `x,y` 坐标，线性插值平滑眼球移动，驱动 TFT 屏绘制眼球与瞳孔。

在 150 ms 采集周期下，从人脸被发现到屏幕响应的端到端延迟控制在 **300 ms 以内**；串口行缓冲 + 校验机制下数据包接收率 **> 99%**；3 秒无数据自动回中，防止画面僵死。

## 2. 目录结构

```text
esp32-eye-tracking/
├── firmware/
│   ├── cam_server/            # ESP32-CAM 端：HTTP 视频流与人脸检测服务
│   │   ├── CameraWebServer111.ino
│   │   ├── app_httpd.cpp
│   │   ├── camera_pins.h
│   │   └── partitions.csv
│   └── eye_display/           # ESP32 主控端：串口解析 + 眼球动画渲染
│       └── serialesp32.cpp
├── host/
│   └── face_bridge.py         # Python 上位机：HTTP 坐标 -> UART 桥接
├── hardware/
│   └── AI交互眼睛.eprj        # 嘉立创 EDA 工程文件（原理图 + PCB）
├── docs/
│   └── architecture.svg       # 系统链路图
├── LICENSE
└── README.md
```

## 3. 硬件与引脚

| 模块 | 型号 / 说明 | 关键连接 |
|---|---|---|
| 视觉采集 | ESP32-S3-CAM（带 PSRAM） | 板载 OV2640 / DVP 摄像头 |
| 显示主控 | ESP32 + TFT_eSPI 显示屏 | `Serial2 RX = GPIO16`，波特率 115200 |
| 板载指示 | LED | `GPIO2`，收到有效坐标时点亮 |
| 供电 | 5V / 3.3V 稳压 | 摄像头与屏共地 |

> 注意：人脸检测需要 PSRAM，且 partition scheme 需预留 ≥ 3 MB APP 空间。

## 4. 通信协议

| 链路 | 协议 | 格式 / 频率 |
|---|---|---|
| ESP32-CAM → Python | HTTP GET `/status` | JSON，含 `face` 数组（`x, y, w, h`），150 ms 轮询 |
| Python → ESP32 | UART (Serial2, 115200) | 文本行 `x,y\n`，坐标范围 `0..1023` |
| 异常保护 | 超时机制 | ESP32 端 3000 ms 未收到坐标则瞳孔回中 `(512,512)` |

### 关键实现片段

串口行缓冲解析（`firmware/eye_display/serialesp32.cpp`）：

```cpp
if (c == '\n') {
  serialBuffer[bufferIndex] = '\0';
  char* comma = strchr(serialBuffer, ',');
  if (comma != NULL) {
    *comma = '\0';
    receivedX = atoi(serialBuffer);
    receivedY = atoi(comma + 1);
    *comma = ',';
    newDataReceived = true;
  }
  bufferIndex = 0;
}
```

线性插值平滑追踪：

```cpp
int16_t diffX = targetEyeX - currentEyeX;
if (abs(diffX) > 1) currentEyeX += diffX * smoothFactor;  // smoothFactor = 0.3
else currentEyeX = targetEyeX;
```

## 5. 快速复现

### 5.1 烧录 ESP32-CAM

1. Arduino IDE 安装 ESP32 开发板包，选择 `ESP32S3 Dev Module`；
2. 打开 `firmware/cam_server/CameraWebServer111.ino`，填入本机 WiFi 的 `ssid` / `password`；
3. Partition Scheme 选 `Huge APP (3MB No OTA/1MB SPIFFS)`，启用 PSRAM，编译上传；
4. 串口监视器查看设备 IP，例如 `http://192.168.1.50`，访问 `/status` 可看到人脸检测 JSON。

### 5.2 烧录 ESP32 显示端

1. 安装 `TFT_eSPI` 库，按实际屏幕型号配置 `User_Setup.h`；
2. 打开 `firmware/eye_display/serialesp32.cpp`，将 `Serial2.begin(115200, SERIAL_8N1, 16, -1)` 的 RX 引脚接到桥接串口 TX；
3. 编译上传，屏幕显示初始居中眼球与 `状态: 超时`（等待坐标）。

### 5.3 启动 Python 桥接

```bash
pip install requests pyserial
python host/face_bridge.py --cam-url http://192.168.1.50 --port COM3
```

运行后即可看到瞳孔跟随人脸平滑移动，终端打印每帧坐标与端到端耗时。

## 6. 代码来源与声明

- `firmware/eye_display/serialesp32.cpp`：本人编写的 ESP32 显示与串口／插值逻辑；依赖第三方库 `TFT_eSPI`（MIT）。
- `firmware/cam_server/`：基于 Espressif 官方 `esp32-camera` / `CameraWebServer` 示例（Apache-2.0）修改 WiFi 与板型配置，保留原始许可证头；人脸检测与 HTTP 服务核心由 Espressif 提供。
- `host/face_bridge.py`：按原系统「HTTP + UART 双协议链路」架构补写的独立可运行桥接实现（原上位机脚本未随仓库保留），用于让整个项目可完整复现。
- `hardware/AI交互眼睛.eprj`：本人使用嘉立创 EDA 完成的原理图与 PCB 工程。

## 7. 相关链接

- CSDN 技术复盘：*待发布后补充*
- 简历对应技术点：HTTP + UART 双协议链路、串口行缓冲、线性插值、端到端延迟优化、EDA 4 层板设计

## License

MIT © 2026 Zhou Meichen（仅适用于本人原创部分；第三方库与 Espressif 示例代码遵循各自许可证）
