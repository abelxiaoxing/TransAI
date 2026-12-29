# AGENTS.md - TransAI Project Guide

## Project Overview
TransAI is a cross-platform Qt6/QML translation application with global hotkeys, tray integration, single-instance command forwarding, and read-only native selection capture.

## Build Commands

### Prerequisites
- Qt 6.9+ (tested with 6.11), with Quick + Network + DBus (DBus is Linux-only, for portal screenshots). The bundled OCR backend also needs a compiler with OpenMP support (gcc/clang/MinGW ship it; `libgomp` is the runtime on Linux/MinGW, `vcomp140.dll` on MSVC)
- CMake 3.16+
- C++17 compatible compiler
- X11 development libraries (Linux)

### Build Process
```bash
# Fetch the bundled OCR models first (git-ignored, ~13 MB, pinned checksums)
./scripts/fetch_ocr_models.sh

# Configure and build
mkdir build && cd build
cmake -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="$QT_PATH" ..
make -j$(nproc)

# Install (Linux, user-level, no root)
./build_install.sh
```

### Platform-Specific Setup
- **Linux**: Requires X11; software rendering backend by default (override with `QT_QUICK_BACKEND` before launch). Xvfb exercises external X11 selection in tests.
- **Windows**: Uses MinGW or MSVC toolchain (`scripts/windows-*.ps1`)
- **macOS**: Requires macOS SDK and ApplicationServices framework

## Project Structure

### Source Organization
```
src/
├── main.cpp                        # Entry point, CLI, single-instance bootstrap
├── PropertyMacros.h                 # Q_PROPERTY_AUTO macro and common defs
├── app/
│   ├── ApplicationCommandServer.*  # Local socket server for single-instance commands (stop() releases socket/lock before update restart)
│   ├── AutoStartManager.*          # Launch-at-login registration (Windows HKCU Run + StartupApproved, Linux XDG autostart, macOS LaunchAgents)
│   ├── ClipboardHelper.*           # QML-facing QClipboard wrapper (context property "clipboard"; copies result text without a selection)
│   ├── ScreenshotPreviewProvider.*  # Compact toolbar thumbnail for vision sessions (image://transai-screenshot)
│   ├── TranslationHistory.*        # Recent-translation store (context property "translationHistory"; translation-history.json, newest-first, capped at 100) + cache lookup for repeated requests
│   ├── WindowDismissHelper.*       # Click policy, screen placement and system backdrop (context property "windowDismiss")
│   └── WindowMaterialMac.mm        # AppKit backdrop behind the Qt view
├── update/
│   ├── UpdateLogic.*               # Pure SemVer, manifest/SHA256SUMS parsing, China mirror failover URL builder, package header + SHA-256 verification (unit-tested)
│   └── UpdateService.*             # Auto-update coordinator (context property "updateService"): silent check, mirror failover download, in-place replace & restart
├── input/
│   ├── GlobalShortcutManager.*     # QHotkey-based global hotkeys (QML type; disabled on Wayland); sole authority on which action owns which chord
│   ├── ShortcutConflict.h          # Header-only "one chord = one action" arbitration (unit-tested)
│   ├── GlobalClickMonitor.*        # Passive evdev BTN_LEFT observer for click-outside-to-hide on Wayland (context property; needs /dev/input read access)
│   ├── SelectionTextProvider.*     # Selected-text extraction per platform (QML type)
│   ├── FocusedSelection*           # Windows UI Automation / macOS Accessibility selected text
│   └── WindowsSelectionFallbackPolicy.h  # Header-only Windows copy-fallback guards (terminal blocklist, clipboard allowlist, Ctrl+C sequence; unit-tested)
├── providers/
│   ├── ProviderDefaults.h          # Shared provider defaults (server URLs, api-key check)
│   ├── ApiError.h                  # Shared OpenAI-style error-payload message extraction
│   ├── ProviderEndpointBuilder.*   # Chat/models URL normalization per provider (static helpers)
│   ├── NetworkErrorMapper.*        # Shared QNetworkReply error → user-facing message mapping
│   ├── ModelDiscoveryService.*     # /v1/models + ollama /api/tags detection (QML type; 15s transfer + 30s overall cap)
│   └── ThinkingPolicy.*            # Automatic thinking-suppression policy (params + rejection retry)
├── settings/
│   ├── Setting.*                   # config.json load/save + active provider config
│   └── SecretStore*.h/cpp/mm       # OS keychain for the API key (libsecret / Keychain / DPAPI; null fallback)
├── ocr/
│   ├── OcrEngine.h                 # OCR backend interface (context property "ocrEngine") + per-backend factories
│   ├── OcrEngineFactory.cpp        # createOcrEngine(): vision / bundled ncnn / tesseract / unavailable
│   ├── RapidOcrEngine.cpp          # Linux/Windows default: bundled PP-OCR det+rec on ncnn, in-process
│   ├── OcrPostProcess.*            # Pure helpers: score map → boxes, reading order, CTC decode (unit-tested)
│   ├── OcrModelLocator.*           # Pure helper: bundled model file discovery (env/override/app dir/install)
│   ├── TesseractOcrEngine.cpp      # Build-time fallback: tesseract CLI via QProcess
│   ├── VisionOcrEngine.mm          # macOS backend: VNRecognizeTextRequest (Vision framework)
│   └── OcrEngineNull.cpp           # Unavailable fallback backend
├── translation/
│   ├── StreamingChatClient.*       # Shared streaming chat-completion base (SSE, timeouts, thinking retry, terminal signals)
│   ├── TranslationService.*        # Text translation (StreamingChatClient subclass: validation + PromptBuilder body)
│   ├── StreamParser.*              # SSE chunk parser (OpenAI-compatible + raw JSON)
│   ├── TranslationRequest.h        # Request struct (text/target language/provider credentials)
│   └── PromptBuilder.*             # Per-mode system/user prompt construction
├── capture/
│   ├── ScreenshotCaptureService.*  # Unified screenshot entry (QML type): Wayland portal vs QScreen fallback
│   ├── ScreenshotGeometry.h        # Header-only preview-pixel → original-image rect mapping (unit-tested)
│   └── PortalScreenshotBackend.*   # xdg-desktop-portal Screenshot over D-Bus (Linux/Wayland)
├── vision/
│   ├── VisionTranslationService.*  # Multimodal translation (StreamingChatClient subclass: image payload + vision messages + error guidance)
│   ├── ImagePayloadBuilder.*       # QImage → scaled JPEG → base64 data URL (pure logic)
│   └── VisionModelCapability.h     # Header-only runtime-learned vision routing policy (never guesses by model name)
qml/
├── main.qml                        # Main window, drag, shortcuts and command dispatch
├── AppTray.qml                     # Native tray actions, skipped on headless platforms
├── WindowGeometry.qml              # Per-page sizes, motion, manual resize persistence
├── AppView.qml                     # Translation / manual input / editable OCR display
├── TranslationSession.qml          # Request lifecycle, OCR routing, cache and history
├── MainHistoryPopup.qml            # Recent-translations popup (used by AppView)
├── UpdatePromptOverlay.qml         # In-window update prompt + live download/verify/restart progress overlay
├── SettingView.qml                 # Settings page skeleton: header + section wiring, load/save orchestration
├── settings/                       # Setting sections, in page order: General(Language+AutoStart)/Provider/Model/Hotkey/Screenshot/Update +
│                                   #   shared SectionCard/SettingsRow/StatusPill/ShortcutRecorder/ThemedSwitch
│                                   #   (HotkeySection generates all three recorders and Wayland command rows)
├── AppBackground.qml               # Obsidian glass page canvas with opaque fallback
├── GlassSurface.qml                # Shared glass card / inset editor material
├── ThemedComboBox.qml              # Shared dark-theme ComboBox (compact toolbar + settings page)
├── GTextEdit.qml                   # Flickable-based text editor with thin overlay scrollbar
├── VectorIcon.qml                  # Zero-dependency Canvas vector line icons (24x24 grid)
├── ToolIconButton.qml              # Compact monochrome icon button with tooltip & accessibility
├── ThemeColors.qml                 # Dark-palette singleton (registered in qmldir)
├── I18n.qml                        # UI-language singleton (en / zh-CN, registered in qmldir)
├── qmldir                          # QML module registration
lib/                                # Third-party dependencies (QHotkey)
docs/                               # Phased implementation blueprints
scripts/                            # Windows build/publish scripts
```

## Key Patterns and Conventions

### C++ Coding Standards
- **Header Guards**: `#ifndef CLASSNAME_H` / `#define CLASSNAME_H`
- **QML Integration**: `qmlRegisterType<T>("TransAI", 1, 0, "TypeName")` in main.cpp
- **Properties**: `Q_PROPERTY_AUTO(TYPE, member)` macro from `src/PropertyMacros.h` (const getter, const-ref setter)
- **Services**: QML-instantiated types expose translationStarted and terminal Finished / Incomplete / Failed / Stopped signals.
- **Request APIs**: explicit Q_INVOKABLE parameters (e.g. `TranslationService.translate(text, targetLanguage, provider, apiServer, apiKey, model)`) — QVariantMap request bags were removed so arity/type mistakes surface at the call site

### QML Patterns
- **Theme Colors**: Single source of truth is the `ThemeColors` singleton (qml/ThemeColors.qml). Views alias needed tokens as readonly properties; do not hardcode palette hex values.
- **Shared chrome**: Page backgrounds come from `AppBackground`; settings-page dropdowns use `ThemedComboBox`; settings sections are built from `qml/settings/` (SectionCard/SettingsRow + per-domain Section). Extend those components instead of copying their styles. Every card body row goes through `SettingsRow` (uppercase left label + control column aligned at `fieldColumnX`); card headers carry only the title, so a new setting is a `SettingsRow`, never a `headerData` slot.
- **Declarative state**: Avoid imperative assignments that break bindings (e.g. opacity driven by MouseArea state must stay a binding).
- **Main-view sessions**: `TranslationSession` invalidates the active request before cancelling its producers. The result panel listens only to the new request's service. Only full success writes the immutable source/target snapshot to history; cached and incomplete sessions have no active producer. Stream updates are coalesced at 50 ms. In vision mode a thumbnail in the toolbar replaces the input row. Both Translate and its shortcut resubmit the original image, never the thumbnail; clicking the preview returns to the preserved text draft.
- **Repeated-request cache**: the history *is* the cache. `TranslationSession.submitText()` asks `TranslationHistory::findCachedResult(source, targetLanguage)` (source compared after trimming) before sending anything, and fills the panel from the stored answer without a network request — nothing extra is stored and no duplicate entry is written on a hit; only the text and OCR legs use it, images have no comparable key. History recording is unconditional (no settings switch): every successful translation is stored, the file survives restarts, and the only way to wipe it is the Clear button in the main-view history popup (which also disables the cache). A hit marks `cacheHitKey`, so the status pill reads "From history" and pressing Translate again on that same request is an explicit retranslation (cache bypassed once, fresh answer then replaces the cached entry).
- **Errors**: C++ services map network failures through `NetworkErrorMapper` so model detection and translation share the same wording; server payload messages still win.
- **Accessibility**: icon-only / text-as-button controls carry `Accessible.role` + `Accessible.name` (and `onPressAction` where meaningful).
- **Property naming trap**: in QML, a property whose name is `on` + a capitalized word (`onAccent`) is parsed as a signal handler, not a declaration ("Cannot assign a value to a signal"). Theme tokens therefore use names like `accentForeground`.
- **QML can only call slots / `Q_INVOKABLE` methods**: a plain C++ virtual is visible to QML but not callable — `ocrEngine.recognize(image)` logged `TypeError: Property 'recognize' of object OcrEngine(...) is not a function`, returned `undefined`, and emitted no signal, so the OCR leg hung on "Recognizing text..." forever with nothing in the C++ tests failing. Every entry point QML calls is `Q_INVOKABLE`, `tests/tst_rapidocr.cpp::recognizeIsCallableFromQml` drives the engine through a real `QQmlEngine` as the guard, and `TranslationSession.watchdog` (20 s) turns any silently dead backend into a visible error instead of a stuck session.
- **Global hotkeys**: `GlobalShortcutManager` is the single funnel for every hotkey (`registerShortcut(actionId, sequence)`), and it refuses a chord another action already holds — QHotkey alone accepts a duplicate (it dedups the native grab in its internal multihash) and then fires *every* action bound to that chord on one key press, so the check lives in `input/ShortcutConflict.h` before the platform call. `main.qml` owns one `registrar` (contract: `setShortcut(actionId, shortcut)` -> bool plus `lastError`). `HotkeySection` uses the command IDs `translate-selection`, `translate-screenshot`, `extract-text` for both registration and dispatch. Defaults are Alt+E, Alt+D and Alt+F; never overwrite explicit custom/empty bindings. Failures are shown beside the owning recorder. Conflict reasons are fixed English sentences so `I18n._zhTable` can translate them.
- **Window Management**: `ensureWindowVisible()` keeps windows on screen; auto-hide is click-driven (see Window Management gotcha), Esc / ✕ always hide
- **Platform Detection**: `Qt.platform.os` for platform-specific UI adjustments

### Settings Storage
- Release packaging requires the bundled OCR models: `scripts/windows-*-publish.ps1`
  throw and `build_install.sh` exits when `res/ocr/models` is incomplete. Run
  `scripts/fetch_ocr_models.sh` first; `TRANSAI_SKIP_OCR_MODELS=1` opts out on
  Linux. Downloads, installs and Windows archives verify the five SHA256 digests
  from `scripts/verify-ocr-models.cmake`. On push/PR Windows CI packages the real
  MinGW binary and launches it from the extracted zip without the SDK on PATH.
  The manual `packaging-dryrun` workflow exercises rejection of invalid inputs.
- Shell-script syntax (`build_install.sh`, `scripts/fetch_ocr_models.sh`) is
  parsed by the linux CI job (`bash -n`), because a typo there only bites the
  person running an install by hand
- Location: `QStandardPaths::AppConfigLocation` (`~/.config/TransAI/config.json` on Linux)
- Format: JSON with `configVersion`; per-provider keys (`openaiApiServer/openaiApiKey/openaiModel`, `ollamaApiServer/ollamaModel`) plus active `provider`, `shortCut`, `extractTextShortCut`, `displayLanguage` (`en` / `zh-CN`; absent/empty falls back to the system UI language), the main-view preference (`targetLanguage` — empty = not set), screenshot-translation keys (`screenshotShortCut`, `screenshotTranslateMode` = `auto`|`vision`|`ocr`, `screenshotVisionModel` (empty = follow current model), `screenshotMaxImageWidth` = 1600, `screenshotJpegQuality` = 85), and window geometry (`windowWidth/windowHeight` and `settingsWindowWidth/settingsWindowHeight`; 0 = not set; clamped to bounds shared with QML through `Setting`'s CONSTANT geometry properties). Migrations: `configVersion < 2` configs have their legacy top-level `apiKey/apiServer/model` lifted into the per-provider keys by `migrateLegacyConfig()` (older keys are left on disk for downgrades), a newer `configVersion` only logs a warning, and the removed `thinkingMode` / `historyEnabled` / `clearHistoryOnExit` keys are dropped on the next save (history is always recorded now and never wiped on quit)
- API keys belong to an HTTP(S) origin, not to the editable URL field. The OS store (libsecret, Keychain or DPAPI) is preferred; read failure is distinct from absence or explicit clearing. A failed rotation/clear must not revive an older stored key on the next launch. Plaintext fallback files are owner-only on Unix.

### Single-Instance & Selection Translation
- `TransAI --translate-selection` / `--translate-screenshot` / `--extract-text` / `--background` / plain launch: `ApplicationCommandServer::startOrForward()` elects one listener under a per-user lock, forwards to an existing listener, and reclaims stale endpoints only under that lock.
- Wayland: QHotkey is disabled; users bind their own desktop hotkeys to `TransAI --translate-selection` / `--translate-screenshot` / `--extract-text`.
- No selection opens the focused manual editor, preserving and selecting unsent drafts. Enter inserts a newline; Ctrl+Enter translates. Permissions are a non-blocking hint, not a failed translation.
- X11: read PRIMARY; Wayland: `wl-paste --primary` with Qt primary-selection fallback. Windows reads UI Automation's focused `TextPattern` (plus `TextChildPattern` container and nearby ancestors), falling back to a guarded `Ctrl+C` copy with allowlisted clipboard snapshot/restore and sequence-number verification only for non-password, non-terminal controls that do not expose UIA selection; macOS reads Accessibility's selected text. Never use a pre-existing clipboard entry as evidence of a selection.

### Screenshot Translation (multimodal + OCR)
- `extract-text` always uses local OCR. It auto-copies successful text and exposes it for editing, without consulting the translation cache, uploading the image or writing history. Only explicit submission translates the text.
- Screenshot translation: trigger → hide window → capture → vision or OCR. OCR displays the recognized text, then translates with the captured target language and records a screenshot history entry with that text. A 20 s watchdog bounds the recognition phase. Vision keeps the original image available for retry until the preview is dismissed.
- Mode routing (`Setting::resolveScreenshotRoute()` / `VisionModelCapability::decideScreenshotRoute()`): explicit `vision`/`ocr` win; `auto` never guesses from model names — it always tries vision first for unseen models, transparently falls back to local OCR if the endpoint rejects image input before streaming, and persists the learned `(provider, server, model) -> bool` result in `config.json` (`visionModelCapabilities`) so subsequent screenshots route directly. Auth/network/quota/model-not-found/policy/size errors never trigger fallback or poison the cache; clicking Detect/Refresh in Settings clears the learned cache for the active provider/server.
- OCR backends (`src/ocr/`): **bundled RapidOCR** (PP-OCRv3 mobile det+rec on ncnn, in-process, ~13 MB of models fetched by `scripts/fetch_ocr_models.sh` into the git-ignored `res/ocr/models/`) is the default on Linux/Windows; the tesseract CLI backend remains only as a build-time fallback (`-DTRANSAI_BUNDLED_OCR=OFF`); macOS uses the Vision framework (`VNRecognizeTextRequest`, zh-Hans+en). QML always sees a valid `ocrEngine` context property. See `docs/ocr.md` for the model pipeline, build options and known limitations (axis-aligned boxes only, no angle classifier).
- OCR speed hinges on **OpenMP**: ncnn parallelises each kernel with `#pragma omp parallel for num_threads(opt.num_threads)` and this ncnn version has no fallback thread pool, so `NCNN_OPENMP=OFF` silently serialises the whole pipeline (measured: thread count made zero difference, 12-line 1080p screenshot took 2.8 s instead of 0.55 s). `CMakeLists.txt` now auto-enables it via `find_package(OpenMP)` and warns when missing; `RapidOcrEngine` caps `opt.num_threads` at 4 (`clamp(idealThreadCount, 1, 4)`, hyperthreads measure slower) and logs the value in `bundled OCR ready: ... threads: N`. The Windows publish scripts copy `libgomp-1.dll`/`vcomp140.dll` only when the built exe imports it (`Test-BinaryImportsDll` in `scripts/release-assets.ps1`)
- Wayland capture requires xdg-desktop-portal (system UI handles region selection); X11/Windows/macOS grab every screen and open the in-app fullscreen region-selection overlay (`qml/RegionSelectorWindow.qml`, one per screen; drag = select, Esc/right-click = cancel)
- The vision request reuses provider/server/key/model with the `screenshotVisionModel` override (empty = follow current); image payloads never touch `PromptBuilder`, and QML never sees base64
- Portal handle tokens must be valid D-Bus object-path elements — strip dashes from UUIDs

### API Communication
- **Streaming**: SSE parsing with cross-chunk buffering; `[DONE]` handling; raw-JSON fallback for error bodies
- **Timeouts**: 30s inactivity (transfer timeout, resets while data streams) plus a 5-minute overall cap per request, both in `StreamingChatClient`; the overall-timeout abort deliberately keeps the reply connected so the finished handler emits `translationFailed` (a user `abort()` disconnects first and emits `translationStopped` — the two paths never mix); 15s for model detection
- **Error model**: one terminal outcome per request. `translationIncomplete(partial, reason)` keeps truncated/filtered text visible without caching it; other outcomes are Finished, Failed or Stopped.
- **Thinking suppression**: `ThinkingPolicyBuilder` selects DeepSeek `thinking.type`, Qwen `enable_thinking`, OpenAI/Ollama `/v1` `reasoning_effort` or OpenRouter `reasoning.effort`. Both paths use the same direct-answer suffix. An explicit HTTP 400/422 parameter rejection before any content gets one retry at the lowest advertised supported level or without the parameter. `StreamingChatClient` shares successful fallbacks in memory by provider/endpoint/model. `StreamParser` filters residual `<think>` blocks.

## Important Gotchas

### Platform-Specific Issues
1. **Linux**: `QT_QUICK_BACKEND=software` is the default (GPU pipeline failures); users can override the env var
2. **Wayland**: global hotkey registration is not available; use the command-server path
3. **macOS**: ApplicationServices framework required for simulated copy
4. **Qt logging on systemd distros**: qDebug output goes to the systemd journal, not stderr; use `journalctl --user` when debugging, or `QT_FORCE_STDERR_LOGGING=1`
5. **Headless platforms (offscreen/minimal/dummy)**: GlobalShortcutManager refuses registration there (QHotkey's X11 backend segfaults); the window skips native tray and hotkey setup there

### Window Management
- `WindowGeometry.qml` saves only user-resized dimensions. Translation starts at 440×192, fits up to 70% of the current available screen height, and uses 480px width for image translation unless manually sized. Settings targets 620×760 within the available area and restores the translator's position/size on return. System material is optional (DWM, AppKit, supported KWin X11); without it `AppBackground` stays opaque.
- The window is frameless (`Qt.FramelessWindowHint`) across all platforms and starts unpinned (not always-on-top); the pin toggle mutates `mainWindow.flags` and opts into always-on-top. Both the pin button (`pinButton`, top-left) and close button (`windowCloseButton`, top-right) are window-level chrome owned by `main.qml` (z above the page stack), so they behave identically on the translation and settings pages and never scroll away with the settings Flickable; both page headers reserve `chromeInset` on left and right for them. State lives in `mainWindow.pinned` (single source of truth, written only by `mainWindow.setPinned()`), which the auto-hide logic reads — pages never touch the flag. On Wayland/macOS (`useTransparentRoundedWindow`), `windowFrame.radius` is propagated to `AppBackground` and page headers so corners clip cleanly; 8-way resize handles use `startSystemResize()` where supported and a manual global-coordinate fallback on macOS/unsupported WMs
- Auto-hide is click-driven, not focus-driven. The real "clicked outside" signal is `GlobalClickMonitor` (passive read-only evdev BTN_LEFT observation, context property `globalClickMonitor`). Telling an outside click from an in-window one is subtle: the `HoverHandler` in `main.qml` lies while an in-window popup (default `Popup.Item`, e.g. the model/provider dropdowns) is open — the popup captures hover, so clicks on it report `hovered=false` at the window root. `main.qml` therefore defers the hide decision ~120 ms after each evdev press (`outsideClickCheckTimer`) and consults `WindowDismissHelper::msecsSinceLastWindowPress()` — an event filter on the root window (`trackWindow()` in main.cpp) that timestamps every press delivered to the window. evdev usually wins the race against the compositor-forwarded window event, hence the deferral; a press paired with a recent in-window press (<250 ms) is never click-outside. This exists because Wayland clients receive NO event for clicks landing on other windows; it needs read access to pointer device nodes (uaccess rule, see docs/hyprland-integration.md) and degrades gracefully without it. Deactivation-driven hides still go through `tryAutoHide()` → `WindowDismissHelper::shouldHideOnDeactivate()`: X11 queries the X server's live button mask via `XQueryPointer` (hides only when the focus loss came from a left-click); Windows/macOS treat any deactivation as a click; Wayland hides only when the deactivation clearly was not caused by the pointer leaving (>300 ms after the last leave). Under focus-follows-mouse compositors (e.g. Hyprland `input:follow_mouse=1`) without evdev access the window survives mouse moves and is dismissed with Esc or the ✕ button

## Testing Strategy

### Current State
- CI (`.github/workflows/ci.yml`) builds on Ubuntu with Qt 6.9 and runs the
  full test suite plus a headless smoke test on every push/PR; Windows
  (MinGW) and macOS jobs run build + tests as **blocking** coverage (all
  three platforms gate the build)
- A separate `sanitizers` job rebuilds and runs the whole suite with
  AddressSanitizer + UndefinedBehaviorSanitizer (`detect_leaks=0`)
- The bundled OCR backend pulls ncnn in via FetchContent (CPU-only, SIMD
  profile `portable` by default, OpenMP enabled when available): the first
  configure spends ~5–10 min building ncnn. `-DTRANSAI_BUNDLED_OCR=OFF` (or
  `-DTRANSAI_OCR_FETCH_NCNN=OFF` with no system ncnn) keeps a build
  tesseract-only
- The smoke test fails on QML runtime errors (`TypeError`, `ReferenceError`,
  `Unable to assign`, `qrc:/qml/….qml:N:` …), because a broken QML component
  leaves the process alive with an empty window
- Unit tests live in `tests/` (StreamParser, ThinkingPolicy,
  ProviderEndpointBuilder, NetworkErrorMapper, I18n incl. a key-coverage drift
  guard over all QML sources, VisionModelCapability, ImagePayloadBuilder,
  ScreenshotGeometry, Setting persistence incl. secret-store migration/write
  suppression with a fake store + configVersion migration, TranslationHistory
  persistence + cached-result lookup, OCR language selection, OCR row assembly
  (groupRows/mergeRowMembers/joinRowTexts/normalizeSpacing) and the bundled
  engine driven through a real QQmlEngine, ShortcutConflict
  hotkey uniqueness, WindowDismissHelper pairing/offscreen
  policy, ApplicationCommandServer forwarding + stale-socket takeover, plus
  end-to-end StreamingChatClient text and vision request tests against a
  scripted in-process HTTP/SSE server), built when Qt6::Test is available:
  ```bash
  cmake -D CMAKE_BUILD_TYPE=Release -D CMAKE_PREFIX_PATH="$QT_PATH" ..
  ctest --test-dir build --output-on-failure
  ```
- `tst_appflows` drives the actual Qt Quick views against loopback endpoints (cache takeover, image retry, incomplete replies, failed history deletion and credential isolation). The headless smoke test also instantiates the whole application.
- Smoke test without a display:
  ```bash
  QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build/TransAI --background
  QT_QPA_PLATFORM=offscreen ./build/TransAI --translate-selection   # from a 2nd process
  ```
- Check QML/engine errors via `journalctl --user` (see logging gotcha above)

### Recommended Test Areas (manual, not yet automated)
1. Provider switch openai ↔ ollama and config persistence
2. Model detection against OpenAI-compatible and Ollama endpoints
3. Hotkey re-registration from the settings page
4. Streaming translation abort (partial result + Stopped status)
5. Real keychain backends (libsecret / Keychain / DPAPI) — untestable in CI:
   no desktop keyring daemon on the runners

## Third-party Components

- `THIRD-PARTY-NOTICES.md` (repository root) lists every bundled/linked
  third-party component with its license (Qt LGPL, QHotkey MIT, ncnn BSD-3,
  PP-OCR models Apache-2.0, OpenMP runtime GPL-3.0-with-GCC-exception) and what a
  release artifact must ship. Update it whenever a dependency is added or its
  pin changes.

## Release Engineering

- Version lives in `project(TransAI VERSION ...)` (`CMakeLists.txt`, currently
  1.0.0); `-D APP_VERSION=<tag>` overrides it per build and feeds
  `QApplication::applicationVersion()` (`TransAI --version`) plus the Windows
  VERSIONINFO generated from `res/logo/version.rc.in`
- `.github/workflows/release.yml` builds the Linux tarball, Windows ZIP and
  macOS universal ZIP. The macOS job shares `.github/workflows/macos-bundle.yml`
  with PR CI: it packages once with `macdeployqt`, then tests the extracted app
  on native arm64 and x86_64 runners. No Apple signing identity is required for
  these ad-hoc builds. Only `create_release=true` creates a draft GitHub release.
- `LICENSES/` holds the third-party texts that ship with the relevant binaries
  (inside `TransAI.app/Contents/Resources/licenses` on macOS). Adding a dependency
  means adding its text here **and** updating `THIRD-PARTY-NOTICES.md`; the linux
  CI job fails on an empty text file
- `CHANGELOG.md` is written for users; add an entry per release tag

## Documentation References

- [文档索引](docs/README.md)：当前保留的项目说明、平台集成、OCR、发布和许可文档。
- [项目说明](README.md)：用户功能和快速开始。
- [开发规范](AGENTS.md)：源码结构、配置、测试和发布约定。


## Development Workflow

### Git Conventions
- Feature branches; descriptive commit messages in English or Chinese
- Conventional-commit style seen in history: `feat(scope):`, `refactor(scope):`, `docs:`, `style(qml):`

### Code Organization
- C++ backend logic with QML frontend; clear separation between services and UI
- Resources embedded via Qt resource system (TransAI.qrc)
- i18n: UI display language (English / 简体中文) is handled by the `qml/I18n.qml` singleton on top of `Setting.displayLanguage`; wrap user-visible QML strings in `I18n.t(...)` and add Chinese entries to its `_zhTable`. Deliberately outside the Qt Linguist toolchain (lupdate/lrelease are not available in every build environment), so no `.ts`/`.qm` files exist
- Error i18n: fixed English error strings emitted by C++ services double as `_zhTable` keys; QML display points wrap them via `AppView.localizeError()` (composite "<guidance>\n\n<raw>" messages translate only the head; dynamic server payloads stay in English on purpose). `TranslationSession.rawError` retains the English original and AppView's displayed error is bound to the localized string

## Common Development Tasks

### Adding New QML Components
1. Create the component in `qml/`
2. Import required modules; reference `ThemeColors` for palette tokens
3. Add the file to `TransAI.qrc` (and `qml/qmldir` if it is a singleton)
4. Test on all target platforms

### Extending Settings
1. Add keys to `Setting::loadConfig()`/`updateConfig()` (keep legacy keys for migration)
2. Add UI controls in `SettingView.qml`; use `saveConfigSoon()` for text inputs (debounced)
3. Verify persistence across restarts

This guide reflects the codebase as of the Phase 1 refactor + Wayland selection work. Update it when modules move.
