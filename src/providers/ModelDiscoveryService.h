#ifndef MODEL_DISCOVERY_SERVICE_H
#define MODEL_DISCOVERY_SERVICE_H

#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QStringList>

class QTimer;

class ModelDiscoveryService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QStringList availableModels READ availableModels NOTIFY availableModelsChanged)
    Q_PROPERTY(bool isDetecting READ isDetecting NOTIFY isDetectingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(QString lastDetectedTime READ lastDetectedTime NOTIFY lastDetectedTimeChanged)
    Q_PROPERTY(bool lastDetectFailed READ lastDetectFailed NOTIFY lastDetectFailedChanged)

public:
    explicit ModelDiscoveryService(QObject* parent = nullptr);

    QStringList availableModels() const;
    bool isDetecting() const;
    QString error() const;
    QString lastDetectedTime() const;
    bool lastDetectFailed() const;

    Q_INVOKABLE void detectModels(QString apiServer, QString apiKey, QString provider);
    Q_INVOKABLE bool isFresh(QString apiServer, QString apiKey, QString provider, int maxAgeMs = 300000) const;

signals:
    void availableModelsChanged();
    void isDetectingChanged();
    void errorChanged();
    void lastDetectedTimeChanged();
    void lastDetectFailedChanged();

private:
    void cancelCurrentRequest();
    void setAvailableModels(const QStringList& availableModels);
    void setIsDetecting(bool isDetecting);
    void setError(const QString& error);
    void setLastDetectedTime(const QString& time);
    void setLastDetectFailed(bool failed);
    QStringList parseModelList(const QByteArray& data, const QString& provider, QString* errorMessage) const;

    QNetworkAccessManager* m_networkManager;
    QNetworkReply* m_reply;
    // Absolute cap per detection (the 15s transfer timeout only covers
    // inactivity, so a slow-but-steady server could keep it alive forever).
    QTimer* m_overallTimeout;
    QStringList m_availableModels;
    bool m_isDetecting;
    QString m_error;
    QString m_lastDetectedTime;
    bool m_lastDetectFailed = false;
    QString m_lastContextKey;
    QString m_lastSuccessRequestKey;
    qint64 m_lastSuccessMs = 0;
};

#endif // MODEL_DISCOVERY_SERVICE_H
