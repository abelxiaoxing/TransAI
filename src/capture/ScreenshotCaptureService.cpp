#include "capture/ScreenshotCaptureService.h"

#include <QGuiApplication>
#include <QImage>
#include <QPixmap>
#include <QScreen>
#include <QVariantList>
#include <QVariantMap>

#include "capture/PortalScreenshotBackend.h"
#include "capture/ScreenshotGeometry.h"
#include "vision/ImagePayloadBuilder.h"

namespace {
bool isWaylandSession()
{
    return QGuiApplication::platformName().toLower().contains(QLatin1String("wayland"));
}

// Preview encoding for the region-selection overlay: capped at 1920px wide
// (mapping math in finishRegionSelection compensates), JPEG quality 80 —
// the preview is display-only, the crop always comes from the original grab.
constexpr int kPreviewMaxWidth = 1920;
constexpr int kPreviewJpegQuality = 80;
} // namespace

ScreenshotCaptureService::ScreenshotCaptureService(QObject* parent)
    : QObject(parent)
{
}

void ScreenshotCaptureService::captureInteractive()
{
    if (m_captureInProgress) {
        return;
    }

#ifdef Q_OS_LINUX
    if (isWaylandSession()) {
        if (!m_portalBackend) {
            m_portalBackend = new PortalScreenshotBackend(this);
            connect(m_portalBackend, &PortalScreenshotBackend::imageCaptured, this, [this](const QImage& image) {
                setCaptureInProgress(false);
                emit imageCaptured(image);
            });
            connect(m_portalBackend, &PortalScreenshotBackend::captureCanceled, this, [this]() {
                setCaptureInProgress(false);
                emit captureCanceled();
            });
            connect(m_portalBackend, &PortalScreenshotBackend::captureFailed, this, [this](const QString& reason) {
                setCaptureInProgress(false);
                emit captureFailed(reason);
            });
        }
        setCaptureInProgress(true);
        m_portalBackend->captureInteractive();
        return;
    }
#endif

    // Non-Wayland: grab every screen, then hand over to the in-app region
    // selection overlay (RegionSelectorWindow) via regionSelectionRequested().
    const auto screens = QGuiApplication::screens();
    beginRegionSelection(screens.size(), [&screens](int index) {
        return screens.at(index)->grabWindow(0).toImage();
    });
}

void ScreenshotCaptureService::beginRegionSelection(int screenCount, const std::function<QImage(int)>& grabScreen)
{
    for (int index = 0; index < screenCount; ++index) {
        const QImage image = grabScreen(index);
        const ImagePayloadResult preview = ImagePayloadBuilder::buildDataUrl(image, kPreviewMaxWidth, kPreviewJpegQuality);
        if (!preview.ok) {
            continue;
        }
        m_grabbedScreens.append({index, image, preview.finalSize, QString::fromLatin1(preview.dataUrl)});
    }

    if (m_grabbedScreens.isEmpty()) {
        emit captureFailed(QStringLiteral("Screen capture is not available on this platform"));
        return;
    }

    setCaptureInProgress(true);
    emit regionSelectionRequested();
}

QVariantList ScreenshotCaptureService::grabbedScreenInfos() const
{
    QVariantList infos;
    infos.reserve(m_grabbedScreens.size());
    for (const auto& screen : m_grabbedScreens) {
        // QVariant shares the QString payload; repeated reads need no re-encoding.
        infos.append(QVariantMap{{QStringLiteral("screenIndex"), screen.screenIndex},
                                 {QStringLiteral("previewWidth"), screen.previewSize.width()},
                                 {QStringLiteral("previewHeight"), screen.previewSize.height()},
                                 {QStringLiteral("dataUrl"), screen.dataUrl}});
    }
    return infos;
}

void ScreenshotCaptureService::finishRegionSelection(int captureSlot, int x, int y, int width, int height)
{
    if (captureSlot < 0 || captureSlot >= m_grabbedScreens.size()) {
        return; // Stale/foreign call; not a user-visible error.
    }
    if (width < 1 || height < 1) {
        m_grabbedScreens.clear();
        setCaptureInProgress(false);
        emit captureCanceled();
        return;
    }

    const auto& screen = m_grabbedScreens.at(captureSlot);

    // Map preview-pixel coordinates back onto the original image (pure
    // helper, unit-tested in tst_screenshotgeometry).
    const QRect bounded = ScreenshotGeometry::mapPreviewRectToOriginal(
        screen.original.size(), screen.previewSize, QRect(x, y, width, height));

    const QImage cropped = bounded.isEmpty() ? QImage() : screen.original.copy(bounded);
    m_grabbedScreens.clear();
    setCaptureInProgress(false);

    if (cropped.isNull()) {
        emit captureFailed(QStringLiteral("The selected region is outside the captured screen"));
        return;
    }
    emit imageCaptured(cropped);
}

void ScreenshotCaptureService::cancelRegionSelection()
{
    if (m_grabbedScreens.isEmpty()) {
        return; // Not in a region-selection session.
    }
    m_grabbedScreens.clear();
    setCaptureInProgress(false);
    emit captureCanceled();
}

void ScreenshotCaptureService::setCaptureInProgress(bool inProgress)
{
    if (m_captureInProgress == inProgress) {
        return;
    }
    m_captureInProgress = inProgress;
    emit captureInProgressChanged();
}
