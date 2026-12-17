#include "SingleInstance.h"

#include "Foreground.h"
#include "model/InstanceMessage.h"
#include "model/TestMode.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>

#include <memory>

namespace {
constexpr int TimeoutMs = 1000;
} // namespace

SingleInstance::SingleInstance(QObject *parent)
    : QObject(parent)
{
    // Per user: the home path is unique per account on both platforms. A test copy adds its
    // folder, so it runs beside the installed one (and a second start of it still finds it).
    const QString key = QDir::homePath() + TestMode::instanceKey();
    const QByteArray hash =
        QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
    m_name = QStringLiteral("favdir-") + QString::fromLatin1(hash);
}

bool SingleInstance::start(const QByteArray &message)
{
    {
        QLocalSocket socket;
        socket.connectToServer(m_name);
        if (socket.waitForConnected(TimeoutMs)) {
            Foreground::allowOtherProcess();
            socket.write(message);
            socket.waitForBytesWritten(TimeoutMs);
            socket.disconnectFromServer();
            return false;
        }
    }

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(m_name)) {
        // A crashed instance can leave a stale socket file behind on macOS.
        QLocalServer::removeServer(m_name);
        m_server->listen(m_name);
    }
    connect(m_server, &QLocalServer::newConnection, this, [this] {
        while (QLocalSocket *socket = m_server->nextPendingConnection()) {
            // The sender closes the connection once it has written; a line may come in parts.
            auto buffer = std::make_shared<QByteArray>();
            connect(socket, &QLocalSocket::readyRead, this, [this, socket, buffer] {
                buffer->append(socket->readAll());
                for (const InstanceMessage::Command &command : InstanceMessage::take(buffer.get())) {
                    if (command.kind == InstanceMessage::Command::Kind::Select)
                        emit selectRequested(command.path);
                    else
                        emit showRequested();
                }
            });
            connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
    return true;
}
