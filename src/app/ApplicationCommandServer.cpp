#include "app/ApplicationCommandServer.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QStringList>
#include <QEventLoop>
#include <QLocalSocket>
#include <QLockFile>
#include <QStandardPaths>
#include <QThread>

namespace {
constexpr int kStartupTimeoutMs = 1500;
constexpr qsizetype kMaximumCommandBytes = 4096;

enum class ForwardResult { Sent, NoListener, AccessDenied, Failed };

ForwardResult forward(const QString& name, const QByteArray& payload, QDeadlineTimer deadline, QString& error)
{
    QLocalSocket socket;
    socket.connectToServer(name, QIODevice::WriteOnly);
    if (!socket.waitForConnected(static_cast<int>(deadline.remainingTime()))) {
        error = QStringLiteral("Cannot connect to %1: %2").arg(name, socket.errorString());
        switch (socket.error()) {
        case QLocalSocket::ServerNotFoundError:
        case QLocalSocket::ConnectionRefusedError:
            return ForwardResult::NoListener;
        case QLocalSocket::SocketAccessError:
            return ForwardResult::AccessDenied;
        default:
            // A timeout or resource error doesn't prove a stale endpoint.
            return ForwardResult::Failed;
        }
    }

    // Once connected, don't retry on failure: the peer may have received it.
    if (socket.write(payload) != payload.size()) {
        error = QStringLiteral("Cannot write to %1: %2").arg(name, socket.errorString());
        return ForwardResult::Failed;
    }
    // Windows dispatches overlapped named-pipe write completions as events.
    while (socket.bytesToWrite() > 0 && !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        if (socket.bytesToWrite() > 0) {
            QThread::msleep(1);
        }
    }
    if (socket.bytesToWrite() > 0) {
        error = QStringLiteral("Timed out writing to %1").arg(name);
        return ForwardResult::Failed;
    }
    socket.disconnectFromServer();
    error.clear();
    return ForwardResult::Sent;
}
}

ApplicationCommandServer::ApplicationCommandServer(QObject* parent)
    : QObject(parent)
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &ApplicationCommandServer::acceptConnections);
}

ApplicationCommandServer::~ApplicationCommandServer()
{
    stop();
}

void ApplicationCommandServer::stop()
{
    // Close the listener before releasing the election lock so a newly
    // spawned process cannot connect to this exiting instance.
    for (auto it = m_buffers.cbegin(); it != m_buffers.cend(); ++it) {
        disconnect(it.key(), nullptr, this, nullptr);
    }
    m_buffers.clear();
    if (m_server.isListening()) {
        m_server.close();
    }
    if (m_lock) {
        m_lock->unlock();
        m_lock.reset();
    }
}

ApplicationCommandServer::StartupResult ApplicationCommandServer::startOrForward(
    const QString& command, const QString& baseName)
{
    QByteArray payload = command.trimmed().toUtf8();
    if (payload.isEmpty()) {
        m_errorString = QStringLiteral("The command is empty");
        return StartupResult::Failed;
    }
    payload += '\n';

    QString directory;
    QString legacyName = baseName;
#ifdef Q_OS_UNIX
    directory = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!directory.isEmpty()) {
        legacyName = QDir(directory).filePath(baseName);
    }
#endif
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    }
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        m_errorString = QStringLiteral("Cannot create per-user command directory: %1").arg(directory);
        return StartupResult::Failed;
    }
    const QString path = QDir(directory).filePath(baseName);
#ifdef Q_OS_WIN
    // Named pipes share a machine-wide namespace. Key the name by the same
    // per-user location as the lock (a filesystem path is not a pipe name).
    const QString name = baseName + '-' + QString::fromLatin1(QCryptographicHash::hash(
        path.toCaseFolded().toUtf8(), QCryptographicHash::Sha256).toHex());
#else
    const QString& name = path;
#endif
    auto lock = std::make_unique<QLockFile>(path + QStringLiteral(".lock"));
    lock->setStaleLockTime(0); // A dead PID is stale; a long-running owner is not.
    const QDeadlineTimer deadline(kStartupTimeoutMs);
    do {
        const bool elected = lock->tryLock();
        if (!elected && lock->error() != QLockFile::LockFailedError) {
            m_errorString = QStringLiteral("Cannot acquire instance lock: %1.lock").arg(path);
            return StartupResult::Failed;
        }

        // Also check when elected: older versions don't hold our lock.
        ForwardResult result = forward(name, payload, deadline, m_errorString);
        if (elected && result == ForwardResult::NoListener && name != legacyName) {
            result = forward(legacyName, payload, deadline, m_errorString);
            // The old unscoped pipe (or temp-dir socket) may belong to a
            // different user. We never remove it or bind at that legacy name.
            if (result == ForwardResult::AccessDenied) {
                result = ForwardResult::NoListener;
            }
        }
        if (result == ForwardResult::Sent) {
            return StartupResult::Forwarded;
        }
        if (result != ForwardResult::NoListener) {
            return StartupResult::Failed;
        }
        if (elected) {
            if (!m_server.listen(name)) {
                if (m_server.serverError() != QAbstractSocket::AddressInUseError
                    || !QLocalServer::removeServer(name) || !m_server.listen(name)) {
                    m_errorString = m_server.errorString();
                    return StartupResult::Failed;
                }
            }
            m_lock = std::move(lock);
            m_errorString.clear();
            return StartupResult::Listening;
        }
        // The winner may be between acquiring its lock and listen(). Retry
        // both operations so an owner that dies here doesn't strand us either.
        QThread::msleep(qMin<qint64>(10, deadline.remainingTime()));
    } while (!deadline.hasExpired());
    return StartupResult::Failed;
}

QString ApplicationCommandServer::errorString() const
{
    return m_errorString;
}

void ApplicationCommandServer::acceptConnections()
{
    while (QLocalSocket* socket = m_server.nextPendingConnection()) {
        m_buffers.insert(socket, QByteArray());
        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
            readFromClient(socket);
        });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket]() {
            finishClient(socket);
        });
    }
}

void ApplicationCommandServer::readFromClient(QLocalSocket* socket)
{
    if (!socket || !m_buffers.contains(socket)) {
        return;
    }

    const auto it = m_buffers.find(socket);
    if (it == m_buffers.end()) {
        return;
    }

    QByteArray& buffer = it.value();
    buffer += socket->readAll();
    if (buffer.size() > kMaximumCommandBytes) {
        buffer.clear();
        socket->disconnectFromServer();
        return;
    }

    // Collect first, emit afterwards: a slot connected to commandReceived may
    // disconnect the client, which re-enters finishClient() and removes this
    // entry from m_buffers — touching `buffer` after that would be a
    // use-after-free.
    QStringList commands;
    qsizetype newline = -1;
    while ((newline = buffer.indexOf('\n')) >= 0) {
        const QString command = QString::fromUtf8(buffer.first(newline)).trimmed();
        buffer.remove(0, newline + 1);
        if (!command.isEmpty()) {
            commands << command;
        }
    }
    for (const QString& command : commands) {
        emit commandReceived(command);
    }
}

void ApplicationCommandServer::finishClient(QLocalSocket* socket)
{
    if (!socket) {
        return;
    }

    readFromClient(socket);
    const QString trailingCommand = QString::fromUtf8(m_buffers.take(socket)).trimmed();
    if (!trailingCommand.isEmpty()) {
        emit commandReceived(trailingCommand);
    }
    socket->deleteLater();
}
