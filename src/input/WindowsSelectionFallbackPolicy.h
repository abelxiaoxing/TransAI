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
constexpr std::uint16_t kVkLShift = 0xA0;
constexpr std::uint16_t kVkRShift = 0xA1;
constexpr std::uint16_t kVkLControl = 0xA2;
constexpr std::uint16_t kVkLMenu = 0xA4;
constexpr std::uint16_t kVkRMenu = 0xA5;
constexpr std::uint16_t kVkLWin = 0x5B;
constexpr std::uint16_t kVkRWin = 0x5C;
constexpr std::uint16_t kVkKeyC = 'C';

struct KeyStroke {
    std::uint16_t vk = 0;
    bool keyUp = false;
    bool extended = false;

    bool operator==(const KeyStroke& other) const
    {
        return vk == other.vk && keyUp == other.keyUp && extended == other.extended;
    }
};

// Avoid sending synthetic Ctrl+C to terminal emulators where Ctrl+C is SIGINT
// and would abort whatever command the user is running.
inline bool isBlockedCopyFallbackWindowClass(QStringView className)
{
    static constexpr QStringView kBlockedClasses[] = {
        u"ConsoleWindowClass",
        u"CASCADIA_HOSTING_WINDOW_CLASS",
        u"mintty",
        u"PuTTY",
        u"VirtualConsoleClass",
    };
    for (const QStringView blocked : kBlockedClasses) {
        if (className.compare(blocked, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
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

// Build an atomic Ctrl+C input sequence.
// 1. Always press LCtrl first so it cannot race with a physical Ctrl release
//    (which would type a bare 'c' over the user's selection) and so any
//    subsequent Alt/Win key-up does not activate a menu bar or the Start Menu.
// 2. Release any non-Ctrl hotkey modifiers still held past the wait window so
//    the target app receives plain Ctrl+C instead of e.g. Ctrl+Alt+C.
// 3. Tap 'C', then release LCtrl so synthetic state always stays balanced.
inline QVector<KeyStroke> buildCopyChordSequence(const QVector<std::uint16_t>& pressedNonCtrlModifiers)
{
    QVector<KeyStroke> strokes;
    strokes.reserve(pressedNonCtrlModifiers.size() + 4);
    strokes.push_back({kVkLControl, false, false});
    for (const std::uint16_t vk : pressedNonCtrlModifiers) {
        if (vk == kVkLShift || vk == kVkRShift || vk == kVkLMenu
            || vk == kVkRMenu || vk == kVkLWin || vk == kVkRWin) {
            strokes.push_back({vk, true, isExtendedVirtualKey(vk)});
        }
    }
    strokes.push_back({kVkKeyC, false, false});
    strokes.push_back({kVkKeyC, true, false});
    strokes.push_back({kVkLControl, true, false});
    return strokes;
}

} // namespace WindowsSelectionFallbackPolicy

#endif // WINDOWS_SELECTION_FALLBACK_POLICY_H
