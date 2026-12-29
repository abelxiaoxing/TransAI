#ifndef SELECTION_TEXT_PROVIDER_H
#define SELECTION_TEXT_PROVIDER_H

#include <QObject>

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS) || defined(TRANSAI_TEST_NATIVE_SELECTION)
#define TRANSAI_HAS_NATIVE_SELECTION
#include <QTimer>
#endif

#if defined(Q_OS_WIN) && !defined(TRANSAI_TEST_NATIVE_SELECTION)
#define TRANSAI_HAS_WINDOWS_COPY_FALLBACK
#endif

class QProcess;

class SelectionTextProvider : public QObject
{
    Q_OBJECT

public:
    explicit SelectionTextProvider(QObject* parent = nullptr);
    ~SelectionTextProvider() override;

    Q_INVOKABLE void requestSelectedText();
    Q_INVOKABLE void cancelRequest();

signals:
    void selectedTextReady(QString text);
    void selectedTextFailed(QString reason, bool permissionRequired = false);

private:
    void requestWaylandSelectedText();
    void readPrimarySelection(const QString& unavailableReason, bool trim);
    void finishRequest(quint64 request, const QString& text, const QString& unavailableReason);

    QProcess* m_waylandSelectionProcess = nullptr;

#ifdef TRANSAI_HAS_NATIVE_SELECTION
    void requestNativeSelectedText();
    QTimer m_nativeDeadline{this};
    bool m_nativeLookupInFlight = false;
    bool m_nativeLookupPending = false;
#endif
#ifdef TRANSAI_HAS_WINDOWS_COPY_FALLBACK
    struct WindowsCopyState;
    quintptr ensureClipboardOwnerWindow();
    void startWindowsCopyFallback(quint64 request, const QString& fallbackError, quintptr targetWindow);
    void pollWindowsCopyFallback();
    void cancelWindowsCopyFallback(bool restoreIfChanged);
    WindowsCopyState* m_winCopyState = nullptr;
    quintptr m_clipboardOwnerWindow = 0;
    QTimer m_winCopyTimer{this};
#endif
    quint64 m_request = 0;
};

#endif // SELECTION_TEXT_PROVIDER_H
