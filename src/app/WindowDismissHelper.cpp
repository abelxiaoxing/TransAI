#include "WindowDismissHelper.h"

#include <QCursor>
#include <QDateTime>
#include <QEvent>
#include <QGuiApplication>
#include <QScreen>

#if defined(Q_OS_LINUX)
// <QGuiApplication> already pulls in qguiapplication_platform.h, which
// declares QNativeInterface::QX11Application.
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#elif defined(Q_OS_MACOS)
bool installMacBackdrop(QWindow *window);
#elif defined(Q_OS_WIN)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dwmapi.h>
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

bool WindowDismissHelper::followCursorSupported() const
{
    const QString platform = QGuiApplication::platformName();
    if (platform.startsWith(QLatin1String("wayland"))
        || platform == QLatin1String("offscreen")
        || platform == QLatin1String("minimal")
        || platform == QLatin1String("dummy")) {
        return false;
    }
    return true;
}

QPoint WindowDismissHelper::computeNearCursorPosition(const QPoint &cursorPos,
                                                      const QSize &windowSize,
                                                      const QRect &availableArea) const
{
    if (availableArea.isEmpty()) {
        return cursorPos;
    }
    constexpr int kOffsetX = 14;
    constexpr int kOffsetY = 18;
    const int w = qMax(1, windowSize.width());
    const int h = qMax(1, windowSize.height());

    int x = cursorPos.x() + kOffsetX;
    int y = cursorPos.y() + kOffsetY;
    // Flip above the cursor when opening below would clip past the bottom edge
    // and there is enough space above.
    if (y + h > availableArea.bottom() + 1 && cursorPos.y() - h - kOffsetY >= availableArea.top()) {
        y = cursorPos.y() - h - kOffsetY;
    }
    const int maxX = availableArea.x() + qMax(0, availableArea.width() - w);
    const int maxY = availableArea.y() + qMax(0, availableArea.height() - h);
    return QPoint(qBound(availableArea.x(), x, maxX), qBound(availableArea.y(), y, maxY));
}

void WindowDismissHelper::positionNearCursor(QWindow *window) const
{
    if (!window || !followCursorSupported()) {
        return;
    }
    const QPoint cursor = QCursor::pos();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    if (!screen) {
        screen = window->screen() ? window->screen() : QGuiApplication::primaryScreen();
    }
    if (!screen) {
        return;
    }
    const QRect area = screen->availableGeometry();
    if (area.isEmpty()) {
        return;
    }
    if (window->screen() != screen) {
        window->setScreen(screen);
    }
    const QSize size = window->frameGeometry().isValid() && !window->frameGeometry().size().isEmpty()
        ? window->frameGeometry().size()
        : window->size();
    window->setFramePosition(computeNearCursorPosition(cursor, size, area));
}

QRect WindowDismissHelper::availableGeometry(QWindow *window) const
{
    const auto *screen = window && window->screen() ? window->screen() : QGuiApplication::primaryScreen();
    return screen ? screen->availableGeometry() : QRect();
}

void WindowDismissHelper::setWindowGeometry(QWindow *window, const QRect &geometry) const
{
    if (!window || geometry.isEmpty()) return;
    if (QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
        window->resize(geometry.size());
    } else {
        window->setGeometry(geometry);
    }
}

void WindowDismissHelper::applyFramelessWindowStyle(QWindow *window)
{
    if (!window || !window->isVisible()) return;
    bool glass = false;
#if defined(Q_OS_WIN)
    if (QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    const auto setAttr = DwmSetWindowAttribute;

    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaWindowCornerPreference = 33;
    constexpr DWORD kDwmwaBorderColor = 34;
    constexpr DWORD kDwmwcpRound = 2;

    const BOOL darkMode = TRUE;
    setAttr(hwnd, kDwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode));

    const DWORD cornerPref = kDwmwcpRound;
    const HRESULT rounded = setAttr(hwnd, kDwmwaWindowCornerPreference, &cornerPref, sizeof(cornerPref));

    // Windows 11 22H2+: DWMWA_SYSTEMBACKDROP_TYPE / DWMSBT_TRANSIENTWINDOW.
    // Older builds reject the attribute; keep the QML canvas opaque there.
    constexpr DWORD acrylic = 3;
    const MARGINS fullClient = {-1, -1, -1, -1};
    glass = SUCCEEDED(setAttr(hwnd, 38, &acrylic, sizeof(acrylic)))
        && SUCCEEDED(DwmExtendFrameIntoClientArea(hwnd, &fullClient));
    const COLORREF borderColor = RGB(0x48, 0x59, 0x70);
    const HRESULT bordered = setAttr(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));

    const bool nativeBorder = SUCCEEDED(rounded) && SUCCEEDED(bordered);
    if (m_usesNativeBorder != nativeBorder) {
        m_usesNativeBorder = nativeBorder;
        emit usesNativeBorderChanged();
    }
#elif defined(Q_OS_MACOS)
    if (QGuiApplication::platformName() == QLatin1String("cocoa")) glass = installMacBackdrop(window);
#elif defined(Q_OS_LINUX)
    // KWin advertises this effect as a root property. Do not make the
    // surface translucent on an X server without a supporting compositor.
    if (auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
        Display *display = x11->display();
        const Atom blur = XInternAtom(display, "_KDE_NET_WM_BLUR_BEHIND_REGION", True);
        Atom type = None;
        int format = 0;
        unsigned long count = 0, after = 0;
        unsigned char *data = nullptr;
        if (blur != None && XGetWindowProperty(display, DefaultRootWindow(display), blur, 0, 0, False,
                AnyPropertyType, &type, &format, &count, &after, &data) == Success && type != None) {
            XChangeProperty(display, window->winId(), blur, XA_CARDINAL, 32, PropModeReplace, nullptr, 0);
            glass = true;
        }
        if (data) XFree(data);
    }
#endif
    if (m_nativeGlass != glass) {
        m_nativeGlass = glass;
        emit nativeGlassChanged();
    }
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
#ifdef Q_OS_WIN
        if (QGuiApplication::platformName() == QLatin1String("windows")) {
            m_trackedWindow = window;
            qApp->installNativeEventFilter(this);
        }
#endif
        if (window->isVisible()) {
            applyFramelessWindowStyle(window);
        }
    }
}

#ifdef Q_OS_WIN
// Qt's Windows plugin posts WM_SYSCOMMAND and releases the mouse grab
// before startSystemResize() returns. The QML press may already be canceled
// when the actual resize begins. Only track the main HWND's native size loop.
bool WindowDismissHelper::nativeEventFilter(const QByteArray& eventType, void* message, qintptr*)
{
    if (eventType != "windows_generic_MSG") return false;
    const auto* msg = static_cast<const MSG*>(message);
    if (msg->message != WM_SIZING && msg->message != WM_EXITSIZEMOVE) return false;
    if (!m_trackedWindow || !m_trackedWindow->handle()
        || reinterpret_cast<HWND>(m_trackedWindow->winId()) != msg->hwnd) return false;
    const bool resizing = msg->message == WM_SIZING;
    if (m_systemSizing != resizing) {
        m_systemSizing = resizing;
        emit systemSizingChanged();
    }
    return false;
}
#endif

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
