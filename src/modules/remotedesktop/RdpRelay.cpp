// SPDX-License-Identifier: GPL-3.0-or-later

#include "RdpRelay.h"

#include <algorithm>
#include <sys/socket.h>

#include <QElapsedTimer>
#include <QTcpSocket>
#include <QTimer>

namespace PlasmaQoL {

namespace {

// The server lowers the picture quality when it notices a slow connection. Large buffers here would hide that from it.
constexpr qint64 kBufferBytes = qint64{256} * 1024;
constexpr qint64 kChunkBytes = qint64{64} * 1024;
// More than the encryption handshake and a refused sign-in need, less than the picture of an empty desktop
constexpr qint64 kPictureBytes = qint64{8} * 1024;
constexpr int kServerStartMs = 8000;
constexpr int kRetryMs = 100;
constexpr int kFlushMs = 3000;

QString readableAddress(const QHostAddress& address) {
    bool isIpv4 = false;
    const quint32 ipv4 = address.toIPv4Address(&isIpv4);
    return (isIpv4 ? QHostAddress(ipv4) : address).toString();
}

} // namespace

class RdpRelayConnection : public QObject {
    Q_OBJECT

  public:
    RdpRelayConnection(QTcpSocket* viewer, RdpRelay* relay)
        : QObject(relay), m_relay(relay), m_viewer(viewer), m_server(new QTcpSocket(this)),
          m_address(readableAddress(viewer->peerAddress())) {
        m_viewer->setParent(this);
        for (QTcpSocket* socket : {m_viewer, m_server}) {
            socket->setReadBufferSize(kBufferBytes);
        }
        m_viewer->setSocketOption(QAbstractSocket::LowDelayOption, 1);

        connect(m_viewer, &QTcpSocket::readyRead, this, &RdpRelayConnection::toServer);
        connect(m_server, &QTcpSocket::bytesWritten, this, &RdpRelayConnection::toServer);
        connect(m_server, &QTcpSocket::readyRead, this, &RdpRelayConnection::toViewer);
        connect(m_viewer, &QTcpSocket::bytesWritten, this, &RdpRelayConnection::toViewer);

        connect(m_server, &QTcpSocket::connected, this, [this] {
            m_server->setSocketOption(QAbstractSocket::LowDelayOption, 1);
            m_server->setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, kBufferBytes);
            m_wasConnected = true;
            toServer();
        });
        connect(m_server, &QTcpSocket::errorOccurred, this, &RdpRelayConnection::onServerError);
        connect(m_server, &QTcpSocket::disconnected, this, [this] {
            // Pass on what the server said last, such as why it refuses the connection
            m_viewer->write(m_server->readAll());
            m_viewer->disconnectFromHost();
            QTimer::singleShot(kFlushMs, this, &RdpRelayConnection::ended);
        });
        connect(m_viewer, &QTcpSocket::disconnected, this, &RdpRelayConnection::ended);

        m_waiting.start();
        connectToServer();
    }

    quint16 target() const { return m_target; }
    QString address() const { return m_address; }
    bool showsPicture() const { return m_sentBytes > kPictureBytes; }

    void drop() {
        // Without this the viewer would see a normal end of the session and close
        constexpr linger resetAtOnce{.l_onoff = 1, .l_linger = 0};
        setsockopt(static_cast<int>(m_viewer->socketDescriptor()), SOL_SOCKET, SO_LINGER, &resetAtOnce,
                   sizeof resetAtOnce);
        disconnect(m_viewer, nullptr, this, nullptr);
        disconnect(m_server, nullptr, this, nullptr);
        m_viewer->abort();
        m_server->abort();
    }

  Q_SIGNALS:
    void pictureShown();
    void ended();

  private:
    void connectToServer() {
        m_target = m_relay->target();
        m_server->connectToHost(QHostAddress(QHostAddress::LocalHost), m_target);
    }

    void onServerError() {
        if (m_wasConnected) {
            return; // `disconnected` follows
        }
        if (m_waiting.elapsed() < kServerStartMs) { // It may still be starting, or be about to be replaced
            QTimer::singleShot(kRetryMs, this, &RdpRelayConnection::connectToServer);
        } else {
            Q_EMIT ended();
        }
    }

    static qint64 pump(QTcpSocket& from, QTcpSocket& to) {
        qint64 moved = 0;
        while (from.bytesAvailable() > 0 && to.state() == QAbstractSocket::ConnectedState &&
               to.bytesToWrite() < kBufferBytes) {
            moved += to.write(from.read(kChunkBytes));
        }
        return moved;
    }

    void toServer() { pump(*m_viewer, *m_server); }

    void toViewer() {
        const bool shown = showsPicture();
        m_sentBytes += pump(*m_server, *m_viewer);
        if (!shown && showsPicture()) {
            Q_EMIT pictureShown();
        }
    }

    RdpRelay* m_relay;
    QTcpSocket* m_viewer;
    QTcpSocket* m_server;
    quint16 m_target = 0;
    QString m_address;
    QElapsedTimer m_waiting;
    bool m_wasConnected = false;
    qint64 m_sentBytes = 0;
};

RdpRelay::RdpRelay(QObject* parent) : QObject(parent) {
    connect(&m_server, &QTcpServer::newConnection, this, &RdpRelay::accept);
}

bool RdpRelay::listen(const QHostAddress& address, quint16 port) {
    return m_server.listen(address, port);
}

void RdpRelay::accept() {
    while (QTcpSocket* viewer = m_server.nextPendingConnection()) {
        auto* connection = new RdpRelayConnection(viewer, this);
        m_connections.append(connection);
        connect(connection, &RdpRelayConnection::pictureShown, this, &RdpRelay::connectionsChanged);
        connect(connection, &RdpRelayConnection::ended, this, [this, connection] {
            if (m_connections.removeOne(connection)) {
                connection->deleteLater();
                Q_EMIT connectionsChanged();
            }
        });
    }
}

void RdpRelay::dropConnections() {
    if (m_connections.isEmpty()) {
        return;
    }
    for (RdpRelayConnection* connection : std::exchange(m_connections, {})) {
        connection->drop();
        connection->deleteLater();
    }
    Q_EMIT connectionsChanged();
}

QStringList RdpRelay::viewers() const {
    QStringList addresses;
    for (const RdpRelayConnection* connection : m_connections) {
        if (connection->showsPicture()) {
            addresses.append(connection->address());
        }
    }
    return addresses;
}

bool RdpRelay::hasConnectionTo(quint16 target) const {
    return std::ranges::any_of(m_connections, [target](const RdpRelayConnection* c) { return c->target() == target; });
}

} // namespace PlasmaQoL

#include "RdpRelay.moc"
