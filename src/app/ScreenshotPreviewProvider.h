#ifndef SCREENSHOTPREVIEWPROVIDER_H
#define SCREENSHOTPREVIEWPROVIDER_H

#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QSize>
#include <QUrl>

// Toolbar thumbnail for a vision session. TranslationSession retains the
// original image for translation and retries, independent of this display copy.
//
// Two objects because QQuickImageProvider is not a QObject (and already brings
// its own base): `ScreenshotPreviewStore` is the QML-facing context property
// (`screenshotPreview.publish(image)`) holding the latest image, and the
// provider serves it to `Image { source: "image://transai-screenshot/<id>" }` on
// the scene-graph thread — hence the mutex.
class ScreenshotPreviewStore : public QObject {
    Q_OBJECT

public:
    explicit ScreenshotPreviewStore(QObject* parent = nullptr);

    // Stores a downscaled copy of `image` and returns a fresh URL for it. A new
    // id per call matters: QML caches images by URL, so reusing one would show
    // the previous screenshot.
    Q_INVOKABLE QUrl publish(const QImage& image);

    QImage image() const;

private:
    // 50 x 18 logical pixels, allowing up to 4x display scaling.
    static constexpr QSize kThumbnailBounds{200, 72};

    mutable QMutex m_mutex;
    QImage m_image;
    quint64 m_generation = 0;
};

class ScreenshotPreviewProvider : public QQuickImageProvider {
public:
    explicit ScreenshotPreviewProvider(const ScreenshotPreviewStore* store);

    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override;

private:
    const ScreenshotPreviewStore* m_store;
};

#endif  // SCREENSHOTPREVIEWPROVIDER_H
