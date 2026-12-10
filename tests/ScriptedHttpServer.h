#ifndef SCRIPTED_HTTP_SERVER_H
#define SCRIPTED_HTTP_SERVER_H

#include <QHash>
#include <QList>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

struct ScriptedResponse {
    int statusCode = 200;
    QByteArray reason = "OK";
    QByteArray contentType = "text/event-stream";
    QByteArray body;
    // Hold this connection until the client aborts or finishPending is called.
    bool hang = false;
    QByteArray redirectLocation;
};

// One request per connection. Record it before sending its scripted response,
// so a test can observe a pending request and control exactly when it finishes.
class FakeChatServer : public QObject
{
public:
    QList<ScriptedResponse> responses;
    QList<QByteArray> receivedBodies;
    QList<QByteArray> receivedHeaders;

    bool start()
    {
        connect(&m_server, &QTcpServer::newConnection, this, [this]() {
            QTcpSocket* socket = m_server.nextPendingConnection();
            socket->setParent(this);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket]() { feed(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
        });
        return m_server.listen(QHostAddress::LocalHost, 0);
    }

    int port() const { return static_cast<int>(m_server.serverPort()); }

    bool finishPending(const ScriptedResponse& response)
    {
        QTcpSocket* socket = m_pending.data();
        m_pending.clear();
        if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
            return false;
        }
        send(socket, response);
        return true;
    }

private:
    static void send(QTcpSocket* socket, const ScriptedResponse& response)
    {
        const QByteArray head = "HTTP/1.1 " + QByteArray::number(response.statusCode) + " " + response.reason
            + "\r\nContent-Type: " + response.contentType
            + "\r\nContent-Length: " + QByteArray::number(response.body.size())
            + (response.redirectLocation.isEmpty() ? QByteArray() : "\r\nLocation: " + response.redirectLocation)
            + "\r\nConnection: close\r\n\r\n";
        socket->write(head + response.body);
        socket->flush();
        socket->disconnectFromHost();
    }

    void feed(QTcpSocket* socket)
    {
        QByteArray& buffer = m_buffers[socket];
        buffer += socket->readAll();
        const int headerEnd = buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0) {
            return;
        }
        const QByteArray header = buffer.left(headerEnd);
        int contentLength = 0;
        const QList<QByteArray> lines = header.split('\n');
        for (const QByteArray& line : lines) {
            const QByteArray trimmed = line.trimmed();
            if (trimmed.toLower().startsWith("content-length:")) {
                contentLength = trimmed.mid(15).trimmed().toInt();
            }
        }
        if (buffer.size() < headerEnd + 4 + contentLength) {
            return;
        }

        const qsizetype index = receivedBodies.size();
        receivedHeaders.push_back(header);
        receivedBodies.push_back(buffer.mid(headerEnd + 4, contentLength));
        m_buffers.remove(socket);
        if (index >= responses.size()) {
            socket->disconnectFromHost();
            return;
        }
        const ScriptedResponse& response = responses.at(index);
        if (response.hang) {
            m_pending = socket;
        } else {
            send(socket, response);
        }
    }

    QTcpServer m_server;
    QHash<QTcpSocket*, QByteArray> m_buffers;
    QPointer<QTcpSocket> m_pending;
};

#endif // SCRIPTED_HTTP_SERVER_H
