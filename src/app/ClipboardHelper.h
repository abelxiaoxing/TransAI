#ifndef CLIPBOARDHELPER_H
#define CLIPBOARDHELPER_H

#include <QImage>
#include <QObject>
#include <QString>

// Thin QML-facing wrapper over QClipboard. Exposed as the "clipboard" context
// property (see main.cpp) so views can copy result text without a selection —
// TextEdit.copy() only covers the selected range — and paste clipboard images
// directly into screenshot translation.
class ClipboardHelper : public QObject
{
    Q_OBJECT
public:
    explicit ClipboardHelper(QObject* parent = nullptr);

    // Writes text to the system clipboard. Empty text is ignored so a
    // mis-tapped copy button never clears the user's clipboard.
    Q_INVOKABLE void setText(const QString& text);
    Q_INVOKABLE QString text() const;
    Q_INVOKABLE void setImage(const QImage& image);

    // Returns true when the clipboard holds an image without plain text,
    // so Ctrl+V can translate copied screenshots without hijacking rich text.
    Q_INVOKABLE bool hasImage() const;
    Q_INVOKABLE QImage image() const;
};

#endif // CLIPBOARDHELPER_H
