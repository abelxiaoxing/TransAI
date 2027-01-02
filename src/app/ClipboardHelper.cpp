#include "app/ClipboardHelper.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>

ClipboardHelper::ClipboardHelper(QObject* parent)
    : QObject(parent)
{
}

void ClipboardHelper::setText(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    QGuiApplication::clipboard()->setText(text);
}

QString ClipboardHelper::text() const
{
    const QClipboard* cb = QGuiApplication::clipboard();
    return cb ? cb->text() : QString();
}

void ClipboardHelper::setImage(const QImage& image)
{
    if (image.isNull()) {
        return;
    }
    QGuiApplication::clipboard()->setImage(image);
}

bool ClipboardHelper::hasImage() const
{
    const QClipboard* cb = QGuiApplication::clipboard();
    if (!cb) {
        return false;
    }
    const QMimeData* mime = cb->mimeData();
    if (!mime || !mime->hasImage() || !mime->text().trimmed().isEmpty()) {
        return false;
    }
    return !cb->image().isNull();
}

QImage ClipboardHelper::image() const
{
    const QClipboard* cb = QGuiApplication::clipboard();
    return cb ? cb->image() : QImage();
}
