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
| Windows x64 | UI Automation | 框选 + 视觉模型或内置 OCR | 密码框不取词；应用不提供文本选区时可改用截图 |
| 🍎 macOS | ✅ | ✅ | OCR 使用系统 Vision 框架 |

## 🚀 快速开始

### Windows x64

[Release 工作流](.github/workflows/release.yml) 的 `windows-zip` 产物包含 `TransAI-<tag>-win64.zip`。**完整解压**后运行 `TransAI.exe`；不要单独复制 exe。包内自带 Qt、运行库和 OCR 模型，无需安装开发环境。首次使用时先配置翻译后端，再到「设置 → 全局快捷键」绑定划词和截图两个不同的组合键。划词时让原应用保持焦点，不需要按 `Ctrl+C`。

从源码构建时，使用 Qt 6.9.x Desktop MinGW 64-bit 和匹配的 MinGW 工具链。先在 Git Bash 中运行 `./scripts/fetch_ocr_models.sh`（将 CMake、7-Zip 加入 PATH）。再从仓库根目录打开 PowerShell，按本机 Qt 安装位置调整以下路径：

```powershell
$env:QT_ROOT_DIR = 'C:\Qt\6.9.2\mingw_64'
$env:PATH = "$env:QT_ROOT_DIR\bin;C:\Qt\Tools\mingw1310_64\bin;$env:PATH"
cmake -S . -B build -G 'MinGW Makefiles' "-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
.\build\TransAI.exe
```

需要分发时，运行 `./scripts/windows-mingw-publish.ps1 -archiveName TransAI-win64 -targetName TransAI` 生成 ZIP。已安装 MSVC 的开发者应使用与编译器匹配的 Qt MSVC 套件，不要混用 MinGW 的库。

运行 `./scripts/verify-windows-archive.ps1 -Archive TransAI-win64.zip` 可以解压并检查文件和模型校验和，不会启动程序。在一次性的 Windows 测试账户中加 `-SmokeTest`，还会实际启动解压后的应用并检查单实例转发。

### macOS（Apple Silicon / Intel）

下载 Release 工作流的 `macos-zip` 产物，解压其中的 `TransAI-<tag>-macos-universal.zip`，将 **TransAI.app** 拖入「应用程序」。同一个包包含 arm64 和 x86_64，部署目标为 macOS 12 或更新版本，无需另装 Qt 或 OCR 模型。

划词翻译需要「隐私与安全性 → 辅助功能」权限；截图翻译需要屏幕录制权限。手动输入文本翻译不需要这两项权限。当前测试包使用 ad-hoc 签名，**没有 Developer ID 签名或 Apple 公证**；Gatekeeper 可能阻止首次启动。

### Linux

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