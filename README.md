<div align="center">
  <img src="res/logo/logo.png" alt="TransAI Logo" width="112">
  <h1>TransAI</h1>
  <p><strong>划词即译 · 截图即译 · 轻快优雅的跨平台 AI 桌面翻译助手</strong></p>
  <p>原生 Qt 6 / QML 构建 · 无边框圆角深色界面 · 内置离线 OCR · 开机自启 · 国内加速一键更新</p>

  <p>
    <a href="https://github.com/abelxiaoxing/TransAI/releases/latest">
      <img src="https://img.shields.io/github/v/release/abelxiaoxing/TransAI?color=5E9BFF&label=%E6%9C%80%E6%96%B0%E7%89%88%E6%9C%AC" alt="Latest Release">
    </a>
    <a href="https://github.com/abelxiaoxing/TransAI/releases">
      <img src="https://img.shields.io/github/downloads/abelxiaoxing/TransAI/total?color=4CC38A&label=%E4%B8%8B%E8%BD%BD%E9%87%8F" alt="Downloads">
    </a>
    <img src="https://img.shields.io/badge/platform-Windows%20%7C%20Linux-6e7681" alt="Platform">
    <img src="https://img.shields.io/badge/Qt-6.9%2B-41cd52" alt="Qt 6.9+">
    <img src="https://img.shields.io/badge/%E7%95%8C%E9%9D%A2%E8%AF%AD%E8%A8%80-%E7%AE%80%E4%BD%93%E4%B8%AD%E6%96%87%20%7C%20EN-f59e0b" alt="UI Language">
  </p>

  <p>
    <a href="https://github.com/abelxiaoxing/TransAI/releases/latest"><strong>⬇️ 前往 GitHub Releases 下载安装包</strong></a>
    &nbsp;·&nbsp;
    <a href="#-界面预览">界面预览</a>
    &nbsp;·&nbsp;
    <a href="#-核心亮点">核心亮点</a>
    &nbsp;·&nbsp;
    <a href="#-下载与安装">下载与安装</a>
    &nbsp;·&nbsp;
    <a href="#-3-分钟快速配置">快速配置</a>
  </p>
</div>

---

## 📷 界面预览

### 划词翻译 & 截图多模态翻译

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/screenshots/main-view.png" alt="主界面划词翻译" width="420">
      <br>
      <sub><b>划词即译 · 流式输出</b> — 选中任意文本按下快捷键，无边框小窗秒出译文，重复内容直出历史缓存</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/screenshots/screenshot-vision.png" alt="截图视觉与离线 OCR 翻译" width="420">
      <br>
      <sub><b>截图翻译 · 视觉直译 / 离线 OCR</b> — 框选屏幕区域自动识别，纯文本模型自动无缝回退内置 PP-OCR</sub>
    </td>
  </tr>
</table>

### 翻译历史缓存 & 发现新版本一键更新

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/screenshots/history-popup.png" alt="翻译历史记录弹窗" width="420">
      <br>
      <sub><b>本地历史 & 秒级缓存</b> — 自动记录最近 100 条译文，重复划词零消耗秒速命中</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/screenshots/auto-update.png" alt="自动检测更新与一键升级弹窗" width="420">
      <br>
      <sub><b>自动检测 · 一键升级</b> — 打开软件直接弹窗提醒，国内多节点加速下载、SHA-256 校验并自动覆盖重启</sub>
    </td>
  </tr>
</table>

### 清晰直观的设置面板（开机自启 · 模型自动发现 · 国内更新加速）

<table>
  <tr>
    <td align="center" width="50%">
      <img src="docs/screenshots/settings-general.png" alt="常规与 AI 服务设置" width="420">
      <br>
      <sub><b>常规与服务商配置</b> — 开机静默自启、OpenAI 兼容接口 / Ollama 本地模型、自动探测可用模型列表</sub>
    </td>
    <td align="center" width="50%">
      <img src="docs/screenshots/settings-update.png" alt="全局快捷键、截图模式与更新设置" width="420">
      <br>
      <sub><b>快捷键与软件更新</b> — 划词/截图双快捷键录制、视觉能力自动探测、可随时开关自动更新或切换镜像源</sub>
    </td>
  </tr>
</table>

---

## ✨ 核心亮点

- **⚡ 原生轻快，拒绝臃肿**：基于 C++17 与 Qt 6 / QML 原生开发，无边框圆角石墨深色美学，启动迅捷、常驻托盘资源占用极低。
- **🖱️ 极速划词，不污染剪贴板**：Windows 优先通过 UI Automation 无损读取选中文本，不覆写用户剪贴板（对非 UIA 控件自动进行受保护回退并还原剪贴板，自动避开密码框和终端）；Linux 原生支持 X11 Primary 与 Wayland。
- **📸 截图翻译，视觉模型与离线 OCR 双引擎**：
  - 默认 `自动` 模式会**在运行时自动探测**当前模型是否支持图片输入，无需按模型名瞎猜；
  - 遇到纯文本模型（如 `deepseek-chat`）时，自动无缝回退到内置 **PP-OCRv3（ncnn + OpenMP 多线程）**，约 0.5 秒完成全高清截图识别，无需额外安装 Tesseract，**离线无网同样可识别文字**。
- **🧠 自动抑制推理模型“思考过程”**：自动为 DeepSeek、通义千问、OpenAI、Ollama 等模型附加免思考参数并过滤残余 `<think>` 标签，只呈现干净译文。
- **🔄 国内流畅一键自动更新**：
  - 支持启动时后台静默检查更新，打开软件直接弹窗提示；
  - 内置多路中国大陆高速 GitHub 加速镜像**自动故障转移**（同时支持 GitHub 直连与自定义镜像前缀）；
  - 安装包下载后**强制校验文件头与 SHA-256 摘要**，防止代理返回异常页面，点击「立即更新」后全程静默覆盖并自动重启进入新版本；
  - 设置页可随时关闭自动检查更新。
- **🚀 开机自启动 & 沉浸交互**：一键开启开机静默启动到系统托盘（Windows 自动处理任务管理器启动项状态，Linux 遵循 XDG Autostart）；支持窗口置顶、点击窗口外部自动隐藏、`Esc` 一键收起。
- **🔐 隐私与安全优先**：API 密钥优先存入操作系统安全密钥环（Windows DPAPI / Linux libsecret），且严格绑定 API 域名来源；支持对接本地 **Ollama**，数据完全不出本机。

---

## ⬇️ 下载与安装

前往 [**GitHub Releases**](https://github.com/abelxiaoxing/TransAI/releases/latest) 下载对应系统的开箱即用安装包（**均已内置 Qt 运行库与离线 PP-OCR 模型，无需安装任何运行环境**）：

| 平台 | 推荐安装包 | 形态说明 | 一键自动更新 |
|:---|:---|:---|:---:|
| **Windows 10 / 11 (x64)** | `TransAI-v1.0.0-win64.zip` | 绿色便携版，完整解压即用 | ✅ 支持 |
| **Linux (x86_64) — 推荐** | `TransAI-v1.0.0-linux-x86_64.AppImage` | 单文件自包含，兼容 Ubuntu 24.04+ / Debian / Fedora / Arch 等 | ✅ 支持 |
| **Linux (x86_64) — 压缩包** | `TransAI-v1.0.0-linux-x86_64.tar.gz` | 自包含目录版（适合无 FUSE 环境） | ✅ 支持 |
| **macOS** | *后续版本提供* | 当前支持从源码构建（内置系统 Vision OCR） | 规划中 |

### 🪟 Windows 使用方式

1. 下载 `TransAI-v1.0.0-win64.zip` 并**完整解压**到可写目录（例如 `D:\Apps\TransAI`，请勿只单独复制 `TransAI.exe`）。
2. 双击运行 **`TransAI.exe`**，程序会出现在桌面并常驻系统托盘。
3. 推荐进入 **设置 → 常规** 开启 **「开机自启动」**，开机后自动静默驻留托盘，随时按下快捷键即可翻译。

### 🐧 Linux 使用方式

**方式一：AppImage（最推荐，单文件即开即用 & 更新最顺滑）**

```bash
chmod +x TransAI-v1.0.0-linux-x86_64.AppImage
./TransAI-v1.0.0-linux-x86_64.AppImage
```

> 若系统未安装 FUSE（如部分极简容器或系统），可使用 `./TransAI-v1.0.0-linux-x86_64.AppImage --appimage-extract-and-run` 运行，或直接下载 `.tar.gz` 版本。

**方式二：自包含 `tar.gz`**

```bash
tar -xzf TransAI-v1.0.0-linux-x86_64.tar.gz
cd TransAI-v1.0.0-linux-x86_64
./bin/TransAI
```

> 💡 **Wayland 桌面提示（如 Hyprland / GNOME / KDE Wayland）**：Wayland 协议禁止应用直接注册全局热键，请在你的桌面快捷键设置中绑定以下命令：
> - 划词翻译：`TransAI --translate-selection`
> - 截图翻译：`TransAI --translate-screenshot`
>
> 完整集成指南（含点击外部自动隐藏 udev 规则）见 [docs/hyprland-integration.md](docs/hyprland-integration.md)。

---

## ⚡ 3 分钟快速配置

首次打开 TransAI 后，点击右上角 **⚙️ 设置图标**，配置你的 AI 服务商与快捷键即可开始使用：

### 1. 常用 AI 后端速查（国内/本地直连可用）

| 服务商 | 模式选择 | API 地址 | 常用推荐模型 | 说明 |
|:---|:---|:---|:---|:---|
| **DeepSeek** | OpenAI / 兼容 API | `https://api.deepseek.com` | `deepseek-chat` | 国内直连极快、性价比极高；截图自动走离线 OCR |
| **通义千问 (阿里云百炼)** | OpenAI / 兼容 API | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus` / `qwen-vl-max` | 国内直连，`qwen-vl-*` 支持视觉直译 |
| **硅基流动 SiliconFlow** | OpenAI / 兼容 API | `https://api.siliconflow.cn/v1` | `Qwen/Qwen2.5-7B-Instruct` | 聚合主流开源文本与视觉模型 |
| **OpenAI** | OpenAI / 兼容 API | `https://api.openai.com` | `gpt-4o-mini` / `gpt-4.1-mini` | 同时支持文本与截图视觉直译 |
| **Ollama（本地离线）** | Ollama（本地） | `http://localhost:11434` | `qwen2.5:7b` / `qwen2.5vl:7b` | 免 API Key，完全离线保护隐私 |

> 填完地址和 API Key 后，点击「模型」右侧的 **检测** 按钮即可自动拉取可用模型列表。

### 2. 绑定全局快捷键

在 **设置 → 全局快捷键** 中分别录制：
- **划词快捷键**（例如 `Alt + Q`）：在浏览器、PDF、IDE 中选中任意文本后按下即可弹出译文。
- **截图快捷键**（例如 `Alt + W`）：按下后拖拽框选屏幕任意区域，自动识别并翻译。

### 3. 自动更新与国内加速

- 在 **设置 → 软件更新** 中：
  - **自动检查**：默认开启，每次打开软件时自动静默检查，有新版本直接弹窗，点击「立即更新」全自动下载、SHA-256 校验、覆盖并重启；如需手动掌控版本，关闭该开关即可。
  - **下载加速**：默认选择 **「自动加速（国内优先）」**，内置多个国内可用加速镜像并自动故障转移；如已开启全局代理或有自建反代，也可随时切换为 **「GitHub 直连」** 或 **「自定义镜像」**。

---

## 🛠️ 从源码构建（开发者）

<details>
<summary>点击展开 Windows / Linux / macOS 源码构建命令</summary>

### 依赖环境
- Qt **6.9+**（需要 `Quick`、`Network`、`Concurrent`，Linux 还需 `DBus`）
- CMake 3.16+ 与 C++17 编译器（建议开启 OpenMP 以获得 ~5x 多线程 OCR 加速）

### 1. 拉取内置 PP-OCR 模型（约 13 MB，固定 SHA-256 校验）

```bash
./scripts/fetch_ocr_models.sh
```

### 2. 编译与测试

**Linux：**
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# 打出自包含 AppImage 与 tar.gz（需安装 patchelf 和 appimagetool）
./scripts/linux-package.sh --build-dir build --qt-prefix /path/to/Qt/6.9.2/gcc_64 --tag v1.0.0 --out-dir dist --smoke-test
```

**Windows (PowerShell 7 + Qt MinGW 64-bit)：**
```powershell
$env:QT_ROOT_DIR = 'C:\Qt\6.9.2\mingw_64'
$env:PATH = "$env:QT_ROOT_DIR\bin;C:\Qt\Tools\mingw1310_64\bin;$env:PATH"
cmake -S . -B build -G 'MinGW Makefiles' "-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# 打包为绿色便携 ZIP 并执行校验
./scripts/windows-mingw-publish.ps1 -archiveName TransAI-v1.0.0-win64 -targetName TransAI.exe -Qt6_DIR $env:QT_ROOT_DIR
./scripts/verify-windows-archive.ps1 -Archive TransAI-v1.0.0-win64.zip
```

</details>

---

## 📚 更多文档

- [文档索引](docs/README.md) — 完整项目说明与集成文档
- [离线 OCR 说明](docs/ocr.md) — 内置 PP-OCRv3 + ncnn 推理管线与构建选项
- [Wayland / Hyprland 集成指南](docs/hyprland-integration.md) — 热键绑定与点击外部自动隐藏配置
- [更新日志](CHANGELOG.md) — 各版本详细变更记录
- [开发规范](AGENTS.md) — 源码架构、设计约定与测试体系
- [第三方开源许可](THIRD-PARTY-NOTICES.md) — Qt、QHotkey、ncnn、PP-OCR 等组件许可声明

---

<div align="center">
  <sub>TransAI · Built with ❤️ using Qt 6 &amp; QML · 如果这个项目对你有帮助，欢迎点一颗 ⭐ Star！</sub>
</div>
