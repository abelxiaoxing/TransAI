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

bool applyNativeGlassStyle(QWindow *window, bool *nativeBorderOut = nullptr)
{
    if (!window || !window->isVisible()) return false;
    bool glass = false;
#if defined(Q_OS_WIN)
    if (QGuiApplication::platformName() != QLatin1String("windows")) {
        return false;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return false;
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

    if (nativeBorderOut) {
        *nativeBorderOut = SUCCEEDED(rounded) && SUCCEEDED(bordered);
    }
#elif defined(Q_OS_MACOS)
    if (QGuiApplication::platformName() == QLatin1String("cocoa")) glass = installMacBackdrop(window);
#elif defined(Q_OS_LINUX)
    // KWin advertises this effect as a root property. Do not make the
    // surface translucent on an X server without a supporting compositor.
    if (QGuiApplication::platformName() == QLatin1String("xcb")) {
        if (auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
            if (Display *display = x11->display()) {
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
        }
    }
#endif
    return glass;
}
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

bool WindowDismissHelper::floatingWindowPositioningSupported() const
{
    return !QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
}

QRect WindowDismissHelper::computePreviewWindowGeometry(const QRect &hostGeometry,
                                                        const QSize &imageDipSize,
                                                        const QRect &availableArea,
                                                        int chromePadding) const
{
    if (availableArea.isEmpty()) {
        return QRect();
    }

    constexpr int kGap = 10;
    constexpr int kMargin = 12;
    constexpr int kMinWinW = 180;
    constexpr int kMinWinH = 120;
    constexpr int kMinImageW = 64;
    constexpr int kMinImageH = 48;

    const int pad = qMax(0, chromePadding);
    const int areaLeft = availableArea.x();
    const int areaTop = availableArea.y();
    const int areaRight = areaLeft + availableArea.width();
    const int areaBottom = areaTop + availableArea.height();

    const int usableW = qMax(1, availableArea.width() - 2 * kMargin);
    const int usableH = qMax(1, availableArea.height() - 2 * kMargin);
    const int minW = qMin(kMinWinW, usableW);
    const int minH = qMin(kMinWinH, usableH);
    const int maxWinW = qMin(usableW, qMax(minW, qMin(820, int(availableArea.width() * 0.65))));
    const int maxWinH = qMin(usableH, qMax(minH, qMin(600, int(availableArea.height() * 0.68))));

    const qreal natW = qMax(1, imageDipSize.width());
    const qreal natH = qMax(1, imageDipSize.height());

    struct FitResult {
        bool valid = false;
        int winW = 0;
        int winH = 0;
        qint64 imageArea = 0;
    };

    const auto fitToBox = [&](int boxW, int boxH) -> FitResult {
        const int availImgW = boxW - 2 * pad;
        const int availImgH = boxH - 2 * pad;
        if (boxW < minW || boxH < minH || availImgW < kMinImageW || availImgH < kMinImageH) {
            return {};
        }
        const qreal scale = qMin(1.0, qMin(qreal(availImgW) / natW, qreal(availImgH) / natH));
        const int imgW = qMax(1, qRound(natW * scale));
        const int imgH = qMax(1, qRound(natH * scale));
        FitResult out;
        out.valid = true;
        out.winW = qMin(boxW, qMax(minW, imgW + 2 * pad));
        out.winH = qMin(boxH, qMax(minH, imgH + 2 * pad));
        out.imageArea = qint64(imgW) * qint64(imgH);
        return out;
    };

    const FitResult ideal = fitToBox(maxWinW, maxWinH);
    const auto clampedCenter = [&]() -> QRect {
        const int winW = ideal.valid ? ideal.winW : qMin(maxWinW, usableW);
        const int winH = ideal.valid ? ideal.winH : qMin(maxWinH, usableH);
        const int x = areaLeft + qMax(0, (availableArea.width() - winW) / 2);
        const int y = areaTop + qMax(0, (availableArea.height() - winH) / 2);
        return QRect(x, y, winW, winH);
    };

    if (hostGeometry.isEmpty()) {
        return clampedCenter();
    }

    const int hostLeft = hostGeometry.x();
    const int hostTop = hostGeometry.y();
    const int hostRight = hostLeft + hostGeometry.width();
    const int hostBottom = hostTop + hostGeometry.height();

    struct Candidate {
        QRect rect;
        qint64 imageArea = 0;
        bool valid = false;
    };

    const auto clampX = [&](int x, int winW) {
        return qBound(areaLeft + kMargin, x, qMax(areaLeft + kMargin, areaRight - kMargin - winW));
    };
    const auto clampY = [&](int y, int winH) {
        return qBound(areaTop + kMargin, y, qMax(areaTop + kMargin, areaBottom - kMargin - winH));
    };

    // Priority tie-break order: Right -> Left -> Below -> Above.
    // Right sits immediately beside the toolbar thumbnail for side-by-side reading.
    Candidate candidates[4];
    {
        // Right
        const int boxW = qMin(maxWinW, (areaRight - kMargin) - (hostRight + kGap));
        const FitResult f = fitToBox(boxW, maxWinH);
        if (f.valid) {
            candidates[0] = { QRect(hostRight + kGap, clampY(hostTop, f.winH), f.winW, f.winH), f.imageArea, true };
        }
    }
    {
        // Left
        const int boxW = qMin(maxWinW, (hostLeft - kGap) - (areaLeft + kMargin));
        const FitResult f = fitToBox(boxW, maxWinH);
        if (f.valid) {
            candidates[1] = { QRect(hostLeft - kGap - f.winW, clampY(hostTop, f.winH), f.winW, f.winH), f.imageArea, true };
        }
    }
    {
        // Below
        const int boxH = qMin(maxWinH, (areaBottom - kMargin) - (hostBottom + kGap));
        const FitResult f = fitToBox(maxWinW, boxH);
        if (f.valid) {
            const int centeredX = hostLeft + (hostGeometry.width() - f.winW) / 2;
            candidates[2] = { QRect(clampX(centeredX, f.winW), hostBottom + kGap, f.winW, f.winH), f.imageArea, true };
        }
    }
    {
        // Above
        const int boxH = qMin(maxWinH, (hostTop - kGap) - (areaTop + kMargin));
        const FitResult f = fitToBox(maxWinW, boxH);
        if (f.valid) {
            const int centeredX = hostLeft + (hostGeometry.width() - f.winW) / 2;
            candidates[3] = { QRect(clampX(centeredX, f.winW), hostTop - kGap - f.winH, f.winW, f.winH), f.imageArea, true };
        }
    }

    qint64 bestArea = 0;
    for (const Candidate &c : candidates) {
        if (c.valid && c.imageArea > bestArea) {
            bestArea = c.imageArea;
        }
    }

    const bool hasGoodUnoccludedSide = bestArea > 0
        && (!ideal.valid || bestArea * 100 >= ideal.imageArea * 35 || bestArea >= qint64(240) * 160);
    if (!hasGoodUnoccludedSide) {
        return clampedCenter();
    }

    // Prefer the highest-priority side within 85% of the largest fitted area.
    for (const Candidate &c : candidates) {
        if (c.valid && c.imageArea * 100 >= bestArea * 85) {
            return c.rect;
        }
    }
    return clampedCenter();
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
    bool nativeBorder = m_usesNativeBorder;
    const bool glass = applyNativeGlassStyle(window, &nativeBorder);
    if (m_usesNativeBorder != nativeBorder) {
        m_usesNativeBorder = nativeBorder;
        emit usesNativeBorderChanged();
    }
    if (m_nativeGlass != glass) {
        m_nativeGlass = glass;
        emit nativeGlassChanged();
    }
}

bool WindowDismissHelper::applyGlassWindowStyle(QWindow *window) const
{
    return applyNativeGlassStyle(window);
}

void WindowDismissHelper::applyAuxiliaryWindowStyle(QWindow *window) const
{
    if (!window || !window->isVisible()) return;
#if defined(Q_OS_WIN)
    if (QGuiApplication::platformName() != QLatin1String("windows")) {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd) {
        return;
    }
    constexpr DWORD kDwmwaUseImmersiveDarkMode = 20;
    constexpr DWORD kDwmwaWindowCornerPreference = 33;
    constexpr DWORD kDwmwaBorderColor = 34;
    constexpr DWORD kDwmwcpRound = 2;

    const BOOL darkMode = TRUE;
    DwmSetWindowAttribute(hwnd, kDwmwaUseImmersiveDarkMode, &darkMode, sizeof(darkMode));
    const DWORD cornerPref = kDwmwcpRound;
    DwmSetWindowAttribute(hwnd, kDwmwaWindowCornerPreference, &cornerPref, sizeof(cornerPref));
    const COLORREF borderColor = RGB(0x48, 0x59, 0x70);
    DwmSetWindowAttribute(hwnd, kDwmwaBorderColor, &borderColor, sizeof(borderColor));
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

void WindowDismissHelper::restoreWindowPosition(QWindow *window, int x, int y) const
{
    if (!window || !followCursorSupported()) {
        return;
    }
    const QSize size = window->size().isValid() && !window->size().isEmpty()
        ? window->size()
        : window->frameGeometry().size();
    const QPoint center(x + size.width() / 2, y + size.height() / 2);
    QScreen *screen = QGuiApplication::screenAt(center);
    if (!screen) {
        screen = QGuiApplication::screenAt(QPoint(x, y));
    }
    if (!screen) {
        screen = window->screen() ? window->screen() : QGuiApplication::primaryScreen();
    }
    if (!screen) {
        return;
    }
    if (window->screen() != screen) {
        window->setScreen(screen);
    }
    const QRect area = screen->availableGeometry();
    if (area.isEmpty()) {
        window->setPosition(x, y);
        return;
    }
    const int clampedX = qBound(area.x(), x, area.x() + qMax(0, area.width() - qMax(1, size.width())));
    const int clampedY = qBound(area.y(), y, area.y() + qMax(0, area.height() - qMax(1, size.height())));
    window->setPosition(clampedX, clampedY);
}

void WindowDismissHelper::trackWindow(QWindow *window)
{
    if (window) {
        m_mainWindow = window;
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

void WindowDismissHelper::trackAuxiliaryWindow(QWindow *window)
{
    if (!window) {
        return;
    }
    window->removeEventFilter(this);
    window->installEventFilter(this);
    if (window->isVisible()) {
        applyAuxiliaryWindowStyle(window);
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
            if (window == m_mainWindow) {
                applyFramelessWindowStyle(window);
            } else {
                applyAuxiliaryWindowStyle(window);
            }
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
