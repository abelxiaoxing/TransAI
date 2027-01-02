#ifndef SELECTION_TEXT_PROVIDER_H
#define SELECTION_TEXT_PROVIDER_H

#include <QObject>

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS) || defined(TRANSAI_TEST_NATIVE_SELECTION)
#define TRANSAI_HAS_NATIVE_SELECTION
#include <QTimer>
#endif

#if defined(Q_OS_WIN) && !defined(TRANSAI_TEST_NATIVE_SELECTION)
#define TRANSAI_HAS_WINDOWS_COPY_FALLBACK
#include <QElapsedTimer>
#include <QVector>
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
    Q_INVOKABLE void warmUp();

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
    bool isTargetCold(quintptr targetWindow) const;
    void markTargetWarm(quintptr targetWindow);
    quintptr ensureClipboardOwnerWindow();
    void startWindowsCopyFallback(quint64 request, const QString& fallbackError, quintptr targetWindow, int copyChord);
    void pollWindowsCopyFallback();
    void cancelWindowsCopyFallback(bool restoreIfChanged);
    WindowsCopyState* m_winCopyState = nullptr;
    quintptr m_clipboardOwnerWindow = 0;
    QTimer m_winCopyTimer{this};
    QTimer m_nativeRetryTimer{this};
    QVector<quintptr> m_warmUiaTargets;
    bool m_warmUpStarted = false;
    quint64 m_activeRetryRequest = 0;
    quintptr m_activeTargetWindow = 0;
    QString m_activeTargetClass;
    QString m_activeFallbackError;
    int m_activeUiaAttempts = 0;
    bool m_activeTargetWasCold = false;
    QElapsedTimer m_requestElapsed;
#endif
    quint64 m_request = 0;
};

#endif // SELECTION_TEXT_PROVIDER_H
