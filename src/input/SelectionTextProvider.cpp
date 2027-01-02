#include "input/SelectionTextProvider.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

#ifdef TRANSAI_HAS_NATIVE_SELECTION
#include "input/FocusedSelection.h"
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#endif

#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
#include "input/WindowsSelectionFallbackPolicy.h"
#include <QDebug>
#include <QElapsedTimer>
#include <QScopeGuard>
#include <QVector>
#include <cstring>
#include <cwchar>
#include <iterator>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {
QString waylandFailureReason(const QString& detail)
{
    QString reason = QStringLiteral("No selected text is available. Select text in another application, then trigger translation again.");
    if (!detail.isEmpty()) {
        reason += QStringLiteral(" (%1)").arg(detail);
    }
    return reason;
}

#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
static_assert(WindowsSelectionFallbackPolicy::kCfText == CF_TEXT);
static_assert(WindowsSelectionFallbackPolicy::kCfOemText == CF_OEMTEXT);
static_assert(WindowsSelectionFallbackPolicy::kCfDib == CF_DIB);
static_assert(WindowsSelectionFallbackPolicy::kCfUnicodeText == CF_UNICODETEXT);
static_assert(WindowsSelectionFallbackPolicy::kCfHdrop == CF_HDROP);
static_assert(WindowsSelectionFallbackPolicy::kCfLocale == CF_LOCALE);
static_assert(WindowsSelectionFallbackPolicy::kCfDibV5 == CF_DIBV5);
static_assert(WindowsSelectionFallbackPolicy::kVkInsert == VK_INSERT);
static_assert(WindowsSelectionFallbackPolicy::kVkLShift == VK_LSHIFT);
static_assert(WindowsSelectionFallbackPolicy::kVkRShift == VK_RSHIFT);
static_assert(WindowsSelectionFallbackPolicy::kVkLControl == VK_LCONTROL);
static_assert(WindowsSelectionFallbackPolicy::kVkLMenu == VK_LMENU);
static_assert(WindowsSelectionFallbackPolicy::kVkRMenu == VK_RMENU);
static_assert(WindowsSelectionFallbackPolicy::kVkLWin == VK_LWIN);
static_assert(WindowsSelectionFallbackPolicy::kVkRWin == VK_RWIN);

constexpr int kCopyPollIntervalMs = 5;
constexpr qint64 kModifierReleaseTimeoutMs = 300;
constexpr qint64 kSnapshotRetryTimeoutMs = 450;
constexpr qint64 kClipboardWaitTimeoutMs = 350;
constexpr qint64 kClipboardUnlockTimeoutMs = 450;
constexpr int kMaxWarmUiaTargets = 128;
constexpr SIZE_T kMaxClipboardFormatBytes = 64u * 1024u * 1024u;
constexpr SIZE_T kMaxTotalClipboardBytes = 64u * 1024u * 1024u;

struct WindowsClipboardEntry {
    UINT format = 0;
    QByteArray data;
};

struct WindowsClipboardBackup {
    bool hadData = false;
    bool canRestore = false;
    QVector<WindowsClipboardEntry> entries;
};

bool isSafeHGlobalFormat(UINT format, bool hasUnicodeText, bool hasSavedDib)
{
    if (format < 0xC000) {
        return WindowsSelectionFallbackPolicy::shouldSnapshotStandardClipboardFormat(
            format, hasUnicodeText, hasSavedDib);
    }
    if (format > 0xFFFF) {
        return false;
    }
    wchar_t name[128] = {};
    const int len = GetClipboardFormatNameW(format, name, static_cast<int>(std::size(name)));
    if (len <= 0) {
        return false;
    }
    return WindowsSelectionFallbackPolicy::isAllowedRegisteredClipboardFormatName(
        QStringView(name, static_cast<qsizetype>(len)));
}

bool snapshotClipboard(WindowsClipboardBackup* backup)
{
    *backup = {};
    if (!OpenClipboard(nullptr)) {
        return false;
    }
    const auto close = qScopeGuard([] { CloseClipboard(); });
    const bool hasUnicodeText = IsClipboardFormatAvailable(CF_UNICODETEXT) != FALSE;
    bool hasSavedDib = false;
    bool skippedOversized = false;
    SIZE_T totalBytes = 0;
    UINT format = 0;
    while ((format = EnumClipboardFormats(format)) != 0) {
        backup->hadData = true;
        if (!isSafeHGlobalFormat(format, hasUnicodeText, hasSavedDib)) {
            continue;
        }
        HANDLE handle = GetClipboardData(format);
        if (!handle || GlobalFlags(handle) == GMEM_INVALID_HANDLE) {
            continue;
        }
        const SIZE_T size = GlobalSize(handle);
        if (size == 0) {
            continue;
        }
        if (size > kMaxClipboardFormatBytes || size > kMaxTotalClipboardBytes - totalBytes) {
            skippedOversized = true;
            continue;
        }
        const void* ptr = GlobalLock(handle);
        if (!ptr) {
            continue;
        }
        QByteArray bytes(static_cast<const char*>(ptr), static_cast<qsizetype>(size));
        GlobalUnlock(handle);
        totalBytes += size;
        if (WindowsSelectionFallbackPolicy::isDibClipboardFormat(format)) {
            hasSavedDib = true;
        }
        backup->entries.push_back({format, std::move(bytes)});
    }
    backup->canRestore = !backup->hadData || (!skippedOversized && !backup->entries.isEmpty());
    return true;
}

void writeDwordClipboardFormat(const wchar_t* name, DWORD value)
{
    const UINT format = RegisterClipboardFormatW(name);
    if (format == 0) {
        return;
    }
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    if (!mem) {
        return;
    }
    void* ptr = GlobalLock(mem);
    if (!ptr) {
        GlobalFree(mem);
        return;
    }
    *static_cast<DWORD*>(ptr) = value;
    GlobalUnlock(mem);
    if (!SetClipboardData(format, mem)) {
        GlobalFree(mem);
    }
}

void restoreClipboardLocked(const WindowsClipboardBackup& backup)
{
    if (!backup.canRestore || !EmptyClipboard()) {
        return;
    }
    if (!backup.hadData) {
        return;
    }
    for (const auto& entry : backup.entries) {
        if (entry.data.isEmpty()) {
            continue;
        }
        HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(entry.data.size()));
        if (!mem) {
            continue;
        }
        void* ptr = GlobalLock(mem);
        if (!ptr) {
            GlobalFree(mem);
            continue;
        }
        std::memcpy(ptr, entry.data.constData(), static_cast<size_t>(entry.data.size()));
        GlobalUnlock(mem);
        if (!SetClipboardData(entry.format, mem)) {
            GlobalFree(mem);
        }
    }
    // Keep Windows Clipboard History / cloud sync from duplicating the restored item.
    writeDwordClipboardFormat(L"CanIncludeInClipboardHistory", 0);
    writeDwordClipboardFormat(L"CanUploadToCloudClipboard", 0);
    writeDwordClipboardFormat(L"ExcludeClipboardContentFromMonitorProcessing", 0);
}

bool restoreClipboard(HWND owner, const WindowsClipboardBackup& backup)
{
    // EmptyClipboard() + SetClipboardData() requires a real window handle as
    // clipboard owner; passing nullptr leaves the clipboard ownerless.
    if (!owner || !OpenClipboard(owner)) {
        return false;
    }
    const auto close = qScopeGuard([] { CloseClipboard(); });
    restoreClipboardLocked(backup);
    return true;
}

bool readUnicodeTextAndRestoreClipboard(HWND owner, const WindowsClipboardBackup& backup, QString* outText)
{
    outText->clear();
    if (!owner || !OpenClipboard(owner)) {
        return false;
    }
    const auto close = qScopeGuard([] { CloseClipboard(); });
    if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        HANDLE handle = GetClipboardData(CF_UNICODETEXT);
        if (handle && GlobalFlags(handle) != GMEM_INVALID_HANDLE) {
            const SIZE_T bytes = GlobalSize(handle);
            if (bytes >= sizeof(wchar_t) && bytes <= kMaxClipboardFormatBytes) {
                if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(handle))) {
                    const size_t maxChars = bytes / sizeof(wchar_t);
                    const size_t len = wcsnlen(chars, maxChars);
                    *outText = QString::fromWCharArray(chars, static_cast<qsizetype>(len));
                    GlobalUnlock(handle);
                }
            }
        }
    }
    restoreClipboardLocked(backup);
    return true;
}

QString windowClassName(HWND hwnd)
{
    if (!hwnd) {
        return {};
    }
    wchar_t className[128] = {};
    const int len = GetClassNameW(hwnd, className, static_cast<int>(std::size(className)));
    return len > 0 ? QString::fromWCharArray(className, len) : QString();
}

bool isCurrentProcessWindow(HWND hwnd)
{
    DWORD targetPid = 0;
    GetWindowThreadProcessId(hwnd, &targetPid);
    return targetPid == GetCurrentProcessId();
}

bool isCurrentProcessElevated()
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token) || !token) {
        return false;
    }
    const auto closeToken = qScopeGuard([token] { CloseHandle(token); });
    TOKEN_ELEVATION elevation = {};
    DWORD size = 0;
    if (!GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size)) {
        return false;
    }
    return elevation.TokenIsElevated != 0;
}

bool isTargetElevatedMismatch(HWND hwnd)
{
    if (!hwnd || isCurrentProcessElevated()) {
        return false;
    }
    DWORD targetPid = 0;
    GetWindowThreadProcessId(hwnd, &targetPid);
    if (targetPid == 0 || targetPid == GetCurrentProcessId()) {
        return false;
    }
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, targetPid);
    if (!process) {
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    const auto closeProc = qScopeGuard([process] { CloseHandle(process); });
    HANDLE token = nullptr;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token) || !token) {
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    const auto closeToken = qScopeGuard([token] { CloseHandle(token); });
    TOKEN_ELEVATION elevation = {};
    DWORD size = 0;
    if (!GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size)) {
        return false;
    }
    return elevation.TokenIsElevated != 0;
}

WindowsSelectionFallbackPolicy::UiaProbeOutcome classifyFocusedSelection(const FocusedSelection& selection)
{
    if (!QStringView(selection.text).trimmed().isEmpty()) {
        return WindowsSelectionFallbackPolicy::UiaProbeOutcome::Selected;
    }
    switch (selection.status) {
    case FocusedSelectionStatus::Selected:
    case FocusedSelectionStatus::EmptyTextPattern:
        return WindowsSelectionFallbackPolicy::UiaProbeOutcome::EmptyTextPattern;
    case FocusedSelectionStatus::NoTextPattern:
        return WindowsSelectionFallbackPolicy::UiaProbeOutcome::NoTextPattern;
    case FocusedSelectionStatus::TransientFailure:
        return WindowsSelectionFallbackPolicy::UiaProbeOutcome::TransientFailure;
    case FocusedSelectionStatus::BlockedOrPassword:
    case FocusedSelectionStatus::PermissionRequired:
        return WindowsSelectionFallbackPolicy::UiaProbeOutcome::BlockedOrPassword;
    }
    return WindowsSelectionFallbackPolicy::UiaProbeOutcome::EmptyTextPattern;
}

const char* chordName(WindowsSelectionFallbackPolicy::CopyFallbackChord chord)
{
    switch (chord) {
    case WindowsSelectionFallbackPolicy::CopyFallbackChord::CtrlInsert:
        return "ctrl+insert";
    case WindowsSelectionFallbackPolicy::CopyFallbackChord::CtrlC:
        return "ctrl+c";
    case WindowsSelectionFallbackPolicy::CopyFallbackChord::None:
        return "none";
    }
    return "none";
}

bool isKeyDown(int vk)
{
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

bool areAnyModifiersPressed()
{
    return isKeyDown(VK_LCONTROL) || isKeyDown(VK_RCONTROL)
        || isKeyDown(VK_LSHIFT) || isKeyDown(VK_RSHIFT)
        || isKeyDown(VK_LMENU) || isKeyDown(VK_RMENU)
        || isKeyDown(VK_LWIN) || isKeyDown(VK_RWIN);
}

INPUT makeKeyInput(const WindowsSelectionFallbackPolicy::KeyStroke& stroke)
{
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = stroke.vk;
    input.ki.wScan = static_cast<WORD>(MapVirtualKeyW(stroke.vk, MAPVK_VK_TO_VSC));
    input.ki.dwFlags = stroke.keyUp ? KEYEVENTF_KEYUP : 0;
    if (stroke.extended) {
        input.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    }
    return input;
}

bool sendCopyChord(WindowsSelectionFallbackPolicy::CopyFallbackChord chord)
{
    QVector<std::uint16_t> pressedNonCtrl;
    pressedNonCtrl.reserve(6);
    for (const std::uint16_t vk : {static_cast<std::uint16_t>(VK_LSHIFT),
                                   static_cast<std::uint16_t>(VK_RSHIFT),
                                   static_cast<std::uint16_t>(VK_LMENU),
                                   static_cast<std::uint16_t>(VK_RMENU),
                                   static_cast<std::uint16_t>(VK_LWIN),
                                   static_cast<std::uint16_t>(VK_RWIN)}) {
        if (isKeyDown(vk)) {
            pressedNonCtrl.push_back(vk);
        }
    }
    const auto sequence = WindowsSelectionFallbackPolicy::buildCopyChordSequence(pressedNonCtrl, chord);
    if (sequence.isEmpty()) {
        return false;
    }
    QVector<INPUT> inputs;
    inputs.reserve(sequence.size());
    for (const auto& stroke : sequence) {
        inputs.push_back(makeKeyInput(stroke));
    }
    const UINT sent = SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    return sent == static_cast<UINT>(inputs.size());
}
#endif
} // namespace

#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
struct SelectionTextProvider::WindowsCopyState {
    enum class Phase {
        WaitingForModifiers,
        WaitingForClipboard
    };

    quint64 request = 0;
    QString fallbackError;
    QString targetClass;
    HWND targetWindow = nullptr;
    WindowsSelectionFallbackPolicy::CopyFallbackChord chord = WindowsSelectionFallbackPolicy::CopyFallbackChord::CtrlC;
    Phase phase = Phase::WaitingForModifiers;
    DWORD seqBefore = 0;
    WindowsClipboardBackup backup;
    QElapsedTimer waitTimer;
};
#endif

SelectionTextProvider::SelectionTextProvider(QObject* parent)
    : QObject(parent)
{
#ifdef TRANSAI_HAS_NATIVE_SELECTION
    m_nativeDeadline.setSingleShot(true);
    m_nativeDeadline.setInterval(3000);
    connect(&m_nativeDeadline, &QTimer::timeout, this, [this] {
        // The native call may still be blocked. Invalidate it and drop the
        // queued read without releasing its worker slot or translating later.
        cancelRequest();
        emit selectedTextFailed(QStringLiteral("The focused application did not respond. Try screenshot translation instead."));
    });
#endif
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
    m_winCopyTimer.setInterval(kCopyPollIntervalMs);
    connect(&m_winCopyTimer, &QTimer::timeout, this, &SelectionTextProvider::pollWindowsCopyFallback);
    m_nativeRetryTimer.setSingleShot(true);
    connect(&m_nativeRetryTimer, &QTimer::timeout, this, [this] {
        if (m_activeRetryRequest != m_request || !m_activeTargetWindow) {
            return;
        }
        if (reinterpret_cast<quintptr>(GetForegroundWindow()) != m_activeTargetWindow) {
            m_nativeDeadline.stop();
            finishRequest(m_request, {}, m_activeFallbackError);
            return;
        }
        requestNativeSelectedText();
    });
#endif
}

SelectionTextProvider::~SelectionTextProvider()
{
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
    cancelWindowsCopyFallback(true);
    if (m_clipboardOwnerWindow) {
        DestroyWindow(reinterpret_cast<HWND>(m_clipboardOwnerWindow));
        m_clipboardOwnerWindow = 0;
    }
#endif
}

void SelectionTextProvider::warmUp()
{
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
    if (m_warmUpStarted) {
        return;
    }
    m_warmUpStarted = true;
    // Free function with no captured state: safe even if this object is
    // destroyed before the worker finishes.
    (void)QtConcurrent::run(warmUpFocusedSelection);
#endif
}

void SelectionTextProvider::requestSelectedText()
{
    cancelRequest();
#ifdef TRANSAI_TEST_NATIVE_SELECTION
    // The guiless test links its own readFocusedSelection(), not a native backend.
    const QString platform = QStringLiteral("windows");
#else
    const QString platform = QGuiApplication::platformName();
#endif
    if (platform.contains("wayland", Qt::CaseInsensitive)) {
        requestWaylandSelectedText();
        return;
    }
    if (platform == "xcb") {
        readPrimarySelection({}, false);
        return;
    }
#ifdef TRANSAI_HAS_NATIVE_SELECTION
    if (platform == "windows" || platform == "cocoa") {
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
        HWND fg = GetForegroundWindow();
        m_activeTargetWindow = reinterpret_cast<quintptr>(fg);
        m_activeTargetClass = windowClassName(fg);
        m_activeTargetWasCold = isTargetCold(m_activeTargetWindow);
        m_activeUiaAttempts = 0;
        m_activeFallbackError.clear();
        m_activeRetryRequest = m_request;
        m_requestElapsed.start();
#endif
        m_nativeDeadline.start(); // includes time spent waiting behind an earlier lookup
        requestNativeSelectedText();
        return;
    }
#endif
    emit selectedTextFailed(QStringLiteral("This platform does not expose selected text"));
}

#ifdef TRANSAI_HAS_NATIVE_SELECTION
void SelectionTextProvider::requestNativeSelectedText()
{
    if (m_nativeLookupInFlight) {
        m_nativeLookupPending = true;
        return;
    }

    // UIA and AX can block on the focused app. Keep the slot occupied until
    // completion, even if cancelRequest() invalidates its result meanwhile.
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
    const quintptr targetWindow = m_activeTargetWindow
        ? m_activeTargetWindow
        : reinterpret_cast<quintptr>(GetForegroundWindow());
#endif
    m_nativeLookupInFlight = true;
    auto* watcher = new QFutureWatcher<FocusedSelection>(this);
    connect(watcher, &QFutureWatcher<FocusedSelection>::finished, this,
            [this, watcher, request = m_request
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
             , targetWindow
#endif
            ] {
        watcher->deleteLater();
        m_nativeLookupInFlight = false;
        if (m_nativeLookupPending) {
            m_nativeLookupPending = false;
            requestNativeSelectedText(); // fresh read for the latest request
        } else if (request == m_request) {
            const auto selection = watcher->result();
            if (selection.permissionRequired) {
                m_nativeDeadline.stop();
                emit selectedTextFailed(selection.error, true);
                return;
            }
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
            using namespace WindowsSelectionFallbackPolicy;
            const UiaProbeOutcome outcome = classifyFocusedSelection(selection);
            ++m_activeUiaAttempts;
            HWND targetHwnd = reinterpret_cast<HWND>(targetWindow);

            if (outcome == UiaProbeOutcome::Selected) {
                m_nativeDeadline.stop();
                markTargetWarm(targetWindow);
                qDebug().noquote() << QStringLiteral("Selection lookup: class=%1 route=%2 elapsed=%3ms")
                                          .arg(m_activeTargetClass,
                                               m_activeUiaAttempts > 1
                                                   ? QStringLiteral("uia-retry(%1)").arg(m_activeUiaAttempts)
                                                   : QStringLiteral("uia"))
                                          .arg(m_requestElapsed.elapsed());
                finishRequest(request, selection.text, {});
                return;
            }

            if (outcome == UiaProbeOutcome::BlockedOrPassword) {
                m_nativeDeadline.stop();
                markTargetWarm(targetWindow);
                qDebug().noquote() << QStringLiteral("Selection lookup: class=%1 route=blocked-or-password elapsed=%2ms")
                                          .arg(m_activeTargetClass)
                                          .arg(m_requestElapsed.elapsed());
                finishRequest(request, {}, selection.error);
                return;
            }

            // Detect Windows UIPI elevation mismatch immediately on first miss
            // so we avoid pointless retries/SendInput and surface a clear hint.
            if (m_activeUiaAttempts == 1 && isTargetElevatedMismatch(targetHwnd)) {
                m_nativeDeadline.stop();
                qDebug().noquote() << QStringLiteral("Selection lookup: class=%1 route=uipi-elevated elapsed=%2ms")
                                          .arg(m_activeTargetClass)
                                          .arg(m_requestElapsed.elapsed());
                emit selectedTextFailed(
                    QStringLiteral("The active application runs as Administrator. Run TransAI as Administrator or use screenshot translation instead."),
                    true);
                return;
            }

            const int retryMs = uiaRetryDelayMs(outcome, m_activeTargetWasCold, m_activeTargetClass, m_activeUiaAttempts);
            if (retryMs > 0 && targetHwnd && GetForegroundWindow() == targetHwnd) {
                m_activeFallbackError = selection.error;
                m_activeRetryRequest = request;
                m_nativeRetryTimer.start(retryMs);
                return;
            }

            m_nativeDeadline.stop();
            if (outcome == UiaProbeOutcome::EmptyTextPattern || outcome == UiaProbeOutcome::NoTextPattern) {
                markTargetWarm(targetWindow);
            }

            const CopyFallbackChord chord = shouldFallbackToCopyAfterUia(outcome, m_activeTargetClass);
            if (chord != CopyFallbackChord::None) {
                startWindowsCopyFallback(request, selection.error, targetWindow, static_cast<int>(chord));
                return;
            }

            qDebug().noquote() << QStringLiteral("Selection lookup: class=%1 route=%2 attempts=%3 elapsed=%4ms")
                                      .arg(m_activeTargetClass,
                                           outcome == UiaProbeOutcome::TransientFailure ? QStringLiteral("uia-transient-empty")
                                                                                        : QStringLiteral("uia-empty"))
                                      .arg(m_activeUiaAttempts)
                                      .arg(m_requestElapsed.elapsed());
            finishRequest(request, {}, selection.error);
            return;
#else
            m_nativeDeadline.stop();
            finishRequest(request, selection.text, selection.error);
#endif
        }
    });
    watcher->setFuture(QtConcurrent::run(readFocusedSelection));
}
#endif

#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
bool SelectionTextProvider::isTargetCold(quintptr targetWindow) const
{
    return targetWindow != 0 && !m_warmUiaTargets.contains(targetWindow);
}

void SelectionTextProvider::markTargetWarm(quintptr targetWindow)
{
    if (!targetWindow || m_warmUiaTargets.contains(targetWindow)) {
        return;
    }
    if (m_warmUiaTargets.size() >= kMaxWarmUiaTargets) {
        m_warmUiaTargets.removeFirst();
    }
    m_warmUiaTargets.push_back(targetWindow);
}

quintptr SelectionTextProvider::ensureClipboardOwnerWindow()
{
    if (!m_clipboardOwnerWindow) {
        HWND owner = CreateWindowExW(
            0, L"STATIC", nullptr, 0, 0, 0, 0, 0,
            HWND_MESSAGE, nullptr, GetModuleHandleW(nullptr), nullptr);
        m_clipboardOwnerWindow = reinterpret_cast<quintptr>(owner);
    }
    return m_clipboardOwnerWindow;
}

void SelectionTextProvider::startWindowsCopyFallback(quint64 request, const QString& fallbackError,
                                                     quintptr targetWindow, int copyChord)
{
    cancelWindowsCopyFallback(false);
    const auto chord = static_cast<WindowsSelectionFallbackPolicy::CopyFallbackChord>(copyChord);
    HWND hwnd = reinterpret_cast<HWND>(targetWindow);
    if (!hwnd || chord == WindowsSelectionFallbackPolicy::CopyFallbackChord::None
        || GetForegroundWindow() != hwnd || isCurrentProcessWindow(hwnd) || !ensureClipboardOwnerWindow()) {
        finishRequest(request, {}, fallbackError);
        return;
    }
    auto* state = new WindowsCopyState;
    state->request = request;
    state->fallbackError = fallbackError;
    state->targetClass = m_activeTargetClass;
    state->targetWindow = hwnd;
    state->chord = chord;
    state->waitTimer.start();
    m_winCopyState = state;
    qDebug().noquote() << QStringLiteral("Falling back to guarded %1 selection copy (class=%2)")
                              .arg(QString::fromLatin1(chordName(chord)), state->targetClass);
    m_winCopyTimer.start();
    pollWindowsCopyFallback();
}

void SelectionTextProvider::pollWindowsCopyFallback()
{
    WindowsCopyState* state = m_winCopyState;
    if (!state) {
        m_winCopyTimer.stop();
        return;
    }
    if (state->request != m_request) {
        cancelWindowsCopyFallback(true);
        return;
    }

    if (state->phase == WindowsCopyState::Phase::WaitingForModifiers) {
        if (GetForegroundWindow() != state->targetWindow) {
            const quint64 request = state->request;
            const QString error = state->fallbackError;
            cancelWindowsCopyFallback(false);
            finishRequest(request, {}, error);
            return;
        }
        const qint64 elapsed = state->waitTimer.elapsed();
        if (areAnyModifiersPressed() && elapsed < kModifierReleaseTimeoutMs) {
            return;
        }
        if (!snapshotClipboard(&state->backup)) {
            if (elapsed < kSnapshotRetryTimeoutMs) {
                return;
            }
            const quint64 request = state->request;
            const QString error = state->fallbackError;
            cancelWindowsCopyFallback(false);
            finishRequest(request, {}, error);
            return;
        }
        if (!state->backup.canRestore) {
            qDebug() << "Skipping copy fallback because existing clipboard data cannot be safely restored";
            const quint64 request = state->request;
            const QString error = state->fallbackError;
            cancelWindowsCopyFallback(false);
            finishRequest(request, {}, error);
            return;
        }
        if (GetForegroundWindow() != state->targetWindow) {
            const quint64 request = state->request;
            const QString error = state->fallbackError;
            cancelWindowsCopyFallback(false);
            finishRequest(request, {}, error);
            return;
        }
        state->seqBefore = GetClipboardSequenceNumber();
        if (!sendCopyChord(state->chord)) {
            const quint64 request = state->request;
            const QString error = state->fallbackError;
            cancelWindowsCopyFallback(false);
            finishRequest(request, {}, error);
            return;
        }
        state->phase = WindowsCopyState::Phase::WaitingForClipboard;
        state->waitTimer.restart();
        return;
    }

    if (GetClipboardSequenceNumber() != state->seqBefore) {
        QString copiedText;
        HWND owner = reinterpret_cast<HWND>(ensureClipboardOwnerWindow());
        if (!readUnicodeTextAndRestoreClipboard(owner, state->backup, &copiedText)) {
            if (state->waitTimer.elapsed() < kClipboardUnlockTimeoutMs) {
                return;
            }
            const quint64 request = state->request;
            const QString error = state->fallbackError;
            cancelWindowsCopyFallback(false);
            finishRequest(request, {}, error);
            return;
        }
        const quint64 request = state->request;
        const QString cls = state->targetClass;
        const char* route = chordName(state->chord);
        cancelWindowsCopyFallback(false);
        qDebug().noquote() << QStringLiteral("Selection lookup: class=%1 route=%2 elapsed=%3ms")
                                  .arg(cls, QString::fromLatin1(route))
                                  .arg(m_requestElapsed.elapsed());
        finishRequest(request, copiedText, QStringLiteral("No selected text found"));
        return;
    }

    if (state->waitTimer.elapsed() >= kClipboardWaitTimeoutMs) {
        const quint64 request = state->request;
        const QString cls = state->targetClass;
        const char* route = chordName(state->chord);
        cancelWindowsCopyFallback(false);
        qDebug().noquote() << QStringLiteral("Selection lookup: class=%1 route=%2-empty elapsed=%3ms")
                                  .arg(cls, QString::fromLatin1(route))
                                  .arg(m_requestElapsed.elapsed());
        finishRequest(request, {}, QStringLiteral("No selected text found"));
    }
}

void SelectionTextProvider::cancelWindowsCopyFallback(bool restoreIfChanged)
{
    m_winCopyTimer.stop();
    WindowsCopyState* state = m_winCopyState;
    m_winCopyState = nullptr;
    if (!state) {
        return;
    }
    if (restoreIfChanged && state->phase == WindowsCopyState::Phase::WaitingForClipboard
        && GetClipboardSequenceNumber() != state->seqBefore) {
        restoreClipboard(reinterpret_cast<HWND>(m_clipboardOwnerWindow), state->backup);
    }
    delete state;
}
#endif

void SelectionTextProvider::cancelRequest()
{
    ++m_request;
#ifdef TRANSAI_HAS_NATIVE_SELECTION
    m_nativeDeadline.stop();
    m_nativeLookupPending = false;
#endif
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
    m_nativeRetryTimer.stop();
    m_activeRetryRequest = 0;
    m_activeTargetWindow = 0;
    m_activeTargetClass.clear();
    m_activeFallbackError.clear();
    m_activeUiaAttempts = 0;
    m_activeTargetWasCold = false;
    cancelWindowsCopyFallback(true);
#endif
    if (m_waylandSelectionProcess) {
        disconnect(m_waylandSelectionProcess, nullptr, this, nullptr);
        m_waylandSelectionProcess->kill();
        m_waylandSelectionProcess->deleteLater();
        m_waylandSelectionProcess = nullptr;
    }
}

void SelectionTextProvider::requestWaylandSelectedText()
{
    const QString wlPaste = QStandardPaths::findExecutable("wl-paste");
    if (wlPaste.isEmpty()) {
        readPrimarySelection(waylandFailureReason(QStringLiteral("wl-paste is not installed")), true);
        return;
    }

    QProcess* process = new QProcess(this);
    m_waylandSelectionProcess = process;
    process->setProgram(wlPaste);
    process->setArguments({"--primary", "--no-newline"});

    connect(process, &QProcess::finished, this,
        [this, process](int exitCode, QProcess::ExitStatus exitStatus) {
            if (m_waylandSelectionProcess != process) {
                return;
            }
            m_waylandSelectionProcess = nullptr;

            const QString selectedText = QString::fromUtf8(process->readAllStandardOutput()).trimmed();
            const QString errorDetail = QString::fromUtf8(process->readAllStandardError()).trimmed();
            process->deleteLater();

            if (exitStatus == QProcess::NormalExit && exitCode == 0 && !selectedText.isEmpty()) {
                emit selectedTextReady(selectedText);
                return;
            }
            emit selectedTextFailed(waylandFailureReason(errorDetail));
        });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart || m_waylandSelectionProcess != process) {
            return;
        }
        m_waylandSelectionProcess = nullptr;
        const QString detail = process->errorString();
        process->deleteLater();
        readPrimarySelection(waylandFailureReason(detail), true);
    });

    process->start();
    QTimer::singleShot(1200, process, [this, process]() {
        if (m_waylandSelectionProcess != process) {
            return;
        }
        m_waylandSelectionProcess = nullptr;
        disconnect(process, nullptr, this, nullptr);
        process->kill();
        process->deleteLater();
        emit selectedTextFailed(waylandFailureReason(QStringLiteral("primary selection request timed out")));
    });
}

void SelectionTextProvider::readPrimarySelection(const QString& unavailableReason, bool trim)
{
    const quint64 request = m_request;
    const QClipboard* clipboard = QGuiApplication::clipboard();
    // Selection is X11 PRIMARY (or its Wayland equivalent), never CLIPBOARD.
    QString text;
    if (clipboard && clipboard->supportsSelection()) {
        text = clipboard->text(QClipboard::Selection);
    }
    finishRequest(request, trim ? text.trimmed() : text, unavailableReason);
}

void SelectionTextProvider::finishRequest(quint64 request, const QString& text, const QString& unavailableReason)
{
    if (request != m_request) {
        return;
    }
    if (QStringView(text).trimmed().isEmpty()) {
        emit selectedTextFailed(unavailableReason.isEmpty() ? QStringLiteral("No selected text found") : unavailableReason);
    } else {
        emit selectedTextReady(text);
    }
}
