#include <QFileInfo>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QScreen>
#include <QTemporaryFile>
#include <QWindow>
#include <QtTest>

#include "app/WindowDismissHelper.h"

// Covers the "was the deactivation caused by a click?" machinery that keeps the
// main window alive under focus-follows-mouse compositors: presses delivered to
// our own window are timestamped, so the evdev click-outside path can pair (and
// discard) them.
class TestWindowDismiss : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void noPressRecordedYet();
    void windowPressIsTimestamped();
    void nonPressEventsAreIgnored();
    void offscreenPlatformNeverAutoHides();
    void untrackedNullWindowIsIgnored();
    void framelessStyleNoOpsOffscreen();
    void staysOnSecondaryScreen();
    void nearCursorPositionClampsAndFlipsAbove();
    void previewWindowGeometryAvoidsHostAndStaysOnScreen();
    void auxiliaryWindowPressIsTimestamped();
};

void TestWindowDismiss::initTestCase() {
    // The whole suite runs headless; WindowDismissHelper keys its policy off
    // the platform name, so offscreen is also the "unknown platform" case.
    QCOMPARE(QGuiApplication::platformName(), QStringLiteral("offscreen"));
}

void TestWindowDismiss::noPressRecordedYet() {
    const WindowDismissHelper helper;
    QCOMPARE(helper.msecsSinceLastWindowPress(), qint64(-1));
}

void TestWindowDismiss::windowPressIsTimestamped() {
    QWindow window;
    WindowDismissHelper helper;
    helper.trackWindow(&window);

    QMouseEvent press(QEvent::MouseButtonPress, QPointF(12, 12), QPointF(12, 12), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &press);

    const qint64 elapsed = helper.msecsSinceLastWindowPress();
    QVERIFY2(elapsed >= 0 && elapsed < 200, qPrintable(QString::number(elapsed)));
}

void TestWindowDismiss::nonPressEventsAreIgnored() {
    QWindow window;
    WindowDismissHelper helper;
    helper.trackWindow(&window);

    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(12, 12), QPointF(12, 12), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(&window, &release);

    // Only presses stamp the time; a release must not fake a press pairing.
    QCOMPARE(helper.msecsSinceLastWindowPress(), qint64(-1));
}

void TestWindowDismiss::offscreenPlatformNeverAutoHides() {
    const WindowDismissHelper helper;
    // -1 = pointer never left the window; large = left long ago. Neither may
    // hide on a platform we do not understand.
    QVERIFY(!helper.shouldHideOnDeactivate(-1));
    QVERIFY(!helper.shouldHideOnDeactivate(5000));
    QVERIFY(!helper.shouldHideOnDeactivate(0));
}

void TestWindowDismiss::untrackedNullWindowIsIgnored() {
    WindowDismissHelper helper;
    helper.trackWindow(nullptr);  // must not crash
    QCOMPARE(helper.msecsSinceLastWindowPress(), qint64(-1));
}

void TestWindowDismiss::framelessStyleNoOpsOffscreen() {
    WindowDismissHelper helper;
    QVERIFY(!helper.useTransparentRoundedWindow());
    QVERIFY(!helper.usesNativeBorder());
    helper.applyFramelessWindowStyle(nullptr);
    QWindow window;
    helper.applyFramelessWindowStyle(&window);
    QVERIFY(!helper.usesNativeBorder());
}

void TestWindowDismiss::staysOnSecondaryScreen() {
    const WindowDismissHelper helper;
    int tested = 0;
    for (QScreen *screen : QGuiApplication::screens()) {
        const QRect area = screen->availableGeometry();
        if (area.topLeft().isNull()) {
            continue;
        }
        QWindow window(screen);
        window.setFlags(Qt::FramelessWindowHint);
        window.resize(240, 160);
        const QPoint inside = area.topLeft() + QPoint(20, 20);
        window.setFramePosition(inside);
        helper.ensureWindowVisible(&window);
        QCOMPARE(window.framePosition(), inside);

        window.setFramePosition(area.bottomRight() - QPoint(120, 80));
        helper.ensureWindowVisible(&window);
        QCOMPARE(window.frameGeometry().bottomRight(), area.bottomRight());
        ++tested;
    }
    QCOMPARE(tested, 2);
}

void TestWindowDismiss::nearCursorPositionClampsAndFlipsAbove() {
    const WindowDismissHelper helper;
    QVERIFY(!helper.followCursorSupported()); // offscreen platform

    const QRect area(0, 0, 1920, 1080);
    const QSize win(440, 200);

    // Normal placement slightly below-right of cursor.
    QCOMPARE(helper.computeNearCursorPosition(QPoint(300, 300), win, area), QPoint(314, 318));

    // Near bottom edge: flips cleanly above the cursor instead of clipping.
    QCOMPARE(helper.computeNearCursorPosition(QPoint(300, 950), win, area), QPoint(314, 732));

    // Near right edge: clamps X inside screen bounds.
    QCOMPARE(helper.computeNearCursorPosition(QPoint(1850, 300), win, area), QPoint(1480, 318));

    // Secondary monitor with negative coordinates stays inside that monitor.
    const QRect secondary(-1280, -160, 1280, 800);
    const QPoint pos = helper.computeNearCursorPosition(QPoint(-100, 600), win, secondary);
    QVERIFY(secondary.contains(QRect(pos, win)));
}

void TestWindowDismiss::previewWindowGeometryAvoidsHostAndStaysOnScreen() {
    const WindowDismissHelper helper;
    QVERIFY(helper.floatingWindowPositioningSupported());

    const QRect screen(0, 0, 1920, 1080);

    // Centered compact host window with a large 16:9 screenshot: prefers Right
    // side-by-side without overlapping the host and shows a large preview.
    const QRect centeredHost(680, 420, 480, 192);
    const QRect rightRect = helper.computePreviewWindowGeometry(centeredHost, QSize(1280, 720), screen, 8);
    QVERIFY(screen.contains(rightRect));
    QVERIFY(!rightRect.intersects(centeredHost));
    QVERIFY2(rightRect.left() > centeredHost.right(), qPrintable(QString::number(rightRect.left())));
    QVERIFY2(rightRect.width() >= 600 && rightRect.height() >= 340,
             qPrintable(QStringLiteral("%1x%2").arg(rightRect.width()).arg(rightRect.height())));

    // Host docked near the right edge: flips cleanly to Left without clipping.
    const QRect rightEdgeHost(1420, 300, 480, 220);
    const QRect leftRect = helper.computePreviewWindowGeometry(rightEdgeHost, QSize(1280, 720), screen, 8);
    QVERIFY(screen.contains(leftRect));
    QVERIFY(!leftRect.intersects(rightEdgeHost));
    QVERIFY(leftRect.right() < rightEdgeHost.left());
    QVERIFY(leftRect.width() >= 600);

    // Host wide on a narrower screen where horizontal sides are tight: places Below.
    const QRect laptop(0, 0, 1280, 800);
    const QRect wideTopHost(340, 60, 600, 192);
    const QRect belowRect = helper.computePreviewWindowGeometry(wideTopHost, QSize(1200, 600), laptop, 8);
    QVERIFY(laptop.contains(belowRect));
    QVERIFY(!belowRect.intersects(wideTopHost));
    QVERIFY(belowRect.top() > wideTopHost.bottom());
    QVERIFY(belowRect.width() >= 600);

    // Maximized host leaves no external side: falls back to centered inside screen.
    const QRect fullHost(10, 10, 1900, 1060);
    const QRect fallbackRect = helper.computePreviewWindowGeometry(fullHost, QSize(1200, 700), screen, 8);
    QVERIFY(screen.contains(fallbackRect));
    QVERIFY(fallbackRect.width() >= 700 && fallbackRect.height() >= 400);

    // Secondary monitor with negative coordinates stays completely inside it.
    const QRect secondary(-1280, -160, 1280, 800);
    const QRect secondaryHost(-500, 100, 480, 200);
    const QRect secondaryPreview = helper.computePreviewWindowGeometry(secondaryHost, QSize(900, 500), secondary, 8);
    QVERIFY(secondary.contains(secondaryPreview));
    QVERIFY(!secondaryPreview.intersects(secondaryHost));
}

void TestWindowDismiss::auxiliaryWindowPressIsTimestamped() {
    QWindow mainWindow;
    QWindow auxWindow;
    WindowDismissHelper helper;
    helper.trackWindow(&mainWindow);
    helper.trackAuxiliaryWindow(&auxWindow);
    helper.trackAuxiliaryWindow(nullptr); // must not crash

    QMouseEvent press(QEvent::MouseButtonPress, QPointF(10, 10), QPointF(10, 10), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QCoreApplication::sendEvent(&auxWindow, &press);
    const qint64 elapsed = helper.msecsSinceLastWindowPress();
    QVERIFY2(elapsed >= 0 && elapsed < 200, qPrintable(QString::number(elapsed)));
}

int main(int argc, char* argv[]) {
    // A relative path also works on Windows: ':' in a drive prefix is a
    // separator in Qt's platform argument list.
    QTemporaryFile layout(QStringLiteral("offscreen-layout-XXXXXX.json"));
    if (!layout.open()) {
        return 1;
    }
    layout.write(R"({"windowFrameMargins":false,"screens":[
        {"name":"A","x":0,"y":0,"width":1920,"height":1080},
        {"name":"B","x":-1280,"y":-160,"width":1280,"height":800},
        {"name":"C","x":1920,"y":80,"width":1280,"height":800}]})");
    layout.close();
    qputenv("QT_QPA_PLATFORM", "offscreen:configfile=" + QFileInfo(layout).fileName().toUtf8());
    QGuiApplication app(argc, argv);

    TestWindowDismiss test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_windowdismiss.moc"
