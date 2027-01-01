#include "app/ScreenshotPreviewProvider.h"

#include <QFileInfo>
#include <QImageReader>
#include <QMutexLocker>

ScreenshotPreviewStore::ScreenshotPreviewStore(QObject* parent)
    : QObject(parent) {}

QUrl ScreenshotPreviewStore::publish(const QImage& image) {
    const QImage stored = image.width() > kMaxPreviewBounds.width() || image.height() > kMaxPreviewBounds.height()
        ? image.scaled(kMaxPreviewBounds, Qt::KeepAspectRatio, Qt::SmoothTransformation)
        : image;
    quint64 generation = 0;
    {
        QMutexLocker locker(&m_mutex);
        m_image = stored;
        generation = ++m_generation;
    }
    emit imageChanged();

    // `image://<providerId>/<id>`: the id only has to be unique per published
    // screenshot, and it doubles as the cache buster (see publish()).
    return QUrl(QStringLiteral("image://transai-screenshot/%1").arg(generation));
}

void ScreenshotPreviewStore::clear() {
    bool changed = false;
    {
        QMutexLocker locker(&m_mutex);
        if (!m_image.isNull()) {
            m_image = QImage();
            changed = true;
        }
    }
    if (changed) {
        emit imageChanged();
    }
}

QImage ScreenshotPreviewStore::image() const {
    QMutexLocker locker(&m_mutex);
    return m_image;
}

QUrl ScreenshotPreviewStore::publishScreenGrab(int slot, const QImage& image) {
    if (image.isNull()) {
        return QUrl();
    }
    QString key;
    {
        QMutexLocker locker(&m_mutex);
        key = QStringLiteral("screen/%1/%2").arg(++m_screenGeneration).arg(slot);
        m_screenGrabs.insert(key, image);
    }
    return QUrl(QStringLiteral("image://transai-screenshot/") + key);
}

void ScreenshotPreviewStore::clearScreenGrabs() {
    QMutexLocker locker(&m_mutex);
    m_screenGrabs.clear();
}

QImage ScreenshotPreviewStore::screenGrab(const QString& key) const {
    QMutexLocker locker(&m_mutex);
    return m_screenGrabs.value(key);
}

QImage ScreenshotPreviewStore::loadImageFile(const QUrl& url) const {
    const QString path = url.isLocalFile() ? url.toLocalFile() : url.toString();
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        return QImage();
    }
    QImageReader reader(path);
    reader.setAutoTransform(true);
    return reader.read();
}

QSize ScreenshotPreviewStore::imageSize() const {
    QMutexLocker locker(&m_mutex);
    return m_image.size();
}

ScreenshotPreviewProvider::ScreenshotPreviewProvider(const ScreenshotPreviewStore* store)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_store(store) {}

QImage ScreenshotPreviewProvider::requestImage(const QString& id, QSize* size, const QSize& requested) {
    const QImage image = id.startsWith(QLatin1String("screen/"))
        ? m_store->screenGrab(id)
        : m_store->image();
    if (size) {
        *size = image.size();
    }
    if (image.isNull()) {
        return image;
    }
    // `requested` is what the QML Image declared; honour a downscale but never
    // upscale (a tiny region screenshot must not be blown up and blurred).
    if (!requested.isEmpty() && (requested.width() < image.width() || requested.height() < image.height())) {
        return image.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return image;
}
