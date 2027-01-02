#include "providers/ModelDiscoveryService.h"

#include <algorithm>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QTimer>

#include "providers/ApiError.h"
#include "providers/NetworkErrorMapper.h"
#include "providers/ProviderDefaults.h"
#include "providers/ProviderEndpointBuilder.h"
#include "providers/ProviderRequest.h"
#include "providers/SharedNetworkAccessManager.h"

namespace {
// Whole-request cap; detection is a single small GET, so 30s is generous.
constexpr int kTransferTimeoutMs = 15 * 1000;
constexpr int kOverallTimeoutMs = 30 * 1000;
} // namespace

ModelDiscoveryService::ModelDiscoveryService(QObject* parent)
    : QObject(parent)
    , m_networkManager(SharedNetworkAccessManager::instance())
    , m_reply(nullptr)
    , m_overallTimeout(new QTimer(this))
    , m_isDetecting(false)
{
    m_overallTimeout->setSingleShot(true);
    m_overallTimeout->setInterval(kOverallTimeoutMs);
    connect(m_overallTimeout, &QTimer::timeout, this, [this]() {
        if (!m_reply) {
            return;
        }
        // Record the reason, then abort WITHOUT disconnecting: the finished
        // handler keeps the recorded message and emits the terminal state.
        setError(QStringLiteral("Model detection timed out: the server took too long to respond"));
        m_reply->abort();
    });
}

QStringList ModelDiscoveryService::availableModels() const
{
    return m_availableModels;
}

bool ModelDiscoveryService::isDetecting() const
{
    return m_isDetecting;
}

QString ModelDiscoveryService::error() const
{
    return m_error;
}

QString ModelDiscoveryService::lastDetectedTime() const
{
    return m_lastDetectedTime;
}

bool ModelDiscoveryService::lastDetectFailed() const
{
    return m_lastDetectFailed;
}

bool ModelDiscoveryService::isFresh(QString apiServer, QString apiKey, QString provider, int maxAgeMs) const
{
    if (m_isDetecting || m_lastDetectFailed || !m_error.isEmpty() || m_availableModels.isEmpty() || m_lastSuccessMs <= 0) {
        return false;
    }
    const QString normalizedProvider = ProviderDefaults::normalizedProviderName(provider);
    const QString effectiveServer = apiServer.trimmed().isEmpty()
        ? ProviderDefaults::defaultApiServerForProvider(normalizedProvider)
        : apiServer.trimmed();
    const QString effectiveKey = ProviderDefaults::isOllamaProvider(normalizedProvider) ? QString() : apiKey;
    const QString requestKey = normalizedProvider + QLatin1Char('\n') + effectiveServer + QLatin1Char('\n') + effectiveKey;
    if (requestKey != m_lastSuccessRequestKey) {
        return false;
    }
    const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - m_lastSuccessMs;
    return elapsed >= 0 && elapsed < maxAgeMs;
}

void ModelDiscoveryService::detectModels(QString apiServer, QString apiKey, QString provider)
{
    cancelCurrentRequest();

    const QString normalizedProvider = ProviderDefaults::normalizedProviderName(provider);
    const QString effectiveServer = apiServer.trimmed().isEmpty()
        ? ProviderDefaults::defaultApiServerForProvider(normalizedProvider)
        : apiServer.trimmed();
    const QString effectiveKey = ProviderDefaults::isOllamaProvider(normalizedProvider) ? QString() : apiKey;
    const QString contextKey = normalizedProvider + QLatin1Char('\n') + effectiveServer;
    const QString requestKey = contextKey + QLatin1Char('\n') + effectiveKey;
    if (contextKey != m_lastContextKey) {
        // Switching provider or endpoint invalidates the previous model list so
        // models from another server are never shown as available here.
        m_lastContextKey = contextKey;
        m_lastSuccessRequestKey.clear();
        m_lastSuccessMs = 0;
        setAvailableModels(QStringList());
        setLastDetectedTime(QString());
    }
    setError("");
    setLastDetectFailed(false);

    if (!ProviderDefaults::isOllamaProvider(normalizedProvider) && !ProviderDefaults::isPlausibleApiKey(apiKey)) {
        m_lastSuccessRequestKey.clear();
        m_lastSuccessMs = 0;
        setLastDetectFailed(!m_availableModels.isEmpty());
        setError(ProviderDefaults::apiKeyErrorMessage());
        setIsDetecting(false);
        return;
    }

    setIsDetecting(true);

    auto request = ProviderRequest::json(ProviderEndpointBuilder::buildModelListUrl(apiServer, normalizedProvider),
                                         normalizedProvider, apiKey);
    request.setTransferTimeout(kTransferTimeoutMs);

    m_reply = m_networkManager->get(request);
    QNetworkReply* currentReply = m_reply;
    m_overallTimeout->start();
    connect(currentReply, &QNetworkReply::finished, this, [this, currentReply, normalizedProvider, requestKey]() {
        if (m_reply != currentReply) {
            currentReply->deleteLater();
            return;
        }
        m_overallTimeout->stop();
        m_reply = nullptr;

        const QByteArray response = currentReply->readAll();
        QString parseError;
        const QStringList models = parseModelList(response, normalizedProvider, &parseError);

        if (currentReply->error() == QNetworkReply::NoError) {
            if (!models.isEmpty()) {
                m_lastSuccessRequestKey = requestKey;
                m_lastSuccessMs = QDateTime::currentMSecsSinceEpoch();
                setAvailableModels(models);
                setLastDetectedTime(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")));
                setLastDetectFailed(false);
                setError("");
            } else if (!parseError.isEmpty()) {
                // Keep the last successful list for the same provider/server.
                m_lastSuccessMs = 0;
                setLastDetectFailed(true);
                setError(parseError);
            } else {
                m_lastSuccessMs = 0;
                setAvailableModels(QStringList());
                setLastDetectedTime(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm")));
                setLastDetectFailed(false);
                setError("No models found");
            }
        } else if (currentReply->error() == QNetworkReply::OperationCanceledError) {
            // A canceled reply cannot reach finished via cancelCurrentRequest()
            // (it disconnects the reply first), so this can only be the 15s
            // transfer timeout or the 30s overall cap. Both record a message;
            // only fall back when none is present.
            m_lastSuccessMs = 0;
            setLastDetectFailed(true);
            if (m_error.isEmpty()) {
                setError(QStringLiteral("Model detection timed out: no data from the server"));
            }
        } else {
            // Prefer the server's own payload message; otherwise reuse the
            // shared, translatable network-error mapping (identical wording to
            // the translation pipeline). Keep the previous list for this server.
            m_lastSuccessMs = 0;
            setLastDetectFailed(true);
            setError(parseError.isEmpty() ? NetworkErrorMapper::messageFor(currentReply->error())
                                          : parseError);
        }

        // Emit isDetectingChanged(false) last so QML handlers observe the final
        // availableModels, error, and lastDetectFailed state consistently.
        setIsDetecting(false);
        currentReply->deleteLater();
    });
}

void ModelDiscoveryService::cancelCurrentRequest()
{
    if (!m_reply) {
        return;
    }

    QNetworkReply* reply = m_reply;
    m_reply = nullptr;
    m_overallTimeout->stop();
    disconnect(reply, nullptr, this, nullptr);
    reply->abort();
    reply->deleteLater();
    setIsDetecting(false);
}

void ModelDiscoveryService::setAvailableModels(const QStringList& availableModels)
{
    if (m_availableModels == availableModels) {
        return;
    }
    m_availableModels = availableModels;
    emit availableModelsChanged();
}

void ModelDiscoveryService::setIsDetecting(bool isDetecting)
{
    if (m_isDetecting == isDetecting) {
        return;
    }
    m_isDetecting = isDetecting;
    emit isDetectingChanged();
}

void ModelDiscoveryService::setError(const QString& error)
{
    if (m_error == error) {
        return;
    }
    m_error = error;
    emit errorChanged();
}

void ModelDiscoveryService::setLastDetectedTime(const QString& time)
{
    if (m_lastDetectedTime == time) {
        return;
    }
    m_lastDetectedTime = time;
    emit lastDetectedTimeChanged();
}

void ModelDiscoveryService::setLastDetectFailed(bool failed)
{
    if (m_lastDetectFailed == failed) {
        return;
    }
    m_lastDetectFailed = failed;
    emit lastDetectFailedChanged();
}

QStringList ModelDiscoveryService::parseModelList(const QByteArray& data, const QString& provider, QString* errorMessage) const
{
    QStringList models;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (doc.isNull() || !doc.isObject()) {
        if (errorMessage) {
            *errorMessage = parseError.errorString();
        }
        return models;
    }

    const QJsonObject obj = doc.object();
    if (obj.contains("error")) {
        if (errorMessage) {
            *errorMessage = ApiError::messageFromValue(obj.value("error"), QStringLiteral("Failed to detect models"));
        }
        return models;
    }

    const QJsonArray modelArray = ProviderDefaults::isOllamaProvider(provider) ? obj.value("models").toArray() : obj.value("data").toArray();
    for (const QJsonValue& value : modelArray) {
        const QJsonObject modelObj = value.toObject();
        const QString id = ProviderDefaults::isOllamaProvider(provider) ? modelObj.value("name").toString() : modelObj.value("id").toString();
        if (!id.isEmpty() && !models.contains(id)) {
            models.append(id);
        }
    }

    std::sort(models.begin(), models.end(), [](const QString& a, const QString& b) {
        return QString::localeAwareCompare(a, b) < 0;
    });
    return models;
}
