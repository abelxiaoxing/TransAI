#include <QSignalSpy>
#include <QtTest>

#include "capture/ScreenshotCaptureService.h"

class ScreenCaptureFixture : public ScreenshotCaptureService {
public:
    using ScreenshotCaptureService::beginRegionSelection;
};

class TestScreenshotCapture : public QObject {
    Q_OBJECT

private slots:
    void handsOnlySuccessfulScreensToSelector();
};

void TestScreenshotCapture::handsOnlySuccessfulScreensToSelector()
{
    QImage first(24, 18, QImage::Format_RGB32);
    first.fill(Qt::red);
    QImage last(40, 32, QImage::Format_RGB32);
    last.fill(Qt::blue);
    last.setPixelColor(5, 8, Qt::white); // The crop must come from the lossless original.
    const QList<QImage> screens{QImage(), first, QImage(2, 2, QImage::Format_RGB32), last};

    ScreenCaptureFixture service;
    QVariantList infos;
    connect(&service, &ScreenshotCaptureService::regionSelectionRequested, this, [&] {
        infos = service.grabbedScreenInfos(); // Read synchronously, as the QML handler does.
    });
    service.beginRegionSelection(screens.size(), [&screens](int i) { return screens.at(i); });
    QVERIFY(service.captureInProgress());
    QCOMPARE(infos.size(), 2);
    for (int slot = 0; slot < infos.size(); ++slot) {
        const int screenIndex = slot == 0 ? 1 : 3;
        const QVariantMap info = infos.at(slot).toMap();
        QCOMPARE(info.value("screenIndex").toInt(), screenIndex);
        QCOMPARE(info.value("previewWidth").toInt(), screens.at(screenIndex).width());
        QCOMPARE(info.value("previewHeight").toInt(), screens.at(screenIndex).height());
        const QByteArray url = info.value("dataUrl").toString().toLatin1();
        const QByteArray prefix = "data:image/jpeg;base64,";
        QVERIFY(url.startsWith(prefix));
        const QImage preview = QImage::fromData(QByteArray::fromBase64(url.mid(prefix.size())), "JPEG");
        QCOMPARE(preview.size(), screens.at(screenIndex).size());
    }
    QCOMPARE(service.grabbedScreenInfos(), infos);

    QSignalSpy captured(&service, &ScreenshotCaptureService::imageCaptured);
    service.finishRegionSelection(1, 5, 8, 12, 10);
    QCOMPARE(captured.size(), 1);
    QCOMPARE(captured.first().first().value<QImage>(), last.copy(5, 8, 12, 10));
    QVERIFY(!service.captureInProgress());
    QVERIFY(service.grabbedScreenInfos().isEmpty());
}

QTEST_GUILESS_MAIN(TestScreenshotCapture)
#include "tst_screenshotcapture.moc"
