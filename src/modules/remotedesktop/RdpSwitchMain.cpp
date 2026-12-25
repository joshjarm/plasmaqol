// SPDX-License-Identifier: GPL-3.0-or-later

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <QAction>
#include <QDBusConnection>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>

#include <KAboutData>
#include <KGlobalAccel>
#include <KLocalizedString>
#include <KSignalHandler>

#include "RdpSetup.h"
#include "RdpSwitch.h"

namespace PlasmaQoL {

namespace {

constexpr int kScreenChangesMs = 500; // Plugging in one monitor changes the list several times

QVector<RdpMonitor> connectedMonitors() {
    // The desktop portal numbers monitors for the RDP server in this order as well
    QVector<RdpMonitor> monitors;
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (qsizetype i = 0; i < screens.size(); ++i) {
        const QScreen* screen = screens.at(i);
        monitors.append(
            {.name = screen->name(), .index = static_cast<int>(i), .position = screen->geometry().topLeft()});
    }
    return monitors;
}

} // namespace

/// What the PlasmaQoL window uses to control the switch, plus the global shortcut.
class RdpSwitchService : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.joshjarm.plasmaqol.RemoteDesktop")

  public:
    explicit RdpSwitchService(RdpSwitch& rdpSwitch) : m_switch(rdpSwitch) {
        m_next.setObjectName(QStringLiteral("show-next-monitor"));
        m_next.setText(i18n("Show the next monitor to remote viewers"));
        KGlobalAccel::setGlobalShortcut(&m_next, QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_M));
        connect(&m_next, &QAction::triggered, &m_switch, &RdpSwitch::showNextMonitor);
        connect(&m_switch, &RdpSwitch::changed, this, &RdpSwitchService::changed);
        connect(KGlobalAccel::self(), &KGlobalAccel::globalShortcutChanged, this, &RdpSwitchService::changed);
    }

    // NOLINTBEGIN(readability-identifier-naming): names on the bus
    Q_SCRIPTABLE QString state() const {
        QJsonObject state = m_switch.state();
        const QList<QKeySequence> keys = KGlobalAccel::self()->shortcut(&m_next);
        state.insert(QStringLiteral("shortcut"), keys.value(0).toString(QKeySequence::PortableText));
        return QString::fromUtf8(QJsonDocument(state).toJson(QJsonDocument::Compact));
    }
    Q_SCRIPTABLE bool showMonitor(const QString& name) { return m_switch.showMonitor(name); }
    Q_SCRIPTABLE bool showNextMonitor() { return m_switch.showNextMonitor(); }
    Q_SCRIPTABLE void reload() { m_switch.reload(); }
    /// Returns false if something else uses these keys.
    Q_SCRIPTABLE bool setShortcut(const QString& keys) {
        const QKeySequence sequence = QKeySequence::fromString(keys, QKeySequence::PortableText);
        if (!sequence.isEmpty() && KGlobalAccel::self()->shortcut(&m_next).value(0) != sequence &&
            !KGlobalAccel::isGlobalShortcutAvailable(sequence)) {
            return false;
        }
        const bool set = KGlobalAccel::self()->setShortcut(&m_next, {sequence}, KGlobalAccel::NoAutoloading);
        Q_EMIT changed();
        return set;
    }
    // NOLINTEND(readability-identifier-naming)

  Q_SIGNALS:
    Q_SCRIPTABLE void changed();

  private:
    RdpSwitch& m_switch;
    QAction m_next;
};

} // namespace PlasmaQoL

int main(int argc, char* argv[]) {
    using namespace PlasmaQoL;

    // The service asks this first, to start the plain RDP server if this program no longer runs after a system update
    if (argc == 2 && std::strcmp(argv[1], "--check") == 0) {
        return EXIT_SUCCESS;
    }

    const QGuiApplication app(argc, argv);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol"));
    KAboutData about(QStringLiteral("plasmaqol-rdp"), i18n("PlasmaQoL Remote Desktop"),
                     QStringLiteral(PLASMAQOL_VERSION));
    about.setDesktopFileName(QStringLiteral("io.github.joshjarm.plasmaqol"));
    KAboutData::setApplicationData(about);

    const QString configDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    RdpSwitch::Options options;
    options.configDir = configDir;
    options.port = RdpSetupIO::listenPort(configDir);
    if (RdpSetupIO::usesVirtualMonitor(configDir)) {
        // Otherwise the server locks the session each time a viewer disconnects, so at every swap
        options.serverArguments = {QStringLiteral("--mode"), QStringLiteral("SharedAccess")};
    }

    RdpSwitch rdpSwitch(options);
    QObject::connect(
        &rdpSwitch, &RdpSwitch::failed, &app,
        [] {
            std::fputs("The RDP server keeps failing. Check its sign-in settings in System Settings.\n", stderr);
            QCoreApplication::exit(EXIT_FAILURE);
        },
        Qt::QueuedConnection);
    if (!rdpSwitch.start(connectedMonitors())) {
        std::fprintf(stderr, "Port %d is already in use.\n", options.port);
        return EXIT_FAILURE;
    }

    RdpSwitchService service(rdpSwitch);
    QDBusConnection bus = QDBusConnection::sessionBus();
    bus.registerObject(QLatin1StringView(RdpSetupIO::kSwitchPath), &service, QDBusConnection::ExportScriptableContents);
    if (!bus.registerService(QLatin1StringView(RdpSetupIO::kSwitchService))) {
        std::fputs("Could not register on the session bus, so PlasmaQoL cannot control the RDP server.\n", stderr);
    }

    QTimer screenChanges;
    screenChanges.setSingleShot(true);
    screenChanges.setInterval(kScreenChangesMs);
    QObject::connect(&screenChanges, &QTimer::timeout, &rdpSwitch,
                     [&rdpSwitch] { rdpSwitch.setMonitors(connectedMonitors()); });
    const auto monitorsChanged = [&screenChanges] { screenChanges.start(); };
    const auto watch = [&screenChanges, monitorsChanged](QScreen* screen) {
        QObject::connect(screen, &QScreen::geometryChanged, &screenChanges, monitorsChanged);
    };
    for (QScreen* screen : QGuiApplication::screens()) {
        watch(screen);
    }
    QObject::connect(&app, &QGuiApplication::screenAdded, &screenChanges, [watch, monitorsChanged](QScreen* screen) {
        watch(screen);
        monitorsChanged();
    });
    // At once: a moment later the server ends the session of whoever sees this monitor, and viewers that are told so
    // don't connect again
    QObject::connect(&app, &QGuiApplication::screenRemoved, &rdpSwitch,
                     [&rdpSwitch] { rdpSwitch.setMonitors(connectedMonitors()); });

    for (const int signal : {SIGINT, SIGTERM}) {
        KSignalHandler::self()->watchSignal(signal);
    }
    QObject::connect(KSignalHandler::self(), &KSignalHandler::signalReceived, &app, [] { QCoreApplication::quit(); });

    return QGuiApplication::exec();
}

#include "RdpSwitchMain.moc"
