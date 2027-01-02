#ifndef WINDOWS_SELECTION_FALLBACK_POLICY_H
#define WINDOWS_SELECTION_FALLBACK_POLICY_H

#include <QStringView>
#include <QVector>

#include <cstdint>

namespace WindowsSelectionFallbackPolicy {

// Standard Win32 clipboard format identifiers (mirrors <winuser.h>) so this
// policy stays platform-neutral and unit-testable outside Windows.
constexpr unsigned int kCfText = 1u;
constexpr unsigned int kCfOemText = 7u;
constexpr unsigned int kCfDib = 8u;
constexpr unsigned int kCfUnicodeText = 13u;
constexpr unsigned int kCfHdrop = 15u;
constexpr unsigned int kCfLocale = 16u;
constexpr unsigned int kCfDibV5 = 17u;

// Standard Win32 virtual-key codes (mirrors <winuser.h>).
constexpr std::uint16_t kVkInsert = 0x2D;
constexpr std::uint16_t kVkLShift = 0xA0;
constexpr std::uint16_t kVkRShift = 0xA1;
constexpr std::uint16_t kVkLControl = 0xA2;
constexpr std::uint16_t kVkLMenu = 0xA4;
constexpr std::uint16_t kVkRMenu = 0xA5;
constexpr std::uint16_t kVkLWin = 0x5B;
constexpr std::uint16_t kVkRWin = 0x5C;
constexpr std::uint16_t kVkKeyC = 'C';

constexpr int kColdUiaFirstRetryDelayMs = 60;
constexpr int kColdUiaSecondRetryDelayMs = 120;

enum class CopyFallbackChord {
    None,
    CtrlC,
    CtrlInsert
};

enum class UiaProbeOutcome {
    Selected,
    EmptyTextPattern,
    NoTextPattern,
    TransientFailure,
    BlockedOrPassword
};

struct KeyStroke {
    std::uint16_t vk = 0;
    bool keyUp = false;
    bool extended = false;

    bool operator==(const KeyStroke& other) const
    {
        return vk == other.vk && keyUp == other.keyUp && extended == other.extended;
    }
};

// Terminals that natively bind Ctrl+Insert to copy-selection inside the
// emulator (before the PTY), so Ctrl+Insert never sends SIGINT or escape noise.
inline bool isCtrlInsertSafeTerminalClass(QStringView className)
{
    static constexpr QStringView kCtrlInsertTerminals[] = {
        u"ConsoleWindowClass",
        u"CASCADIA_HOSTING_WINDOW_CLASS",
        u"mintty",
        u"PuTTY",
        u"VirtualConsoleClass",
    };
    for (const QStringView terminal : kCtrlInsertTerminals) {
        if (className.compare(terminal, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

// Avoid sending synthetic Ctrl+C to terminal emulators where Ctrl+C is SIGINT
// and would abort whatever command the user is running.
inline bool isBlockedCopyFallbackWindowClass(QStringView className)
{
    if (isCtrlInsertSafeTerminalClass(className)) {
        return true;
    }
    static constexpr QStringView kStrictBlockedTerminals[] = {
        u"org.wezfurlong.wezterm",
    };
    for (const QStringView blocked : kStrictBlockedTerminals) {
        if (className.compare(blocked, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

// Choose the safest synthetic copy chord for a window class when UIA has no
// TextPattern: safe terminals get Ctrl+Insert (never SIGINT), unknown/strict
// terminals get None, and standard desktop apps get Ctrl+C.
inline CopyFallbackChord copyFallbackChordForWindowClass(QStringView className)
{
    if (isCtrlInsertSafeTerminalClass(className)) {
        return CopyFallbackChord::CtrlInsert;
    }
    if (isBlockedCopyFallbackWindowClass(className)) {
        return CopyFallbackChord::None;
    }
    return CopyFallbackChord::CtrlC;
}

// Windows known to initialize their UI Automation / Accessibility trees lazily
// on the first external query (Chromium/Electron, Firefox, Windows Terminal,
// conhost, UWP/WinUI frames).
inline bool isKnownLazyUiaWindowClass(QStringView className)
{
    static constexpr QStringView kLazyClasses[] = {
        u"Chrome_WidgetWin_1",
        u"Chrome_WidgetWin_0",
        u"MozillaWindowClass",
        u"CASCADIA_HOSTING_WINDOW_CLASS",
        u"ConsoleWindowClass",
        u"ApplicationFrameWindow",
    };
    for (const QStringView lazy : kLazyClasses) {
        if (className.compare(lazy, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

// Decide whether to schedule a short non-blocking UIA retry before settling.
// Returns the delay in milliseconds, or 0 when no further UIA retry is needed.
inline int uiaRetryDelayMs(UiaProbeOutcome outcome, bool isColdTarget,
                           QStringView windowClass, int completedAttempts)
{
    if (outcome == UiaProbeOutcome::Selected || outcome == UiaProbeOutcome::BlockedOrPassword) {
        return 0;
    }
    const int attempt = completedAttempts < 1 ? 1 : completedAttempts;
    const bool lazyClass = isKnownLazyUiaWindowClass(windowClass);

    if (isColdTarget) {
        // Non-lazy apps reporting NoTextPattern (e.g. JetBrains, Notepad++,
        // WeChat, mintty) do not expose UIA TextPattern at all; skip retrying
        // UIA and proceed immediately to the guarded copy fallback.
        if (outcome == UiaProbeOutcome::NoTextPattern && !lazyClass) {
            return 0;
        }
        if (attempt == 1) {
            return kColdUiaFirstRetryDelayMs;
        }
        if (attempt == 2) {
            return kColdUiaSecondRetryDelayMs;
        }
        return 0;
    }

    // Warm window: EmptyTextPattern means the user genuinely has no selection
    // (0 ms extra delay, and never falls back to Ctrl+C). Allow one short retry
    // only for transient UIA RPC blips or a newly opened tab/pane inside a
    // known lazy-UIA host window.
    if (outcome == UiaProbeOutcome::TransientFailure
        || (outcome == UiaProbeOutcome::NoTextPattern && lazyClass)) {
        return attempt == 1 ? kColdUiaFirstRetryDelayMs : 0;
    }
    return 0;
}

// Only fall back to a synthetic copy chord when UIA cleanly confirmed a
// non-password control exposes no TextPattern. Never fall back on an empty
// TextPattern (protects VS Code from copying the current line) or on
// password/unverified failures (fail closed).
inline CopyFallbackChord shouldFallbackToCopyAfterUia(UiaProbeOutcome outcome, QStringView windowClass)
{
    if (outcome != UiaProbeOutcome::NoTextPattern) {
        return CopyFallbackChord::None;
    }
    return copyFallbackChordForWindowClass(windowClass);
}

// Allowlist of registered clipboard formats that are safe, self-contained
// HGLOBAL byte blobs. Avoids triggering OLE delayed rendering (Embed Source,
// FileContents, etc.) or replaying process-private binary blobs.
inline bool isAllowedRegisteredClipboardFormatName(QStringView formatName)
{
    static constexpr QStringView kAllowedFormats[] = {
        u"HTML Format",
        u"Rich Text Format",
        u"PNG",
        u"image/png",
        u"image/jpeg",
        u"JFIF",
        u"GIF",
        u"UniformResourceLocatorW",
        u"UniformResourceLocator",
        u"CSV",
        u"Preferred DropEffect",
    };
    for (const QStringView allowed : kAllowedFormats) {
        if (formatName.compare(allowed, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

inline bool isDibClipboardFormat(unsigned int format)
{
    return format == kCfDib || format == kCfDibV5;
}

// Standard (predefined) Win32 clipboard formats that are safe to snapshot as
// raw HGLOBAL bytes. CF_DIB and CF_DIBV5 are deduplicated because Windows
// synthesizes one from the other, avoiding doubling large bitmap copies.
inline bool shouldSnapshotStandardClipboardFormat(unsigned int format, bool hasUnicodeText, bool hasSavedDib)
{
    switch (format) {
    case kCfUnicodeText:
    case kCfLocale:
    case kCfHdrop:
        return true;
    case kCfDib:
    case kCfDibV5:
        return !hasSavedDib;
    case kCfText:
    case kCfOemText:
        return !hasUnicodeText;
    default:
        return false;
    }
}

inline bool isExtendedVirtualKey(std::uint16_t vk)
{
    return vk == kVkRMenu || vk == kVkLWin || vk == kVkRWin;
}

// Build an atomic Ctrl+C or Ctrl+Insert input sequence.
// 1. Always press LCtrl first so it cannot race with a physical Ctrl release
//    (which would type a bare 'c' over the user's selection) and so any
//    subsequent Alt/Win key-up does not activate a menu bar or the Start Menu.
// 2. Release any non-Ctrl hotkey modifiers still held past the wait window so
//    the target app receives plain Ctrl+C / Ctrl+Insert instead of e.g. Ctrl+Alt+C.
// 3. Tap 'C' or extended Insert (navigation-cluster Insert, never Numpad 0),
//    then release LCtrl so synthetic state always stays balanced.
inline QVector<KeyStroke> buildCopyChordSequence(const QVector<std::uint16_t>& pressedNonCtrlModifiers,
                                                 CopyFallbackChord chord = CopyFallbackChord::CtrlC)
{
    if (chord == CopyFallbackChord::None) {
        return {};
    }
    const std::uint16_t triggerVk = (chord == CopyFallbackChord::CtrlInsert) ? kVkInsert : kVkKeyC;
    const bool triggerExtended = (chord == CopyFallbackChord::CtrlInsert);

    QVector<KeyStroke> strokes;
    strokes.reserve(pressedNonCtrlModifiers.size() + 4);
    strokes.push_back({kVkLControl, false, false});
    for (const std::uint16_t vk : pressedNonCtrlModifiers) {
        if (vk == kVkLShift || vk == kVkRShift || vk == kVkLMenu
            || vk == kVkRMenu || vk == kVkLWin || vk == kVkRWin) {
            strokes.push_back({vk, true, isExtendedVirtualKey(vk)});
        }
    }
    strokes.push_back({triggerVk, false, triggerExtended});
    strokes.push_back({triggerVk, true, triggerExtended});
    strokes.push_back({kVkLControl, true, false});
    return strokes;
}

} // namespace WindowsSelectionFallbackPolicy

#endif // WINDOWS_SELECTION_FALLBACK_POLICY_H
