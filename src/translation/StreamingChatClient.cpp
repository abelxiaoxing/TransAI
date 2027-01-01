#include "translation/StreamingChatClient.h"

#include <QCache>
#include <QJsonDocument>
#include <QTimer>

#include "providers/NetworkErrorMapper.h"
#include "providers/ProviderEndpointBuilder.h"
#include "providers/ProviderRequest.h"
#include "providers/SharedNetworkAccessManager.h"
#include "providers/ThinkingPolicy.h"

namespace {
// Inactivity (transfer) timeout: a request that sees no data for 30s is
// aborted so the UI never gets stuck in the requesting state. The timeout
// resets whenever data keeps streaming.
constexpr int kInactivityTimeoutMs = 30 * 1000;
// Absolute cap per request. Slow local models can legitimately stream for
// minutes; 5 minutes is generous enough for them while still guaranteeing
// the session cannot be held forever.
constexpr int kOverallTimeoutMs = 5 * 60 * 1000;

// Both clients live on the QML thread. Retain only successful fallbacks,
// never API keys, messages, image data or error payloads.
thread_local QCache<QString, QJsonObject> acceptedFallbacks(128);
}

StreamingChatClient::PendingRequest StreamingChatClient::chatRequest(
    const QString& provider, const QString& server, const QString& key, const QString& model,
    const QJsonArray& messages, const QJsonObject& params)
{
    const QUrl endpoint = ProviderEndpointBuilder::buildChatCompletionUrl(server, provider);
    const QString policyKey = provider + '\n' + endpoint.toString(QUrl::RemoveUserInfo | QUrl::RemoveQuery
                                                                | QUrl::RemoveFragment) + '\n' + model;
    const auto* learned = acceptedFallbacks.object(policyKey);
    QNetworkRequest request = ProviderRequest::json(endpoint, provider, key);
    request.setTransferTimeout(kInactivityTimeoutMs);
    return {std::move(request),
            {{"model", model}, {"stream", true}, {"messages", messages}}, policyKey, learned ? *learned : params};
}

StreamingChatClient::StreamingChatClient(QObject* parent)
    : QObject(parent)
    , m_networkManager(SharedNetworkAccessManager::instance())
    , m_overallTimeout(new QTimer(this))
{
    m_overallTimeout->setSingleShot(true);
    m_overallTimeout->setInterval(kOverallTimeoutMs);
    connect(m_overallTimeout, &QTimer::timeout, this, [this]() {
        if (!m_reply) {
            return;
        }
        // Record the reason, then abort WITHOUT disconnecting: the finished
        // handler sees OperationCanceledError, prefers the recorded error and
        // emits translationFailed (a user abort() disconnects first, so the
        // two paths never mix).
        QNetworkReply* reply = m_reply;
        setResponseError(QStringLiteral("Translation timed out: the server took too long to respond"));
        if (m_reply == reply) {
            reply->abort();
        }
    });
}

QString StreamingChatClient::responseData() const
{
    return m_responseData;
}

QString StreamingChatClient::responseError() const
{
    return m_responseError;
}

bool StreamingChatClient::isRequesting() const
{
    return m_isRequesting;
}

void StreamingChatClient::abort()
{
    if (!m_reply && !m_isRequesting) {
        return;
    }
    cancelCurrentRequest();
    emit translationStopped();
}

void StreamingChatClient::preconnect(const QString& provider, const QString& apiServer)
{
    const QUrl endpoint = ProviderEndpointBuilder::buildChatCompletionUrl(apiServer, provider);
    SharedNetworkAccessManager::preconnect(endpoint);
}

void StreamingChatClient::startRequest(const PendingRequest& request)
{
    beginAsyncRequest();
    dispatchPreparedRequest(request);
}

void StreamingChatClient::beginAsyncRequest()
{
    cancelCurrentRequest();

    setResponseError("");
    setResponseData("");
    // Fresh retry budget per user-facing request.
    m_thinkingRetryUsed = false;

    m_streamParser.reset();
    setIsRequesting(true);
    emit translationStarted();
}

void StreamingChatClient::dispatchPreparedRequest(const PendingRequest& request)
{
    if (!m_isRequesting) {
        return;
    }
    m_pendingRequest = request;
    sendPendingRequest();
}

void StreamingChatClient::failActiveRequest(const QString& message)
{
    cancelCurrentRequest();
    setResponseError(message);
    emit translationFailed(m_responseError);
}

void StreamingChatClient::onRequestCancelled()
{
}

void StreamingChatClient::failValidation(const QString& message)
{
    // Any previous request was already cancelled by the caller's entry path
    // (startRequest cancels too), so isRequesting is false here: just record
    // the error and emit the terminal signal.
    cancelCurrentRequest();
    setResponseError("");
    setResponseData("");
    setResponseError(message);
    emit translationFailed(m_responseError);
}

void StreamingChatClient::onTerminalFailure(const QString& rawError, int httpStatus)
{
    Q_UNUSED(rawError);
    Q_UNUSED(httpStatus);
}

QString StreamingChatClient::decorateFailureMessage(const QString& error) const
{
    return error;
}

void StreamingChatClient::sendPendingRequest()
{
    QJsonObject body = m_pendingRequest.body;
    const auto& params = m_pendingRequest.thinkingParams;
    for (auto it = params.constBegin(); it != params.constEnd(); ++it) body.insert(it.key(), it.value());
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
    m_reply = m_networkManager->post(m_pendingRequest.networkRequest, payload);
    QNetworkReply* currentReply = m_reply;
    m_overallTimeout->start();

    connect(currentReply, &QNetworkReply::readyRead, this, [this, currentReply]() {
        if (m_reply == currentReply) {
            applyStreamResult(currentReply, m_streamParser.appendChunk(currentReply->readAll()));
        }
    });
    connect(currentReply, &QNetworkReply::finished, this, [this, currentReply]() {
        if (m_reply != currentReply) {
            currentReply->deleteLater();
            return;
        }
        m_overallTimeout->stop();

        // Final read plus the buffered tail, merged into a single result.
        const StreamParseResult result = m_streamParser.consume(currentReply->readAll());
        if (!applyStreamResult(currentReply, result)) {
            return;
        }

        // Only a clean request-validation failure can trigger a replay. Auth,
        // rate limits, network failures and partial streams never teach policy.
        const int httpStatus = currentReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        auto& params = m_pendingRequest.thinkingParams;
        if (!m_thinkingRetryUsed && !params.isEmpty() && m_responseData.isEmpty()
            && (httpStatus == 400 || httpStatus == 422)
            && ThinkingPolicyBuilder::isThinkingParamRejection(m_responseError, params.constBegin().key())) {
            m_thinkingRetryUsed = true;
            params = ThinkingPolicyBuilder::fallback(params, m_responseError);
            m_streamParser.reset();
            setResponseError("");
            if (m_reply != currentReply) {
                return;
            }
            currentReply->deleteLater();
            m_reply = nullptr;
            sendPendingRequest();
            return;
        }

        setIsRequesting(false);
        if (m_reply != currentReply) {
            return;
        }

        QString terminalError;
        bool succeeded = false;
        if (currentReply->error() == QNetworkReply::NoError) {
            if (m_responseError.isEmpty()) {
                succeeded = true;
            } else {
                terminalError = m_responseError;
            }
        } else if (currentReply->error() == QNetworkReply::OperationCanceledError) {
            // abort() disconnects the reply before cancelling it, so a
            // canceled reply that still reaches finished is either the 30s
            // inactivity timeout or the overall timeout — both have (or get)
            // a recorded error message.
            terminalError = m_responseError.isEmpty()
                ? QStringLiteral("Translation timed out: no data from the server")
                : m_responseError;
        } else {
            terminalError = m_responseError.isEmpty()
                ? NetworkErrorMapper::messageFor(currentReply->error())
                : m_responseError;
        }

        if (!succeeded) {
            onTerminalFailure(terminalError, httpStatus);
            terminalError = decorateFailureMessage(terminalError);
            setResponseError(terminalError);
            if (m_reply != currentReply) {
                return;
            }
        }

        currentReply->deleteLater();
        m_reply = nullptr;
        if (succeeded) {
            if (m_thinkingRetryUsed && !m_responseData.isEmpty())
                acceptedFallbacks.insert(m_pendingRequest.policyKey, new QJsonObject(params));
            emit translationFinished(m_responseData);
        } else {
            emit translationFailed(terminalError);
        }
    });
}

void StreamingChatClient::cancelCurrentRequest()
{
    m_overallTimeout->stop();
    onRequestCancelled();
    if (m_reply) {
        QNetworkReply* reply = m_reply;
        m_reply = nullptr;
        disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
    }
    m_streamParser.reset();
    setIsRequesting(false);
}

bool StreamingChatClient::applyStreamResult(QNetworkReply* reply, const StreamParseResult& result)
{
    if (!result.content.isEmpty()) {
        appendResponseData(result.content);
        if (m_reply != reply) {
            return false;
        }
    }
    if (!result.incompleteReason.isEmpty()) {
        setIsRequesting(false);
        if (m_reply == reply) {
            cancelCurrentRequest(); // discard [DONE]/EOF; no retry or second terminal
            emit translationIncomplete(m_responseData, result.incompleteReason);
        }
        return false;
    }
    if (result.hasError && !result.errorMessage.isEmpty()) {
        // Record the error but do not emit translationFailed here; the
        // finished handler emits exactly one terminal signal per request.
        setResponseError(result.errorMessage);
    }
    return m_reply == reply;
}

void StreamingChatClient::setResponseData(const QString& responseData)
{
    if (m_responseData == responseData) {
        return;
    }
    m_responseData = responseData;
    emit responseDataChanged();
}

void StreamingChatClient::appendResponseData(const QString& chunk)
{
    if (chunk.isEmpty()) {
        return;
    }
    m_responseData += chunk;
    emit responseDataChanged();
}

void StreamingChatClient::setResponseError(const QString& responseError)
{
    if (m_responseError == responseError) {
        return;
    }
    m_responseError = responseError;
    emit responseErrorChanged();
}

void StreamingChatClient::setIsRequesting(bool isRequesting)
{
    if (m_isRequesting == isRequesting) {
        return;
    }
    m_isRequesting = isRequesting;
    emit isRequestingChanged();
}
