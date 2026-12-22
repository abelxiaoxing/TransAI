#ifndef APPLICATION_COMMAND_SERVER_H
#define APPLICATION_COMMAND_SERVER_H

#include <QHash>
#include <QLocalServer>
#include <QObject>

#include <memory>

class QLockFile;
class QLocalSocket;

class ApplicationCommandServer : public QObject
{
    Q_OBJECT

public:
    explicit ApplicationCommandServer(QObject* parent = nullptr);
    ~ApplicationCommandServer() override;

    enum class StartupResult { Listening, Forwarded, Failed };

    // Elect the primary or deliver command to it. baseName identifies an
    // independent instance group; both its lock and listener are per user.
    StartupResult startOrForward(const QString& command,
                                 const QString& baseName = QStringLiteral("transai-command"));
    // Release the command listener and instance lock before handing off to a
    // freshly launched instance (e.g. self-update restart).
    Q_INVOKABLE void stop();
    QString errorString() const;

signals:
    void commandReceived(QString command);

private:
    void acceptConnections();
    void readFromClient(QLocalSocket* socket);
    void finishClient(QLocalSocket* socket);

    // Declared first so the listener closes before the election lock releases.
    std::unique_ptr<QLockFile> m_lock;
    QLocalServer m_server;
    QHash<QLocalSocket*, QByteArray> m_buffers;
    QString m_errorString;
};

#endif // APPLICATION_COMMAND_SERVER_H
