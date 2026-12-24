// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <vector>

#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonObject>
#include <QObject>
#include <QPoint>
#include <QString>
#include <QStringList>
#include <QVector>

#include "RdpSetup.h"

namespace PlasmaQoL {

class RdpRelay;
class RdpServerProcess;

struct RdpMonitor {
    QString name;
    int index = 0; ///< Position in the list the RDP server chooses from
    QPoint position;
};

/// Runs one RDP server per monitor, reachable only from this PC, and connects viewers to them through relays.
/// The server itself can't change monitors while someone is connected.
class RdpSwitch : public QObject {
    Q_OBJECT

  public:
    struct Options {
        QString configDir;
        QHostAddress address = QHostAddress::Any;
        quint16 port = 3389;
        QString serverProgram = QStringLiteral("krdpserver");
        QStringList serverArguments;
    };

    explicit RdpSwitch(Options options, QObject* parent = nullptr);
    ~RdpSwitch() override;

    /// Returns false if the port is not available.
    bool start(const QVector<RdpMonitor>& monitors);
    void setMonitors(QVector<RdpMonitor> monitors);

    /// Move everyone who is connected to another monitor. Does nothing while every monitor has its own port.
    bool showMonitor(const QString& name);
    /// The monitor to the right of the current one, or the leftmost after the last.
    bool showNextMonitor();
    /// Read the setup file again. Nobody is disconnected unless their port now shows another monitor.
    void reload();

    QJsonObject state() const;

  Q_SIGNALS:
    void changed();
    /// The server keeps failing right after its start.
    void failed();

  private:
    struct PublicPort {
        std::unique_ptr<RdpRelay> relay;
        QString monitor;
    };

    void update();
    void updateServers();
    void updatePorts();
    void stopUnusedServers();
    void onServerExit(RdpServerProcess* server);
    /// The chosen monitor, or the leftmost one while that is not connected.
    QString shownMonitor() const;
    quint16 localPortFor(const QString& monitor) const;
    quint16 freeLocalPort() const;

    Options m_options;
    RdpSetup m_setup;
    QVector<RdpMonitor> m_monitors; ///< From left to right
    std::vector<std::unique_ptr<RdpServerProcess>> m_servers;
    std::vector<PublicPort> m_ports;
    int m_failedStarts = 0;
    QElapsedTimer m_lastFailure;
};

} // namespace PlasmaQoL
