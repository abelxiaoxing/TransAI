<div align="center">
  <img src="res/logo/logo.png" alt="TransAI" width="120">
  <h1>TransAI</h1>
  <p><strong>划词即译 · 截图即译 · 跨平台 AI 翻译助手</strong></p>
  <p>基于 Qt 6 / QML · 全局快捷键 · 系统托盘 · 流式翻译 · 多翻译后端</p>
  <p>
    <img src="https://img.shields.io/badge/version-1.0.0-blue" alt="version">
    <img src="https://img.shields.io/badge/Qt-6.9%2B-41cd52" alt="Qt">
    <img src="https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20macOS-lightgrey" alt="platform">
    <img src="https://img.shields.io/badge/UI-zh%20%7C%20EN-orange" alt="UI">
  </p>
</div>

---

## ✨ 功能特性

| | 功能 | 说明 |
|:---:|:---|:---|
| 🖱️ | **划词翻译** | 在任意应用中选中文本，按全局快捷键立即弹出译文 |
| 📸 | **截图翻译** | 框选屏幕区域，OCR 识别文字或视觉模型直接翻译 |
| 🤖 | **多翻译后端** | 支持 OpenAI 兼容 API 与 Ollama 本地模型，流式输出 |
| 🔎 | **离线 OCR** | 内置 PP-OCR（RapidOCR），无网络也能识别文字 |
| ⌨️ | **全局快捷键** | 划词、截图翻译的快捷键均可自定义 |
| 📌 | **系统托盘** | 常驻托盘，`Esc` / `✕` 隐藏，点击窗口外自动消失 |
| 🕘 | **翻译历史** | 自动保存最近 100 条，重复内容直接命中缓存 |
| 🌐 | **界面语言** | 简体中文 / English 随时切换 |

## 📷 界面预览

<div align="center">
  <img src="docs/screenshots/main-view.png" alt="TransAI 主界面" width="640">
  <br>
  <sub>主界面 — 输入或识别文本，选择目标语言，一键流式翻译</sub>
</div>

## 🔌 翻译后端

| 后端 | 默认地址 | API Key | 特点 |
|:---|:---|:---:|:---|
| **OpenAI 兼容** | `https://api.openai.com` | 需要 | 兼容 OpenAI / DeepSeek / 通义等，自动发现可用模型 |
| **Ollama** | `http://localhost:11434` | 免 | 本地推理，数据不出机器 |

> 📸 截图翻译提供三种模式：`auto` 按当前模型自动选择、`vision` 用视觉大模型、`ocr` 用本地 OCR。

## 🖥️ 平台支持

| 平台 | 划词翻译 | 截图翻译 | 备注 |
|:---|:---:|:---:|:---|
| 🐧 Linux | ✅ | ✅ | X11 / Wayland |
| 🪟 Windows | ✅ | ✅ | — |
| 🍎 macOS | ✅ | ✅ | OCR 使用系统 Vision 框架 |

## 🚀 快速开始

```bash
# 1) 拉取内置 OCR 模型（约 13 MB，校验和已固定）
./scripts/fetch_ocr_models.sh

# 2) 构建（需要 Qt 6.9+ 与 CMake）
mkdir -p build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)

# 3) 启动
./TransAI
```

> 💡 首次使用请在设置中填入 API Key（Ollama 无需），之后即可用全局快捷键划词或截图翻译。

## 📚 文档

- [文档索引](docs/README.md)：平台集成、截图 OCR、构建和发布说明。
- [开发规范](AGENTS.md)：源码结构、配置、测试和发布约定。

---

<div align="center">
  <sub>TransAI v1.0.0 · Built with Qt 6 &amp; QML</sub>
</div>