#ifndef STREAMING_CHAT_CLIENT_H
#define STREAMING_CHAT_CLIENT_H

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QObject>

#include "translation/StreamParser.h"

class QTimer;

// Shared streaming chat-completion client: owns the QNetworkAccessManager,
// the single in-flight reply, SSE parsing (StreamParser), the 30s inactivity
// timeout, an overall 5-minute cap, the transparent thinking-params retry,
// and the "exactly one terminal signal per request" model.
//
// TranslationService (text) and VisionTranslationService (multimodal) both
// derive from this; the base knows nothing about translation — subclasses
// only validate inputs and assemble a PendingRequest (URL + JSON body).
//
// The QML-facing shape (properties, signals, abort()) is identical to the
// former standalone services, so views bind both subclasses uniformly.
class StreamingChatClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString responseData READ responseData NOTIFY responseDataChanged)
    Q_PROPERTY(QString responseError READ responseError NOTIFY responseErrorChanged)
    Q_PROPERTY(bool isRequesting READ isRequesting NOTIFY isRequestingChanged)

public:
    explicit StreamingChatClient(QObject* parent = nullptr);

    QString responseData() const;
    QString responseError() const;
    bool isRequesting() const;

    // User-initiated stop: disconnects the reply before cancelling it, so the
    // finished handler never fires for it. Emits translationStopped.
    Q_INVOKABLE void abort();

    // Pre-warms DNS + TCP + TLS on the shared connection pool before a request
    // is actually dispatched (e.g. when a global hotkey fires).
    Q_INVOKABLE void preconnect(const QString& provider, const QString& apiServer);

signals:
    void responseDataChanged();
    void responseErrorChanged();
    void isRequestingChanged();

    // Finished, Incomplete, Failed and Stopped are mutually exclusive.
    void translationStarted();
    void translationFinished(QString result);
    void translationIncomplete(QString partial, QString reason);
    void translationFailed(QString error);
    void translationStopped();

protected:
    // Leave messages and image data untouched on a policy retry.
    struct PendingRequest {
        QNetworkRequest networkRequest;
        QJsonObject body;
        QString policyKey;
        QJsonObject thinkingParams;
    };
    static PendingRequest chatRequest(const QString& provider, const QString& server, const QString& key,
                                      const QString& model, const QJsonArray& messages, const QJsonObject& params);

    // Entry point for subclasses after successful validation: cancels any
    // in-flight request, resets state, emits translationStarted and sends.
    void startRequest(const PendingRequest& request);

    // Async two-phase entry point for subclasses that do off-thread payload
    // preparation (e.g. Vision image scaling/JPEG encoding) after validation:
    //   1. beginAsyncRequest() cancels prior work, sets isRequesting = true,
    //      and emits translationStarted() immediately.
    //   2. dispatchPreparedRequest() sends the HTTP POST once preparation ends,
    //      or failActiveRequest() emits translationFailed() on prep failure.
    void beginAsyncRequest();
    void dispatchPreparedRequest(const PendingRequest& request);
    void failActiveRequest(const QString& message);

    // Validation-failure path: records the error and emits translationFailed
    // without ever emitting translationStarted (isRequesting stays false).
    void failValidation(const QString& message);

    // Called whenever a request is cancelled/aborted so subclasses can discard
    // any in-flight off-thread preparation.
    virtual void onRequestCancelled();

    // Called right before decorateFailureMessage() on a network/server failure
    // (never on failValidation()). httpStatus is 0 for transport/timeout errors.
    virtual void onTerminalFailure(const QString& rawError, int httpStatus);

    // Last-chance rewrite of a failure message before it is recorded and
    // emitted (the vision subclass turns raw "image not supported" API
    // errors into user guidance). Default: identity.
    virtual QString decorateFailureMessage(const QString& error) const;

private:
    void sendPendingRequest();
    void cancelCurrentRequest();
    // False if a callback replaced/stopped this reply, or the provider ended
    // it with a partial answer. In either case finished must not proceed.
    bool applyStreamResult(QNetworkReply* reply, const StreamParseResult& result);
    void setResponseData(const QString& responseData);
    // In-place append: avoids copying the whole accumulated response for every
    // streamed chunk (setResponseData() stays the reset path).
    void appendResponseData(const QString& chunk);
    void setResponseError(const QString& responseError);
    void setIsRequesting(bool isRequesting);

    QNetworkAccessManager* m_networkManager;
    QNetworkReply* m_reply = nullptr;
    // Single-shot cap on the whole request (the 30s transfer timeout only
    // covers inactivity; a slow-but-steady model would stream forever).
    QTimer* m_overallTimeout;
    PendingRequest m_pendingRequest;
    QString m_responseData;
    QString m_responseError;
    bool m_isRequesting = false;
    // One transparent retry, only for an explicitly rejected parameter.
    bool m_thinkingRetryUsed = false;
    StreamParser m_streamParser;
};

#endif // STREAMING_CHAT_CLIENT_H
