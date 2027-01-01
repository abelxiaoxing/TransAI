#ifndef SCREENSHOTPREVIEWPROVIDER_H
#define SCREENSHOTPREVIEWPROVIDER_H

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QQuickImageProvider>
#include <QSize>
#include <QUrl>

// Preview image store for a vision session. TranslationSession retains the
// original image for translation and retries, independent of this display copy.
//
// Two objects because QQuickImageProvider is not a QObject (and already brings
// its own base): `ScreenshotPreviewStore` is the QML-facing context property
// (`screenshotPreview.publish(image)`) holding a high-resolution display copy,
// and the provider serves downscaled thumbnails or full-detail previews to
// `Image { source: "image://transai-screenshot/<id>" }` on the scene-graph
// thread — hence the mutex.
class ScreenshotPreviewStore : public QObject {
    Q_OBJECT
    Q_PROPERTY(QSize imageSize READ imageSize NOTIFY imageChanged)

public:
    explicit ScreenshotPreviewStore(QObject* parent = nullptr);

    // Stores a display-bounded copy of `image` and returns a fresh URL for it.
    // A new id per call matters: QML caches images by URL, so reusing one would
    // show the previous screenshot.
    Q_INVOKABLE QUrl publish(const QImage& image);
    Q_INVOKABLE void clear();

    // Zero-copy screen-grab slots for the fullscreen region-selection overlay:
    // serves raw QImages straight to QML without JPEG/Base64 round-trips.
    Q_INVOKABLE QUrl publishScreenGrab(int slot, const QImage& image);
    Q_INVOKABLE void clearScreenGrabs();

    // Loads a dropped local image file (png/jpg/webp/bmp) into a QImage.
    Q_INVOKABLE QImage loadImageFile(const QUrl& url) const;

    QImage image() const;
    QImage screenGrab(const QString& key) const;
    QSize imageSize() const;

signals:
    void imageChanged();

private:
    // High-resolution cap so full-size floating previews and zoom stay crisp
    // while preventing unbounded memory use on multi-monitor captures.
    static constexpr QSize kMaxPreviewBounds{2560, 2560};

    mutable QMutex m_mutex;
    QImage m_image;
    QHash<QString, QImage> m_screenGrabs;
    quint64 m_generation = 0;
    quint64 m_screenGeneration = 0;
};

class ScreenshotPreviewProvider : public QQuickImageProvider {
public:
    explicit ScreenshotPreviewProvider(const ScreenshotPreviewStore* store);

    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override;

private:
    const ScreenshotPreviewStore* m_store;
};

#endif  // SCREENSHOTPREVIEWPROVIDER_H
