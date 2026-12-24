// SPDX-License-Identifier: GPL-3.0-or-later

#include "RemoteDesktopModule.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QScreen>
#include <QStandardPaths>

#include <KLocalizedString>

#include "KeyCapture.h"

namespace PlasmaQoL {

namespace {

constexpr int kSwitchStartMs = 10000;

QString systemdService() {
    return QStringLiteral("org.freedesktop.systemd1");
}

QString serverUnitPath() {
    return QStringLiteral("/org/freedesktop/systemd1/unit/app_2dorg_2ekde_2ekrdpserver_2eservice");
}

QDBusMessage systemdCall(const QString& method, const QVariantList& arguments = {}) {
    QDBusMessage msg = QDBusMessage::createMethodCall(systemdService(), QStringLiteral("/org/freedesktop/systemd1"),
                                                      QStringLiteral("org.freedesktop.systemd1.Manager"), method);
    msg.setArguments(arguments);
    return msg;
}

/// Run `then` with the finished call, unless `context` is gone by then.
void whenDone(const QDBusPendingCall& call, QObject* context,
              const std::function<void(const QDBusPendingCall&)>& then) {
    auto* watcher = new QDBusPendingCallWatcher(call, context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [then](QDBusPendingCallWatcher* done) {
        done->deleteLater();
        then(*done);
    });
}

} // namespace

RemoteDesktopModule::RemoteDesktopModule(QString configDir, QString switchProgram, bool useDbus, QObject* parent)
    : QObject(parent), m_configDir(std::move(configDir)), m_switchProgram(std::move(switchProgram)), m_useDbus(useDbus),
      m_installed(!QStandardPaths::findExecutable(QStringLiteral("krdpserver")).isEmpty()) {
    if (m_configDir.isEmpty()) {
        m_configDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    }
    if (m_switchProgram.isEmpty()) {
        m_switchProgram = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("plasmaqol-rdp"));
    }

    m_switchDeadline.setSingleShot(true);
    m_switchDeadline.setInterval(kSwitchStartMs);
    connect(&m_switchDeadline, &QTimer::timeout, this, &RemoteDesktopModule::giveUpOnSwitch);

    if (qGuiApp != nullptr) {
        connect(qGuiApp, &QGuiApplication::screenAdded, this, &RemoteDesktopModule::stateChanged);
        connect(qGuiApp, &QGuiApplication::screenRemoved, this, &RemoteDesktopModule::stateChanged);
    }

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        const QString switchService = QLatin1StringView(RdpSetupIO::kSwitchService);
        auto* switchWatcher =
            new QDBusServiceWatcher(switchService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
        connect(switchWatcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &RemoteDesktopModule::refreshSwitch);
        bus.connect(switchService, QLatin1StringView(RdpSetupIO::kSwitchPath),
                    QLatin1StringView(RdpSetupIO::kSwitchInterface), QStringLiteral("changed"), this,
                    SLOT(refreshSwitch()));
        bus.asyncCall(systemdCall(QStringLiteral("Subscribe"))); // systemd announces changes only to subscribers
        bus.connect(systemdService(), serverUnitPath(), QStringLiteral("org.freedesktop.DBus.Properties"),
                    QStringLiteral("PropertiesChanged"), this, SLOT(refreshServer()));
    }
    refresh();
}

void RemoteDesktopModule::refresh() {
    m_setup = RdpSetupIO::load(m_configDir);
    if (!QFileInfo::exists(RdpSetupIO::dropInPath(m_configDir))) {
        m_setup.mode = RdpSetup::Mode::Plasma;
    }
    refreshServer();
    refreshSwitch();
    Q_EMIT stateChanged();
}

void RemoteDesktopModule::refreshServer() {
    if (!m_useDbus) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(
        systemdService(), serverUnitPath(), QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
    msg << QStringLiteral("org.freedesktop.systemd1.Unit") << QStringLiteral("ActiveState");
    whenDone(QDBusConnection::sessionBus().asyncCall(msg), this, [this](const QDBusPendingCall& call) {
        const QDBusPendingReply<QDBusVariant> reply = call;
        const bool running = reply.isValid() && reply.value().variant().toString() == QLatin1StringView("active");
        if (running != m_serverRunning) {
            m_serverRunning = running;
            Q_EMIT stateChanged();
        }
    });
}

void RemoteDesktopModule::refreshSwitch() {
    if (!m_useDbus) {
        return;
    }
    const QDBusMessage msg = QDBusMessage::createMethodCall(
        QLatin1StringView(RdpSetupIO::kSwitchService), QLatin1StringView(RdpSetupIO::kSwitchPath),
        QLatin1StringView(RdpSetupIO::kSwitchInterface), QStringLiteral("state"));
    whenDone(QDBusConnection::sessionBus().asyncCall(msg), this, [this](const QDBusPendingCall& call) {
        const QDBusPendingReply<QString> reply = call;
        m_switchState = reply.isValid() ? QJsonDocument::fromJson(reply.value().toUtf8()).object() : QJsonObject();
        if (switchRunning() && m_switchDeadline.isActive()) {
            m_switchDeadline.stop();
            m_busy = false;
        }
        if (m_setup.mode != RdpSetup::Mode::Plasma) {
            m_setup.monitor = RdpSetupIO::load(m_configDir).monitor; // A swap saves it
        }
        Q_EMIT stateChanged();
    });
}

QVariantList RemoteDesktopModule::monitors() const {
    QList<QScreen*> screens = QGuiApplication::screens();
    std::ranges::sort(screens, [](const QScreen* a, const QScreen* b) {
        return std::pair(a->geometry().x(), a->geometry().y()) < std::pair(b->geometry().x(), b->geometry().y());
    });
    const bool preferredConnected =
        std::ranges::any_of(screens, [this](const QScreen* s) { return s->name() == m_setup.monitor; });
    const QJsonArray ports = m_switchState.value(QStringLiteral("ports")).toArray();
    const int firstPort = RdpSetupIO::listenPort(m_configDir);

    QVariantList list;
    for (qsizetype i = 0; i < screens.size(); ++i) {
        const QScreen* screen = screens.at(i);
        const QString name = screen->name();
        const QString model = screen->model().trimmed();

        // While the switch is off, this is what it is going to do
        bool shown =
            m_setup.mode != RdpSetup::Mode::OneMonitor || (preferredConnected ? name == m_setup.monitor : i == 0);
        int port = firstPort + (m_setup.mode == RdpSetup::Mode::EachMonitor ? static_cast<int>(i) : 0);
        QStringList viewers;
        if (switchRunning()) {
            const auto entry = std::ranges::find_if(ports, [&name](const QJsonValue& p) {
                return p.toObject().value(QStringLiteral("monitor")).toString() == name;
            });
            shown = entry != ports.end();
            port = shown ? (*entry).toObject().value(QStringLiteral("port")).toInt() : 0;
            viewers =
                shown ? (*entry).toObject().value(QStringLiteral("viewers")).toVariant().toStringList() : QStringList();
        }

        const QRect geometry = screen->geometry();
        list.append(QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("label"), model.isEmpty() ? i18n("Monitor %1", i + 1) : model},
            {QStringLiteral("x"), geometry.x()},
            {QStringLiteral("y"), geometry.y()},
            {QStringLiteral("width"), geometry.width()},
            {QStringLiteral("height"), geometry.height()},
            {QStringLiteral("shown"), shown},
            {QStringLiteral("port"), port},
            {QStringLiteral("viewers"), viewers},
        });
    }
    return list;
}

bool RemoteDesktopModule::needsRestart(const QString& mode) const {
    const bool switched = RdpSetupIO::modeFromId(mode) != RdpSetup::Mode::Plasma;
    return m_serverRunning && switched != switchRunning();
}

bool RemoteDesktopModule::writeSetup(const RdpSetup& setup) {
    const QString dropInPath = RdpSetupIO::dropInPath(m_configDir);
    if (setup.mode != RdpSetup::Mode::Plasma && !QFileInfo(m_switchProgram).isExecutable()) {
        Q_EMIT statusBannerRequested(
            i18n("%1 is missing. Install PlasmaQoL again to choose a monitor.", m_switchProgram), true);
        return false;
    }

    bool ok = RdpSetupIO::save(m_configDir, setup);
    if (ok && setup.mode == RdpSetup::Mode::Plasma) {
        ok = !QFileInfo::exists(dropInPath) || QFile::remove(dropInPath);
        QDir().rmdir(QFileInfo(dropInPath).path()); // Only succeeds if there are no other overrides
    } else if (ok) {
        const QByteArray content = RdpSetupIO::dropIn(m_switchProgram);
        QSaveFile file(dropInPath);
        ok = QDir().mkpath(QFileInfo(dropInPath).path()) && file.open(QIODevice::WriteOnly) &&
             file.write(content) == content.size() && file.commit();
    }
    if (!ok) {
        Q_EMIT statusBannerRequested(i18n("Could not save the setting in %1.", m_configDir), true);
        return false;
    }
    m_setup = setup;
    return true;
}

bool RemoteDesktopModule::setMode(const QString& mode, const QString& monitor) {
    RdpSetup setup = m_setup;
    setup.mode = RdpSetupIO::modeFromId(mode);
    if (!monitor.isEmpty()) {
        setup.monitor = monitor;
    } else if (setup.monitor.isEmpty() && QGuiApplication::primaryScreen() != nullptr) {
        setup.monitor = QGuiApplication::primaryScreen()->name();
    }
    const bool restart = needsRestart(mode);
    if (!writeSetup(setup)) {
        return false;
    }
    reloadSystemd([this, restart] {
        if (restart) {
            restartServer();
        } else if (switchRunning()) {
            callSwitch(QStringLiteral("reload"));
        }
    });
    Q_EMIT stateChanged();
    return true;
}

bool RemoteDesktopModule::showMonitor(const QString& name) {
    if (m_setup.mode != RdpSetup::Mode::OneMonitor) {
        return setMode(QStringLiteral("one"), name);
    }
    if (switchRunning()) {
        callSwitch(QStringLiteral("showMonitor"), {name});
        return true;
    }
    RdpSetup setup = m_setup;
    setup.monitor = name;
    const bool ok = writeSetup(setup);
    Q_EMIT stateChanged();
    return ok;
}

void RemoteDesktopModule::showNextMonitor() {
    callSwitch(QStringLiteral("showNextMonitor"));
}

void RemoteDesktopModule::setShortcut(const QString& keys) {
    callSwitch(QStringLiteral("setShortcut"), {keys}, [this, keys](bool ok) {
        if (!ok) {
            Q_EMIT statusBannerRequested(i18n("%1 is already used by something else.", keys), true);
        }
    });
}

QString RemoteDesktopModule::formatKeyEvent(int key, int modifiers) const {
    return portableKeySequence(key, modifiers);
}

void RemoteDesktopModule::openServerSettings() {
    if (!QProcess::startDetached(QStringLiteral("systemsettings"), {QStringLiteral("kcm_krdpserver")})) {
        Q_EMIT statusBannerRequested(i18n("Could not open System Settings."), true);
    }
}

void RemoteDesktopModule::callSwitch(const QString& method, const QVariantList& arguments,
                                     const std::function<void(bool)>& then) {
    if (!m_useDbus) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(QLatin1StringView(RdpSetupIO::kSwitchService),
                                                      QLatin1StringView(RdpSetupIO::kSwitchPath),
                                                      QLatin1StringView(RdpSetupIO::kSwitchInterface), method);
    msg.setArguments(arguments);
    whenDone(QDBusConnection::sessionBus().asyncCall(msg), this, [this, then](const QDBusPendingCall& call) {
        if (call.isError()) {
            Q_EMIT statusBannerRequested(i18n("The RDP server did not respond: %1", call.error().message()), true);
        } else if (then) {
            then(call.reply().arguments().value(0).toBool());
        }
    });
}

void RemoteDesktopModule::reloadSystemd(const std::function<void()>& then) {
    if (!m_useDbus) {
        return;
    }
    whenDone(QDBusConnection::sessionBus().asyncCall(systemdCall(QStringLiteral("Reload"))), this,
             [this, then](const QDBusPendingCall& call) {
                 if (call.isError()) {
                     Q_EMIT statusBannerRequested(i18n("Could not update the service: %1", call.error().message()),
                                                  true);
                 } else if (then) {
                     then();
                 }
             });
}

void RemoteDesktopModule::restartServer() {
    const bool expectSwitch = m_setup.mode != RdpSetup::Mode::Plasma;
    setBusy(true);
    QDBusConnection bus = QDBusConnection::sessionBus();
    const QString unit = QLatin1StringView(RdpSetupIO::kServerUnit);
    bus.asyncCall(systemdCall(QStringLiteral("ResetFailedUnit"), {unit})); // Lifts the limit on restarts in a row
    whenDone(bus.asyncCall(systemdCall(QStringLiteral("RestartUnit"), {unit, QStringLiteral("replace")})), this,
             [this, expectSwitch](const QDBusPendingCall& call) {
                 if (call.isError()) {
                     setBusy(false);
                     Q_EMIT statusBannerRequested(i18n("Could not restart the RDP server: %1", call.error().message()),
                                                  true);
                 } else if (expectSwitch) {
                     m_switchDeadline.start();
                 } else {
                     setBusy(false);
                 }
             });
}

void RemoteDesktopModule::giveUpOnSwitch() {
    // Someone may depend on this server to reach the PC, so go back to what worked
    RdpSetup setup = m_setup;
    setup.mode = RdpSetup::Mode::Plasma;
    if (writeSetup(setup)) {
        reloadSystemd([this] { restartServer(); });
    }
    Q_EMIT statusBannerRequested(
        i18n("The monitor switch did not start, so Plasma's own RDP server was started again."), true);
}

void RemoteDesktopModule::setBusy(bool busy) {
    if (busy != m_busy) {
        m_busy = busy;
        Q_EMIT stateChanged();
    }
}

QJsonObject RemoteDesktopModule::snapshot() const {
    return {{QStringLiteral("mode"), mode()}};
}

QVariantMap RemoteDesktopModule::restoreSnapshot(const QJsonObject& snapshot) {
    RdpSetup setup = m_setup;
    setup.mode = RdpSetupIO::modeFromId(snapshot.value(QStringLiteral("mode")).toString());
    if (setup.mode != m_setup.mode) {
        if (!writeSetup(setup)) {
            return {{QStringLiteral("ok"), false},
                    {QStringLiteral("error"), i18n("Could not save the Remote Desktop setting.")}};
        }
        reloadSystemd();
        Q_EMIT stateChanged();
    }
    return {{QStringLiteral("ok"), true}};
}

} // namespace PlasmaQoL
