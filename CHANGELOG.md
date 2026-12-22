# Changelog

All notable user-visible changes. Dates are release dates; the version in the
binaries comes from `project(TransAI VERSION ...)` in `CMakeLists.txt` (override
per build with `-D APP_VERSION=...`).

## [1.0.0] - 2026-12-23

First official release for Windows x64 and Linux x86_64. Highlights:

### Auto-Update & Launch at Login
- **Automatic update check & one-click self-update**: checks for new releases
  silently in the background on startup and displays an in-window update prompt
  when the app opens (can be toggled off in Settings). Includes built-in
  China-accelerated GitHub release mirrors with automatic failover, custom
  mirror support, mandatory package-header + SHA-256 verification, and
  unattended in-place replacement + restart on Windows (portable ZIP) and Linux
  (AppImage and self-contained tarball).
- **Launch at login**: starts TransAI quietly in the system tray (`--background`)
  on Windows (`HKCU\...\Run` with `StartupApproved` handling), Linux (XDG
  autostart `.desktop`), and macOS (`LaunchAgents`), automatically keeping the
  registered path synced if a portable directory or AppImage moves.

### Translation
- Selection translation reads the X11/Wayland primary selection, Windows UI
  Automation or macOS Accessibility. It never copies over the regular clipboard
  or sends unrelated clipboard updates. Controls without a selection report an
  error; macOS may require Accessibility permission.
  Repeated hotkeys keep only the latest request; an unresponsive native control
  reports a timeout rather than delivering a stale selection later.
- **Global hotkeys** for selection and screenshot translation (X11/Windows/
  macOS). A chord can only own one action: a duplicate binding is refused with
  an explanation instead of silently firing both. On Wayland the manager is
  disabled; bind `TransAI --translate-selection` /
  `TransAI --translate-screenshot` in the compositor instead.
- **Screenshot translation** with three modes — vision model, OCR, or automatic
  (default): vision when the configured screenshot model looks multimodal,
  otherwise OCR. The input panel always shows what is being translated: the
  recognized text on the OCR path, and the screenshot itself (with a “Screenshot
  image” badge, click to go back to typing) on the vision path.
  Pressing Translate while that image is visible translates the same image again.
- **Bundled OCR**: PP-OCRv3 detection + recognition run in-process on ncnn, so
  OCR works without installing tesseract. Traditional fallback: the tesseract
  CLI when the app is built without the bundled backend. Recognition is
  parallelised with OpenMP (~0.5 s for a full-HD screenshot with a dozen lines),
  the recognized text fills the input panel above the translation, and an OCR leg
  that never answers fails with an error after 20 s instead of sitting on
  "Recognizing text…". A screenshot translated with the vision model instead
  marks the input panel so it is clear that the text shown there is not the
  translation's source.
- **OCR text that reads like the screenshot**: recognition now runs per *visual
  row* instead of per detected box (a settings row is one line, not a label line
  plus a value line), and the recogniser's space characters are no longer
  discarded — English comes out as `The screenshot OCR pipeline`, not
  `ThescreenshotOCRpipeline`.
- **History with cache reuse**: every successful translation is stored (newest
  first, capped at 100). Repeating a request fills the panel from history and
  says "From history"; pressing Translate again forces a fresh translation.
  Switching to a cached result cancels the previous translation. Truncated or
  filtered replies remain readable, are marked incomplete, and are never cached.
  If clearing history fails, the entries remain visible so deletion can be retried.
- **Automatic thinking suppression** (DeepSeek/Qwen/Ollama/OpenAI), including a
  transparent retry when an endpoint rejects the vendor parameter.
- **API keys in the OS keychain** where available (libsecret, macOS Keychain,
  Windows DPAPI); plaintext config files are migrated one-way and kept chmod 600.
  Credentials are bound to the API origin; changing hosts, ports or protocols
  does not send the old key to the new endpoint. An unavailable keychain no longer
  turns an unrelated settings save into deletion of a credential.

### Window and UI
- Single instance: a second launch forwards its command (translate selection /
  screenshot / show) to the running instance over a local socket.
- Click-outside-to-hide distinguishes clicks from mouse movement (X11 uses the
  live button mask, Wayland uses a passive evdev observer where permissions
  allow, otherwise Esc/✕ always works).
- Pin/unpin (always-on-top), window size persistence, English/简体中文 UI.
- Moving or reopening the window on a secondary display keeps it on that monitor,
  including monitors to the left of the primary one. Opening the tray context
  menu no longer raises the translation window over the selection.

### Windows
- Bundled OCR loads from installation paths containing characters outside the
  Windows system code page. High-DPI screenshots retain their full image area.

### Packaging
- Windows archives and Linux installs ship the OCR models plus the third-party
  license texts (`licenses/`); packaging refuses to run when either is missing.
  The Windows zip carries the OpenMP runtime (`libgomp-1.dll`) when the
  executable imports it.
- The Release workflow produces `TransAI-<tag>-linux-x86_64.tar.gz`,
  `TransAI-<tag>-win64.zip`, and `TransAI-<tag>-macos-universal.zip`. The macOS
  ZIP contains a standalone app for Intel and Apple Silicon with system Vision OCR.
