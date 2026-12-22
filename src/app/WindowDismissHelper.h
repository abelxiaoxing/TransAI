#ifndef WINDOWDISMISSHELPER_H
#define WINDOWDISMISSHELPER_H

#include <QObject>
#include <QWindow>

// Decides whether a window deactivation should auto-hide the main window.
//
// The goal is "hide on left-click outside, never on a mere mouse move", but
// the available signal differs per platform:
//  - Windows / macOS: pointer movement never deactivates the window, so a
//    deactivation already implies a click (or app switch) elsewhere.
//  - X11: the X server reports the live button mask, so a click-caused focus
//    loss can be told apart from a focus-follows-mouse one.
//  - Wayland: clients cannot observe clicks outside their own surface at
//    all, and focus-follows-mouse compositors deactivate on pointer leave.
//    main.qml therefore passes how long ago the pointer left the window and
//    only deactivations that are clearly not mouse-move-caused hide it.
class WindowDismissHelper : public QObject
{
    Q_OBJECT
    // Wayland and macOS compositors reliably render ARGB transparent windows,
    // letting QML draw smooth rounded corners without black corner artifacts.
    // Windows uses opaque surfaces + native Win11 DWM rounding/shadow instead;
    // X11/offscreen stay opaque so unmanaged displays never show black corners.
    Q_PROPERTY(bool useTransparentRoundedWindow READ useTransparentRoundedWindow CONSTANT)
    // True once Windows 11 DWM rounded corners + border color are applied, so
    // QML skips drawing a duplicate square 1px border that would clip corners.
    Q_PROPERTY(bool usesNativeBorder READ usesNativeBorder NOTIFY usesNativeBorderChanged)

public:
    explicit WindowDismissHelper(QObject *parent = nullptr);

    bool useTransparentRoundedWindow() const;
    bool usesNativeBorder() const { return m_usesNativeBorder; }

    // msecsSincePointerLeave: milliseconds since the pointer last left the
    // window surface, or -1 when it has not left since the window was shown.
    Q_INVOKABLE bool shouldHideOnDeactivate(qint64 msecsSincePointerLeave) const;
    Q_INVOKABLE void ensureWindowVisible(QWindow *window) const;
    // Applies platform-native frameless polish (currently Windows 11 DWM
    // dark mode, rounded corners, shadow and subtle border color). Safe to
    // call repeatedly (e.g. after show or flags updates) and a no-op elsewhere.
    Q_INVOKABLE void applyFramelessWindowStyle(QWindow *window);

    // --- Click-outside correlation for the evdev GlobalClickMonitor path ---
    // The evdev press only tells us a physical click happened; whether it
    // landed inside our window is something only the window's own event
    // stream knows. Hover state is NOT a reliable substitute: the default
    // Popup.Item captures hover while open, so clicks landing on an
    // in-window dropdown report hovered=false at the window root.
    void trackWindow(QWindow *window);
    // Milliseconds since the last press delivered to the tracked window,
    // or -1 when no press has been observed. QML defers the hide decision
    // briefly after an evdev press (evdev usually wins the race against the
    // compositor-forwarded window event) and then consults this.
    Q_INVOKABLE qint64 msecsSinceLastWindowPress() const;

signals:
    void usesNativeBorderChanged();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    qint64 m_lastWindowPressMs = -1;
    bool m_usesNativeBorder = false;

#if defined(Q_OS_LINUX)
    static bool leftButtonPressedX11();
#endif
};

#endif // WINDOWDISMISSHELPER_H
