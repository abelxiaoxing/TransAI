pragma Singleton
import QtQuick

// UI display language (English / 简体中文).
//
// Deliberately outside the Qt Linguist toolchain (lupdate/lrelease are not
// available in every build environment): strings are looked up in the table
// below with the English source text as the key. The active language follows
// Setting.displayLanguage — exposed to QML as the "setting" context property —
// so switching the entry in the settings page re-evaluates every binding that
// calls t() live, without an application restart.
QtObject {
    // Values are normalized by Setting on load; "en" doubles as the fallback.
    readonly property string language: setting.displayLanguage
    readonly property bool isChinese: language === "zh-CN"

    // zh-CN table. Missing entries fall back to the English source text.
    readonly property var _zhTable: ({
        // Generic
        "Back": "返回",
        "Settings": "设置",
        "Saved ✓": "已保存 ✓",
        "LOCAL": "本地",
        "CLOUD": "云端",
        "NO MODEL": "未选模型",
        "Show": "显示",
        "Hide": "隐藏",

        // General card (language & launch at login)
        "General": "常规",
        "Language": "语言",
        "DISPLAY LANGUAGE": "界面语言",
        "LAUNCH AT LOGIN": "开机自启动",
        "Start silently in the system tray at login": "开机时静默启动到系统托盘",
        "POPUP POSITION": "弹出位置",
        "Appear near the mouse cursor when triggered": "触发翻译时在鼠标光标附近弹出",

        // Software update card & prompt overlay
        "Software Update": "软件更新",
        "VERSION": "当前版本",
        "Checking for updates...": "正在检查更新…",
        "You're up to date": "已是最新版本",
        "New version available": "发现新版本",
        "New version available: v%1": "发现新版本：v%1",
        "Downloading update...": "正在下载更新…",
        "Downloading... %1%": "正在下载… %1%",
        "Verifying package...": "正在校验安装包…",
        "Installing and restarting...": "正在安装并重启…",
        "Update failed": "更新失败",
        "Cancel": "取消",
        "Checking": "检查中",
        "Update Now": "立即更新",
        "Check for Updates": "检查更新",
        "Open Releases Page": "前往发布页下载",
        "AUTO CHECK": "自动检查",
        "Check for updates automatically on startup": "启动时后台检查更新并弹窗提示",
        "DOWNLOAD SOURCE": "下载加速",
        "Auto (China accelerated)": "自动加速（国内优先）",
        "GitHub direct": "GitHub 直连",
        "Custom mirror": "自定义镜像",
        "MIRROR URL": "镜像地址",
        "Includes bug fixes and improvements.": "包含问题修复与体验优化。",
        "Applying update, TransAI will restart automatically.": "正在应用更新，TransAI 即将自动重启。",
        "Checking SHA-256 integrity...": "正在校验 SHA-256 完整性…",
        "Connecting to download mirror...": "正在连接下载镜像…",
        "Mirror: %1": "当前镜像：%1",
        "Could not complete the update.": "无法完成更新。",
        "Skip this version": "跳过此版本",
        "Later": "稍后",
        "Retry": "重试",

        // AI provider card
        "AI Provider": "AI 服务",
        "PROVIDER": "服务商",
        "PRESETS": "常用预设",
        "OpenAI / Compatible API": "OpenAI / 兼容 API",
        "Ollama (Local)": "Ollama（本地）",
        "API SERVER": "API 地址",
        "API KEY": "API 密钥",
        "Clear saved key": "清除已保存的密钥",
        "Required — paste the API key for your provider.": "必填——请粘贴你的服务商 API 密钥。",
        "This key doesn't look like a typical API key. Double-check it if requests fail.": "这个密钥看起来不像常规 API 密钥。如果请求失败，请再检查一遍。",

        // Model card
        "Model": "模型",
        "MODEL": "模型",
        "Scanning": "扫描中",
        "Refresh": "刷新",
        "Detect": "检测",
        "Select from the list, or type a name": "从列表中选择，或直接输入名称",
        "Type a model name, or detect from the server": "输入模型名称，或从服务器检测",
        "No matching models": "没有匹配的模型（可直接输入自定义名称）",
        "Toggle model list": "展开或收起模型列表",
        "%1 models detected — pick one from the dropdown.": "已检测到 %1 个模型——请从下拉列表中选择。",

        // Hotkey card
        "Global Hotkey": "全局快捷键",
        "SELECTION": "划词翻译",
        "SCREENSHOT": "截图翻译",
        "EXTRACT TEXT": "截图识字",
        "Extract text": "截图识字",
        "Text extracted": "已识别文字",
        "Local OCR only. Recognized text replaces the clipboard contents.": "仅在本地识字，成功后会替换剪贴板内容。",
        "Global hotkeys aren't available on Wayland. Bind shortcuts in your desktop settings to run these commands:": "Wayland 下无法注册全局快捷键。请在桌面环境的快捷键设置中绑定以下命令：",
        "Click to record a shortcut": "点击录制快捷键",
        "Unavailable on this platform": "当前平台不可用",
        "Press keys…": "请按下快捷键…",
        "Esc to cancel": "按 Esc 取消",
        "Restore defaults": "恢复默认快捷键",
        "Couldn't register '%1'. It may be reserved by the system or another app.": "无法注册“%1”。该快捷键可能已被系统或其他应用占用。",
        // Fixed reasons GlobalShortcutManager reports when a chord is already
        // taken (one hotkey = one action).
        "This shortcut is already assigned to Translate selection": "该快捷键已用于“翻译选中文本”",
        "This shortcut is already assigned to Translate screenshot": "该快捷键已用于“截图翻译”",
        "This shortcut is already assigned to Extract text": "该快捷键已用于“截图识字”",
        "This shortcut is already assigned to another action": "该快捷键已被其他功能占用",

        // Screenshot translation card
        "Screenshot Translation": "截图翻译",
        "Drag to select a region · Esc or right-click to cancel": "拖拽框选截图区域 · Esc 或右键取消",
        "Translate screenshot · Drag to select · Esc or right-click to cancel": "截图翻译 · 拖拽框选区域 · Esc 或右键取消",
        "Extract text · Drag to select · Esc or right-click to cancel": "截图识字 · 拖拽框选区域 · Esc 或右键取消",
        "Screen capture is not available on this platform": "当前平台无法截取屏幕",
        "VISION MODEL": "视觉模型",
        "Follow current model": "跟随当前模型",
        "Auto: verified vision support for this model.": "自动：已验证该模型支持视觉识别。",
        "Auto: image input rejected by this model — using local OCR.": "自动：该模型不支持图片输入，已切换为本地 OCR。",
        "Auto: tries vision first and automatically falls back to local OCR if unsupported.": "自动：优先尝试视觉模型，不支持图片时自动回退到本地 OCR。",
        "This model previously rejected image input. Pick a vision-capable model or switch to Auto/OCR.": "该模型此前拒绝了图片输入。请选择支持视觉的模型，或切换到自动 / OCR 模式。",
        "Advanced": "高级",
        "MAX IMAGE WIDTH": "图片最大宽度",
        "JPEG QUALITY": "JPEG 质量",
        "Enter a value between %1 and %2": "请输入 %1 到 %2 之间的整数",

        // Main view
        "Quick Translate": "快速翻译",
        "Translating...": "翻译中…",
        "Error": "错误",
        "Stopped": "已停止",
        "Incomplete": "未译完",
        "From history": "来自历史记录",
        "Ready": "就绪",
        "Translated": "翻译结果",
        "Translate (Ctrl+Enter)": "翻译 (Ctrl+Enter)",
        "Translate ⌘Enter": "翻译 ⌘Enter",
        "Retranslate (Ctrl+Enter)": "重新翻译 (Ctrl+Enter)",
        "Retranslate ⌘Enter": "重新翻译 ⌘Enter",
        "Clear input": "清空输入",
        "Type or paste text to translate...": "输入或粘贴要翻译的内容…",
        "Expand source": "展开原文",
        "Collapse source": "收起原文",
        "Copy": "复制",
        "Copied": "已复制",
        "Copied ✓": "已复制 ✓",
        "Stop": "停止",
        "Auto": "自动",
        "History": "历史记录",
        "Search history...": "搜索历史记录…",
        "No matching history": "没有匹配的历史记录",
        "Copy translation": "复制译文",
        "Screenshot translate": "截图翻译",
        "Screenshot translate (%1)": "截图翻译 (%1)",
        "Open Settings": "打开设置",
        "Clear": "清空",
        "No history yet": "暂无历史记录",
        "Could not clear history. Check disk space and file permissions.": "未能清空历史记录，请检查磁盘空间和文件权限。",
        "[Screenshot]": "[截图]",
        "Return to text input": "返回文字输入",
        "Preview screenshot": "预览截图",
        "Reset zoom": "重置缩放",
        "Copy image": "复制图片",
        "Pin preview": "固定预览",
        "Unpin preview": "取消固定预览",
        "Copy command": "复制命令",
        "MODE": "模式",
        "Vision model": "视觉模型",
        "Recognizing text...": "正在识别文字…",
        "OCR timed out: no text was recognized": "OCR 超时：未能识别出文字",
        "No text recognized in the screenshot": "截图中没有识别到文字",
        "OCR is not available on this system: the tesseract command was not found": "OCR 不可用：系统中未找到 tesseract 命令",
        "OCR is not available: the bundled OCR models are missing": "OCR 不可用：内置 OCR 模型文件缺失",
        "OCR is not available: the bundled OCR models could not be loaded": "OCR 不可用：内置 OCR 模型加载失败",
        "OCR is not available on this platform": "当前平台不支持 OCR",
        "OCR failed to start": "OCR 启动失败",
        "Failed to encode the image for OCR": "图片编码失败，无法进行 OCR",
        "Click-outside-to-hide is unavailable: TransAI can't read the pointer devices (/dev/input). See docs/hyprland-integration.md for the udev rule.": "“点击窗口外自动隐藏”不可用：TransAI 无法读取指针设备（/dev/input）。udev 规则配置见 docs/hyprland-integration.md。",

        // API key storage + accessibility names
        "Stored in your system keychain": "已保存在系统密钥环中",
        "Close": "关闭",
        "Translation history": "翻译历史",
        "Copy result": "复制结果",
        "Pin window": "窗口置顶",
        "Unpin window": "取消置顶",

        // App-generated error messages (C++ services emit these English
        // strings; they double as table keys. Dynamic server payloads are
        // not listed here and fall through untranslated on purpose).
        "Please enter text to translate": "请输入要翻译的文本",
        "Please select a model": "请选择模型",
        "Please provide the correct apikey": "请提供正确的 API 密钥",
        "Translation timed out: no data from the server": "翻译超时：服务器没有返回数据",
        "Translation incomplete: the model reached its output limit": "翻译未完成：已达到模型的输出上限",
        "Translation incomplete: the provider filtered the response": "翻译未完成：服务商过滤了部分或全部输出",
        "Translation timed out: the server took too long to respond": "翻译超时：服务器响应时间过长",
        "Network error: could not reach the server": "网络错误：无法连接服务器",
        "Proxy error: could not reach the server through the proxy": "代理错误：无法通过代理连接服务器",
        "Request rejected: check the API key, model name and server URL": "请求被拒绝：请检查 API 密钥、模型名称和服务器地址",
        "Protocol error: unexpected response from the server": "协议错误：服务器返回了意外的响应",
        "Server error: the API server failed to handle the request": "服务器错误：API 服务器处理请求失败",
        "Network error": "网络错误",
        "No screenshot image was provided": "没有提供截图",
        "The captured image is empty": "截取的图片为空",
        "The captured image is too small": "截取的图片过小",
        "Failed to encode the image as JPEG": "图片 JPEG 编码失败",
        "This platform does not expose selected text": "当前平台不支持读取选中文本",
        "The focused control does not expose selected text through Windows UI Automation": "当前控件不支持通过 Windows 辅助功能读取选中文本",
        "The focused application did not respond. Try screenshot translation instead.": "当前应用未响应。请尝试截图翻译。",
        "Allow TransAI in System Settings > Privacy & Security > Accessibility to read selected text": "请在系统设置 → 隐私与安全性 → 辅助功能中允许 TransAI 读取选中文本",
        "The focused control does not expose selected text through macOS Accessibility": "当前控件未通过 macOS 辅助功能提供选中文本",
        "No selected text found": "未检测到选中文本",
        "The selected region is outside the captured screen": "所选区域不在截取的屏幕范围内",
        "The selected model may not support image input. Open Settings and choose a vision-capable model for screenshot translation.": "当前模型可能不支持图片输入。请打开设置，为截图翻译选择一个视觉模型。",

        // Launch at login & auto-update errors
        "Launch at login is not supported on this platform": "当前平台不支持开机自启动",
        "Could not update launch-at-login setting": "未能更新开机自启动设置",
        "Could not open Windows startup registry key": "无法打开 Windows 启动项注册表",
        "Could not determine the application path": "无法获取当前程序路径",
        "Could not register Windows startup entry": "写入 Windows 开机启动项失败",
        "Could not remove Windows startup entry": "移除 Windows 开机启动项失败",
        "Could not create autostart directory": "无法创建自启动配置目录",
        "Could not write autostart entry": "无法写入自启动配置文件",
        "Could not save autostart entry": "无法保存自启动配置文件",
        "Could not remove autostart entry": "无法移除自启动配置文件",
        "Could not check for updates: no valid download source configured": "无法检查更新：未配置有效的下载源",
        "Could not check for updates right now. Please try again later.": "暂时无法检查更新，请稍后再试。",
        "Connection to the update mirror timed out": "连接更新镜像超时",
        "Proxy error: could not reach the update server": "代理错误：无法通过代理连接更新服务器",
        "Network error: could not reach the update server": "网络错误：无法连接更新服务器",
        "Could not reach the update server": "无法连接更新服务器",
        "No downloadable update package is available for this platform": "当前平台暂无可自动下载的更新包",
        "TransAI cannot write to its installation folder. Download the update manually from the release page.": "当前安装目录无写入权限，请前往发布页手动下载更新。",
        "No valid download mirror is available": "没有可用的下载镜像",
        "Failed to download the update from all available mirrors": "所有下载源均失败，请检查网络或切换下载源后重试",
        "Could not create temporary download file": "无法创建临时下载文件",
        "Mirror returned an unexpected error page": "镜像节点返回了错误页面",
        "Mirror returned an invalid response": "镜像节点返回了无效响应",
        "Failed to write downloaded update to disk": "写入更新包到磁盘失败",
        "Downloaded file is not a valid Windows installer": "下载的文件不是有效的 Windows 安装程序",
        "Could not prepare Windows installer for execution": "无法准备 Windows 更新安装程序",
        "Downloaded file is not a valid ZIP archive": "下载的文件不是有效的 ZIP 压缩包",
        "Downloaded file is not a valid AppImage binary": "下载的文件不是有效的 AppImage 程序",
        "Downloaded file is not a valid tar.gz archive": "下载的文件不是有效的 tar.gz 压缩包",
        "Downloaded update file is missing or empty": "下载的更新包不存在或为空",
        "Downloaded file size does not match release metadata": "下载的文件大小与发布信息不符",
        "Release metadata is missing a valid SHA-256 checksum": "发布清单缺少有效的 SHA-256 校验值",
        "Downloaded file checksum verification failed": "更新包 SHA-256 校验失败，已自动放弃安装",
        "Failed to extract the downloaded update package": "解压更新包失败",
        "Update archive is missing TransAI.exe": "更新包中缺少 TransAI.exe",
        "Update archive is missing bin/TransAI": "更新包中缺少 bin/TransAI",
        "Could not create Windows updater script": "无法创建 Windows 更新脚本",
        "Could not save Windows updater script": "无法保存 Windows 更新脚本",
        "Could not create Linux updater script": "无法创建 Linux 更新脚本",
        "Could not save Linux updater script": "无法保存 Linux 更新脚本",
        "Could not launch the updater helper process": "无法启动更新辅助进程",
        "Failed to install the downloaded update": "安装更新失败",
        "Self-update is not supported on this platform": "当前平台暂不支持一键自动更新",

        // Tray menu
        "Translate selection": "划词翻译",
        "Translate screenshot": "截图翻译",
        "Quit": "退出"
    })

    // Lookup with optional %1, %2, … substitution: t("%1 models detected", 3).
    function t(text) {
        var result = isChinese && _zhTable[text] !== undefined ? _zhTable[text] : text
        for (var i = 1; i < arguments.length; ++i) {
            result = result.split("%" + i).join(arguments[i])
        }
        return result
    }
}
