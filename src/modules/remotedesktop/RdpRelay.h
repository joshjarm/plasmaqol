// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTcpServer>

namespace PlasmaQoL {

class RdpRelayConnection;

/// Listens on a public port and passes each connection on to a server on this PC. Which server that is can change at
/// any time. The data stays encrypted between the viewer and the server, so the relay cannot read it.
class RdpRelay : public QObject {
    Q_OBJECT

  public:
    explicit RdpRelay(QObject* parent = nullptr);

    bool listen(const QHostAddress& address, quint16 port);
    quint16 port() const { return m_server.serverPort(); }

    /// The local port for connections from now on. Existing ones stay where they are.
    void setTarget(quint16 port) { m_target = port; }
    quint16 target() const { return m_target; }
    /// Cut all connections like a network failure would, so that viewers connect again by themselves.
    void dropConnections();

    /// Addresses of the viewers that see a screen. Leaves out connections that got no further than signing in.
    QStringList viewers() const;
    bool hasConnectionTo(quint16 target) const;

  Q_SIGNALS:
    /// A viewer appeared or a connection ended.
    void connectionsChanged();

  private:
    void accept();

    QTcpServer m_server;
    QList<RdpRelayConnection*> m_connections;
    quint16 m_target = 0;
};

} // namespace PlasmaQoL
