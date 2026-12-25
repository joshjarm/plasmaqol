// SPDX-License-Identifier: GPL-3.0-or-later

#include "RdpSwitch.h"

#include <algorithm>
#include <csignal>
#include <sys/prctl.h>

#include <QElapsedTimer>
#include <QJsonArray>
#include <QProcess>
#include <QTcpServer>
#include <QTimer>

#include "RdpRelay.h"

namespace PlasmaQoL {

namespace {

constexpr int kStopMs = 2000;
constexpr int kRestartMs = 1000;
constexpr int kQuickExitMs = 5000;
constexpr int kForgetFailuresMs = 60000;
constexpr int kMaxFailedStarts = 5;

} // namespace

class RdpServerProcess {
  public:
    RdpServerProcess(QString monitor, int index) : m_monitor(std::move(monitor)), m_index(index) {
        m_process.setProcessChannelMode(QProcess::ForwardedChannels);
        m_process.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });
    }
    ~RdpServerProcess() {
        m_process.disconnect();
        if (m_process.state() != QProcess::NotRunning) {
            m_process.terminate();
            if (!m_process.waitForFinished(kStopMs)) {
                m_process.kill();
                m_process.waitForFinished(kStopMs);
            }
        }
    }
    Q_DISABLE_COPY_MOVE(RdpServerProcess)

    void start(const QString& program, QStringList arguments, quint16 port) {
        m_port = port;
        arguments << QStringLiteral("--address") << QStringLiteral("127.0.0.1") << QStringLiteral("--port")
                  << QString::number(port) << QStringLiteral("--monitor") << QString::number(m_index);
        m_running.start();
        m_process.start(program, arguments);
    }

    const QString& monitor() const { return m_monitor; }
    int index() const { return m_index; }
    quint16 port() const { return m_port; }
    QProcess& process() { return m_process; }
    bool exitedQuickly() const { return m_running.elapsed() < kQuickExitMs; }

    /// Replaced by another server or without a monitor, but someone may still be connected to it
    bool retired = false;

  private:
    QString m_monitor;
    int m_index;
    quint16 m_port = 0;
    QElapsedTimer m_running;
    QProcess m_process;
};

RdpSwitch::RdpSwitch(Options options, QObject* parent)
    : QObject(parent), m_options(std::move(options)), m_setup(RdpSetupIO::load(m_options.configDir)) {}

RdpSwitch::~RdpSwitch() = default;

bool RdpSwitch::start(const QVector<RdpMonitor>& monitors) {
    auto relay = std::make_unique<RdpRelay>();
    if (!relay->listen(m_options.address, m_options.port)) {
        return false;
    }
    connect(relay.get(), &RdpRelay::connectionsChanged, this, &RdpSwitch::stopUnusedServers);
    m_ports.push_back({.relay = std::move(relay), .monitor = {}});
    setMonitors(monitors);
    return true;
}

void RdpSwitch::setMonitors(QVector<RdpMonitor> monitors) {
    std::ranges::sort(monitors, [](const RdpMonitor& a, const RdpMonitor& b) {
        return std::pair(a.position.x(), a.position.y()) < std::pair(b.position.x(), b.position.y());
    });
    m_monitors = std::move(monitors);
    update();
}

bool RdpSwitch::showMonitor(const QString& name) {
    if (m_setup.mode == RdpSetup::Mode::EachMonitor ||
        std::ranges::none_of(m_monitors, [&name](const RdpMonitor& m) { return m.name == name; })) {
        return false;
    }
    m_setup.monitor = name;
    RdpSetupIO::save(m_options.configDir, m_setup); // The swap still works if this fails, just not after a restart
    update();
    return true;
}

bool RdpSwitch::showNextMonitor() {
    if (m_monitors.isEmpty()) {
        return false;
    }
    const QString shown = shownMonitor();
    const auto current = std::ranges::find_if(m_monitors, [&shown](const RdpMonitor& m) { return m.name == shown; });
    const auto next = (current - m_monitors.begin() + 1) % m_monitors.size();
    return showMonitor(m_monitors.at(next).name);
}

void RdpSwitch::reload() {
    m_setup = RdpSetupIO::load(m_options.configDir);
    update();
}

QJsonObject RdpSwitch::state() const {
    QJsonArray ports;
    for (const PublicPort& port : m_ports) {
        ports.append(QJsonObject{
            {QStringLiteral("port"), port.relay->port()},
            {QStringLiteral("monitor"), port.monitor},
            {QStringLiteral("viewers"), QJsonArray::fromStringList(port.relay->viewers())},
        });
    }
    return {
        {QStringLiteral("mode"), RdpSetupIO::modeId(m_setup.mode)},
        {QStringLiteral("ports"), ports},
    };
}

void RdpSwitch::update() {
    updateServers();
    updatePorts();
    stopUnusedServers();
}

void RdpSwitch::updateServers() {
    // The server looks up its monitor by number each time someone connects. When a monitor comes or goes, the same
    // number can mean another one, so those servers have to be replaced.
    for (const auto& server : m_servers) {
        server->retired = server->retired || std::ranges::none_of(m_monitors, [&server](const RdpMonitor& monitor) {
                              return monitor.name == server->monitor() && monitor.index == server->index();
                          });
    }
    for (const RdpMonitor& monitor : std::as_const(m_monitors)) {
        if (std::ranges::any_of(m_servers,
                                [&monitor](const auto& s) { return !s->retired && s->monitor() == monitor.name; })) {
            continue;
        }
        auto server = std::make_unique<RdpServerProcess>(monitor.name, monitor.index);
        RdpServerProcess* const raw = server.get();
        connect(&raw->process(), &QProcess::finished, this, [this, raw] { onServerExit(raw); });
        connect(&raw->process(), &QProcess::errorOccurred, this, [this, raw](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) { // `finished` does not follow
                onServerExit(raw);
            }
        });
        m_servers.push_back(std::move(server));
        raw->start(m_options.serverProgram, m_options.serverArguments, freeLocalPort());
    }
}

void RdpSwitch::updatePorts() {
    const bool each = m_setup.mode == RdpSetup::Mode::EachMonitor;
    const auto wanted = static_cast<std::size_t>(each ? std::max<qsizetype>(m_monitors.size(), 1) : 1);
    while (m_ports.size() > wanted) {
        m_ports.back().relay->dropConnections();
        m_ports.pop_back();
    }
    while (m_ports.size() < wanted) {
        // A port that another program uses stays in the list without listening, and the page shows it as unavailable
        auto relay = std::make_unique<RdpRelay>();
        relay->listen(m_options.address, static_cast<quint16>(m_options.port + m_ports.size()));
        connect(relay.get(), &RdpRelay::connectionsChanged, this, &RdpSwitch::stopUnusedServers);
        m_ports.push_back({.relay = std::move(relay), .monitor = {}});
    }

    for (std::size_t i = 0; i < m_ports.size(); ++i) {
        PublicPort& port = m_ports.at(i);
        const QString monitor = each ? m_monitors.value(static_cast<qsizetype>(i)).name : shownMonitor();
        port.relay->setTarget(localPortFor(monitor));
        if (port.monitor != monitor) {
            port.monitor = monitor;
            port.relay->dropConnections();
        }
    }
}

void RdpSwitch::stopUnusedServers() {
    std::erase_if(m_servers, [this](const auto& server) {
        return server->retired && std::ranges::none_of(m_ports, [&server](const PublicPort& port) {
                   return port.relay->hasConnectionTo(server->port());
               });
    });
    Q_EMIT changed();
}

void RdpSwitch::onServerExit(RdpServerProcess* server) {
    if (server->retired) {
        QTimer::singleShot(0, this, &RdpSwitch::stopUnusedServers);
        return;
    }
    const bool failedAgain = m_lastFailure.isValid() && m_lastFailure.elapsed() < kForgetFailuresMs;
    m_failedStarts = server->exitedQuickly() ? (failedAgain ? m_failedStarts : 0) + 1 : 0;
    m_lastFailure.start();
    if (m_failedStarts >= kMaxFailedStarts) {
        Q_EMIT failed();
        return;
    }
    // Crashed: replace it. Viewers were cut off and find the new one when they connect again.
    server->retired = true;
    QTimer::singleShot(server->exitedQuickly() ? kRestartMs : 0, this, &RdpSwitch::update);
}

QString RdpSwitch::shownMonitor() const {
    const bool connected =
        std::ranges::any_of(m_monitors, [this](const RdpMonitor& m) { return m.name == m_setup.monitor; });
    return connected ? m_setup.monitor : m_monitors.value(0).name;
}

quint16 RdpSwitch::localPortFor(const QString& monitor) const {
    const auto server =
        std::ranges::find_if(m_servers, [&monitor](const auto& s) { return !s->retired && s->monitor() == monitor; });
    return server == m_servers.end() ? 0 : (*server)->port();
}

quint16 RdpSwitch::freeLocalPort() const {
    quint16 port = 0;
    do {
        QTcpServer probe;
        probe.listen(QHostAddress::LocalHost);
        port = probe.serverPort();
    } while (port != 0 && std::ranges::any_of(m_servers, [port](const auto& s) { return s->port() == port; }));
    return port;
}

} // namespace PlasmaQoL
