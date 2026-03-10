# 融合大模型的低成本边缘计算疲劳检测系统
## Low-Cost Edge Computing Fatigue Detection System with Large Language Models

[![Platform](https://img.shields.io/badge/Platform-Luckfox_RV1106-blue.svg)](https://www.luckfox.com)
[![Award](https://img.shields.io/badge/Award-2025_Huawei_Embedded_Competition-orange.svg)](https://developer.huawei.com/consumer/cn/embedded-competition)
[![Status](https://img.shields.io/badge/Status-Project_Completed-green.svg)]()

本项目是 **2025 华为嵌入式软件大赛** 的参赛作品。系统基于 **Luckfox RV1106** 边缘计算平台，旨在实现一个端云协同的高效疲劳驾驶监测解决方案。

---

## 🌟 项目亮点 (Highlights)

- **实时性 (Real-time):** 支持 720P@30FPS 实时视频流采集与模型推理。
- **低延迟 (Low Latency):** 端到端监控延迟低于 150ms。
- **嵌入式端侧 AI (Edge AI):** 在 Luckfox RV1106 上部署 RetinaFace 与 PFLD 关键点提取模型，利用 NPU 加速。
- **WebRTC 交互 (WebRTC Integration):** 基于 `libdatachannel` 实现超低延迟的视频推流与数据双向同步。
- **大模型协同 (LLM Synergy):** 结合本地 Ollama (Qwen) 大模型，实现智能化的疲劳提醒与驾驶员交互。
- **现代前端 (Modern UI):** 采用了全玻璃拟态 (Glassmorphism) 设计的 Web 仪表板。

---

## 🏗️ 系统架构 (System Architecture)

系统采用多线程协同架构，主要分为以下几个模块：

1. **视频采集与编码 (`CaptureCameraStream`):** 
   - 使用 Luckfox RK MPI 接口获取 MIPI 摄像头数据。
   - 通过 VENC 进行 H.264 硬件视频编码。
   - 实现 RTP 协议打包，转发给 WebRTC 预览。

2. **AI 推理引擎 (`RKInference`):**
   - **RetinaFace:** 进行人脸检测与定位。
   - **PFLD (98点):** 进行人脸关键点提取。
   - **姿态估计:** 基于 2D 关键点解算头部 Pitch/Yaw/Roll 角度。
   - **疲劳评估 (EAR):** 计算眼部纵横比 (Eye Aspect Ratio) 判断眨眼与闭眼状态。

3. **通讯层 (`WebRtcServer` & `HttpServer`):**
   - WebRTC (Websocket Signaling) 实现视频流传输。
   - DataChannel 广播 AI 处理结果（角度、疲劳度、关键点）。
   - HTTP 服务器托管静态 Web 前端。

4. **大模型决策 (`OllamaClient`):**
   - 当检测到持续疲劳或分心时，异步触发 Ollama 接口进行安全评估并生成人性化提醒。

---

## 📁 目录结构 (Folder Structure)

```text
├── 3rdparty/          # 第三方库依赖 (libdatachannel, rknpu2, etc.)
├── include/           # 系统头文件
├── lib/               # 交叉编译生成的静态/动态库 (OpenCV, Rockchip MPI)
├── model/             # RKNN 模型文件 (RetinaFace, PFLD)
├── usr/
│   ├── src/           # 核心业务源码 (main, camera, inference, webrtc)
│   ├── include/       # 业务逻辑头文件
│   └── utils/         # 工具类 (Ollama client, Mongoose server)
├── web/               # 现代 Web 前端 (HTML/JS)
└── CMakeLists.txt     # 构建配置文件
```

---

## 🚀 快速开始 (Quick Start)

### 1. 环境准备
- 操作系统: Ubuntu 20.04+ (或 Windows 下使用 WSL2)
- 交叉编译工具链: `arm-rockchip830-linux-uclibcgnueabihf`
- [Luckfox SDK](https://wiki.luckfox.com/Luckfox-Pico/Luckfox-Pico-SDK)

### 2. 编译
```bash
export LUCKFOX_SDK_PATH=/path/to/your/luckfox-pico
mkdir build && cd build
cmake ..
make -j4
```

### 3. 部署
将编译生成的 `RKV1.0` 可执行文件及 `model/`、`web/` 文件夹上传至 Luckfox RV1106 开发板。
```bash
chmod +x RKV1.0
./RKV1.0
```

### 4. 预览
在 PC 浏览器访问 `http://<开发板IP>:8000` 即可查看驾驶服务端信息。

---

## 📸 预览截图 (Screenshots)

![alt text](image.png)

---

## 🤝 贡献者 (Contributors)

- **核心成员:** [zhoujunkang zhangzhen]

## 📄 开源协议 (License)

[MIT License](LICENSE)
