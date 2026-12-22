#include "WindowDismissHelper.h"

#include <QDateTime>
#include <QEvent>
#include <QGuiApplication>
#include <QScreen>

#if defined(Q_OS_LINUX)
// <QGuiApplication> already pulls in qguiapplication_platform.h, which
// declares QNativeInterface::QX11Application.
#include <X11/Xlib.h>
#elif defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {
// Deactivations arriving within this window of a pointer leave are caused by
// the mouse moving away (focus-follows-mouse), not by a click.
constexpr qint64 kPointerLeaveGraceMs = 300;
}

WindowDismissHelper::WindowDismissHelper(QObject *parent)
    : QObject(parent)
{
}

bool WindowDismissHelper::useTransparentRoundedWindow() const
{
    const QString platform = QGuiApplication::platformName();
    return platform.startsWith(QLatin1String("wayland")) || platform == QLatin1String("cocoa");
}

void WindowDismissHelper::applyFramelessWindowStyle(QWindow *window)
{
#if defined(Q_OS_WIN)
    if (!window || QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    // Avoid forcing eager native HWND creation while the window is hidden
    // (e.g. --background startup); QEvent::Show will apply the style on map.
    if (!window->isVisible() && !window->handle()) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    // Resolve dwmapi once so no extra link library is required and older
    // Windows 10 builds degrade cleanly when Win11 attributes are unsupported.
    using DwmSetWindowAttributeFn = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
    static const DwmSetWindowAttributeFn setAttr = []() -> DwmSetWindowAttributeFn {
        HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
        if (!dwm) {
            dwm = LoadLibraryW(L"dwmapi.dll");
        }
        return dwm ? reinterpret_cast<DwmSetWindowAttributeFn>(
            GetProcAddress(dwm, "DwmSetWindowAttribute")) : nullptr;
    }();
    if (!setAttr) {
        return;
    }

    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaWindowCornerPreference = 33;
    constexpr DWORD kDwmwaBorderColor = 34;
    constexpr DWORD kDwmwcpRound = 2;

    const BOOL darkMode = TRUE;
    setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode));

    const DWORD cornerPref = kDwmwcpRound;
    const HRESULT rounded = setAttr(hwnd, kDwmwaWindowCornerPreference, &cornerPref, sizeof(cornerPref));

    // Matches the graphite frame outline (#2B303B in COLORREF 0x00BBGGRR order).
    const COLORREF borderColor = RGB(0x2B, 0x30, 0x3B);
    const HRESULT bordered = setAttr(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));

    const bool nativeBorder = SUCCEEDED(rounded) && SUCCEEDED(bordered);
    if (m_usesNativeBorder != nativeBorder) {
        m_usesNativeBorder = nativeBorder;
        emit usesNativeBorderChanged();
    }
#else
    Q_UNUSED(window);
#endif
}

bool WindowDismissHelper::shouldHideOnDeactivate(qint64 msecsSincePointerLeave) const
{
    // Headless platforms (offscreen/minimal/dummy) never produce a real user
    // click, so a deactivation there must never hide the window. Checked on
    // every OS: the tests run offscreen on all three platforms.
    const QString platform = QGuiApplication::platformName();
    if (platform == QStringLiteral("offscreen") || platform == QStringLiteral("minimal")
        || platform == QStringLiteral("dummy")) {
        return false;
    }

#if defined(Q_OS_LINUX)
    if (platform == QStringLiteral("xcb")) {
        return leftButtonPressedX11();
    }
    if (platform.startsWith(QStringLiteral("wayland"))) {
        return msecsSincePointerLeave >= 0 && msecsSincePointerLeave > kPointerLeaveGraceMs;
    }
    // Any other platform (e.g. directfb): never auto-hide.
    return false;
#else
    // Windows/macOS deliver no reliable "which button" information, so any
    // deactivation counts as a click.
    Q_UNUSED(msecsSincePointerLeave);
    return true;
#endif
}

void WindowDismissHelper::ensureWindowVisible(QWindow *window) const
{
    if (!window || !window->screen()) {
        return;
    }
    // Wayland positions top-level windows in the compositor; the client does
    // not know its global position and must not try to clamp it.
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        return;
    }
    // Both rectangles are in virtual-desktop coordinates (DIPs). Preserve the
    // monitor origin and leave the title bar reachable for oversized windows.
    const QRect area = window->screen()->availableGeometry();
    const QRect frame = window->frameGeometry();
    if (area.isEmpty() || area.contains(frame)) {
        return;
    }
    const QPoint pos(qBound(area.x(), frame.x(), area.x() + qMax(0, area.width() - frame.width())),
                     qBound(area.y(), frame.y(), area.y() + qMax(0, area.height() - frame.height())));
    if (pos != frame.topLeft()) {
        window->setFramePosition(pos);
    }
}

void WindowDismissHelper::trackWindow(QWindow *window)
{
    if (window) {
        window->installEventFilter(this);
        if (window->isVisible()) {
            applyFramelessWindowStyle(window);
        }
    }
}

qint64 WindowDismissHelper::msecsSinceLastWindowPress() const
{
    if (m_lastWindowPressMs < 0) {
        return -1;
    }
    return QDateTime::currentMSecsSinceEpoch() - m_lastWindowPressMs;
}

bool WindowDismissHelper::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::TouchBegin:
    case QEvent::TabletPress:
        m_lastWindowPressMs = QDateTime::currentMSecsSinceEpoch();
        break;
    case QEvent::Show:
        if (auto *window = qobject_cast<QWindow *>(watched)) {
            applyFramelessWindowStyle(window);
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

#if defined(Q_OS_LINUX)
bool WindowDismissHelper::leftButtonPressedX11()
{
    auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) {
        // No X connection: fall back to treating deactivation as click-caused.
        return true;
    }
    Display *display = x11->display();
    Window root = 0, child = 0;
    int rootX = 0, rootY = 0, winX = 0, winY = 0;
    unsigned int mask = 0;
    if (!XQueryPointer(display, DefaultRootWindow(display), &root, &child,
                       &rootX, &rootY, &winX, &winY, &mask)) {
        return false;
    }
    return (mask & Button1Mask) != 0;
}
#endif
