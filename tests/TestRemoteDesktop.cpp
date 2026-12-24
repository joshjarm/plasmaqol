// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QRandomGenerator>
#include <QScreen>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include "RdpRelay.h"
#include "RdpSetup.h"
#include "RdpSwitch.h"
#include "RemoteDesktopModule.h"

using namespace PlasmaQoL;

Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_remotedesktopPlugin)

namespace {

constexpr qsizetype kPictureSize = 100 * 1024;

/// Stands in for krdpserver: greets with its monitor number, sends a "picture" and then echoes.
int runFakeServer(const QStringList& args) {
    const auto value = [&args](const char* name) { return args.value(args.indexOf(QLatin1StringView(name)) + 1); };
    if (args.contains(QLatin1StringView("--fail"))) {
        return 1;
    }
    QTcpServer server;
    if (!server.listen(QHostAddress(value("--address")), value("--port").toUShort())) {
        return 1;
    }
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        QTcpSocket* socket = server.nextPendingConnection();
        socket->write("monitor " + value("--monitor").toLatin1() + '\n' + QByteArray(kPictureSize, 'x'));
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket] {
            const QByteArray data = socket->readAll();
            if (data == "crash") {
                std::_Exit(1);
            }
            socket->write(data);
        });
    });
    return QCoreApplication::exec();
}

/// Connects like a viewer and returns the greeting, or nothing if the picture did not arrive.
QByteArray connectViewer(QTcpSocket& viewer, quint16 port) {
    viewer.abort();
    viewer.readAll();
    viewer.connectToHost(QHostAddress(QHostAddress::LocalHost), port);
    const bool complete =
        QTest::qWaitFor([&viewer] { return viewer.bytesAvailable() > kPictureSize; }, 10000); // Servers may be starting
    const QByteArray greeting = viewer.readLine().trimmed();
    viewer.readAll();
    return complete ? greeting : QByteArray();
}

/// Whether the server at the other end still answers.
bool answers(QTcpSocket& viewer) {
    viewer.write("still here");
    QByteArray answer;
    return QTest::qWaitFor([&] { return (answer += viewer.readAll()) == "still here"; });
}

/// The first of `count` free ports in a row.
quint16 freePorts(int count) {
    const int start = QRandomGenerator::global()->bounded(20000, 30000); // Tests may run at the same time
    for (auto port = static_cast<quint16>(start); port < 32000; port = static_cast<quint16>(port + count)) {
        std::vector<std::unique_ptr<QTcpServer>> probes;
        while (static_cast<int>(probes.size()) < count) {
            probes.push_back(std::make_unique<QTcpServer>());
            if (!probes.back()->listen(QHostAddress::LocalHost, static_cast<quint16>(port + probes.size() - 1))) {
                break;
            }
        }
        if (static_cast<int>(probes.size()) == count && probes.back()->isListening()) {
            return port;
        }
    }
    return 0;
}

const QVector<RdpMonitor>& twoMonitors() {
    // The server's order differs from the order on the desk
    static const QVector<RdpMonitor> monitors = {
        {.name = QStringLiteral("RIGHT"), .index = 0, .position = {1920, 0}},
        {.name = QStringLiteral("LEFT"), .index = 1, .position = {0, 0}},
    };
    return monitors;
}

QStringList shownMonitors(const RdpSwitch& rdpSwitch) {
    QStringList names;
    for (const QJsonValue port : rdpSwitch.state().value(QStringLiteral("ports")).toArray()) {
        names.append(port.toObject().value(QStringLiteral("monitor")).toString());
    }
    return names;
}

qsizetype viewerCount(const RdpSwitch& rdpSwitch, int port = 0) {
    return rdpSwitch.state()
        .value(QStringLiteral("ports"))
        .toArray()
        .at(port)
        .toObject()
        .value(QStringLiteral("viewers"))
        .toArray()
        .size();
}

} // namespace

class TestRemoteDesktop : public QObject {
    Q_OBJECT

  private:
    RdpSwitch::Options options(const QString& configDir, int ports = 1) const {
        return {.configDir = configDir,
                .address = QHostAddress(QHostAddress::LocalHost),
                .port = freePorts(ports),
                .serverProgram = QCoreApplication::applicationFilePath(),
                .serverArguments = {QStringLiteral("--fake-server")}};
    }

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void keepsTheSetup() {
        const QTemporaryDir dir;
        QCOMPARE(RdpSetupIO::load(dir.path()).mode, RdpSetup::Mode::Plasma);
        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::EachMonitor, .monitor = QStringLiteral("DP-1")}));
        QCOMPARE(RdpSetupIO::load(dir.path()).mode, RdpSetup::Mode::EachMonitor);
        QCOMPARE(RdpSetupIO::load(dir.path()).monitor, QStringLiteral("DP-1"));
        QCOMPARE(RdpSetupIO::modeFromId(QStringLiteral("nonsense")), RdpSetup::Mode::Plasma);
    }

    void readsTheServerPort() {
        const QTemporaryDir dir;
        QCOMPARE(RdpSetupIO::listenPort(dir.path()), quint16(3389));
        QFile file(dir.filePath(QStringLiteral("krdpserverrc")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[General]\nListenPort=4000\nExclusiveMode=true\n");
        file.close();
        QCOMPARE(RdpSetupIO::listenPort(dir.path()), quint16(4000));
        QVERIFY(RdpSetupIO::usesVirtualMonitor(dir.path()));
    }

    void overrideFallsBackToThePlainServer_data() {
        QTest::addColumn<QString>("script");
        QTest::addColumn<QString>("expected");
        QTest::newRow("works") << "[ \"$1\" = --check ] || echo switch" << "switch";
        QTest::newRow("no longer runs") << "exit 127" << "plain";
        QTest::newRow("uninstalled") << QString() << "plain";
    }

    /// Runs the override's command the way systemd does.
    void overrideFallsBackToThePlainServer() {
        QFETCH(const QString, script);
        QFETCH(const QString, expected);
        const QTemporaryDir dir;
        const auto addProgram = [&dir](const QString& name, const QString& body) {
            QFile file(dir.filePath(name));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("#!/bin/sh\n" + body.toUtf8() + '\n');
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        const QString program = dir.filePath(QStringLiteral("a $HOME 100% \"b\""));
        if (!script.isEmpty()) {
            addProgram(QFileInfo(program).fileName(), script);
        }
        addProgram(QStringLiteral("krdpserver"), QStringLiteral("echo plain"));

        const QString content = QString::fromUtf8(RdpSetupIO::dropIn(program));
        QVERIFY(content.contains(QStringLiteral("[Service]\nExecStart=\nExecStart=")));
        QString command = content.section(QStringLiteral("ExecStart="), 2).trimmed();
        command.replace(QStringLiteral("$$"), QStringLiteral("$")).replace(QStringLiteral("%%"), QStringLiteral("%"));
        // systemd has expanded nothing in double quotes by now, the shell of this test would
        const qsizetype argument = command.indexOf(QStringLiteral(" sh \"")) + 4;
        command = command.left(argument) + command.mid(argument).replace(QLatin1Char('$'), QStringLiteral("\\$"));

        QProcess shell;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("PATH"), dir.path() + QStringLiteral(":/usr/bin:/bin"));
        shell.setProcessEnvironment(environment);
        shell.start(QStringLiteral("/bin/sh"), {QStringLiteral("-c"), command});
        QVERIFY(shell.waitForFinished());
        QCOMPARE(QString::fromUtf8(shell.readAllStandardOutput()).trimmed(), expected);
    }

    void relayPassesEverythingOnInOrder() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        RdpRelay relay;
        QVERIFY(relay.listen(QHostAddress::LocalHost, 0));
        relay.setTarget(server.serverPort());

        QTcpSocket viewer;
        viewer.connectToHost(QHostAddress(QHostAddress::LocalHost), relay.port());
        QTRY_VERIFY(server.hasPendingConnections());
        QTcpSocket* session = server.nextPendingConnection();
        // Has to be read before the server closes, or TCP itself throws away the end of what the server sent
        viewer.write("click");
        QTRY_COMPARE(session->bytesAvailable(), 5);
        QCOMPARE(session->readAll(), QByteArray("click"));

        QByteArray sent(5'000'000, Qt::Uninitialized);
        for (qsizetype i = 0; i < sent.size(); ++i) {
            sent[i] = static_cast<char>((i * 31) >> 5);
        }
        session->write(sent);
        session->disconnectFromHost(); // What it said last still has to arrive

        QByteArray received;
        connect(&viewer, &QTcpSocket::readyRead, this, [&] { received += viewer.readAll(); });
        QTRY_COMPARE(viewer.state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(received.size(), sent.size());
        QVERIFY(received == sent);
        QTRY_VERIFY(relay.viewers().isEmpty());
    }

    void relayHoldsBackForSlowViewers() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        RdpRelay relay;
        QVERIFY(relay.listen(QHostAddress::LocalHost, 0));
        relay.setTarget(server.serverPort());

        QTcpSocket viewer;
        viewer.setReadBufferSize(1024); // Reads next to nothing
        viewer.connectToHost(QHostAddress(QHostAddress::LocalHost), relay.port());
        QTRY_VERIFY(server.hasPendingConnections());
        QTcpSocket* session = server.nextPendingConnection();
        constexpr qint64 size = 64 * 1024 * 1024;
        session->write(QByteArray(size, 'x'));
        QTest::qWait(500);
        QVERIFY2(session->bytesToWrite() > size / 2, "The relay took in data that the viewer did not read");
    }

    /// Viewers connect again after a network failure, but close after a normal end.
    void droppedConnectionsLookLikeANetworkFailure() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        RdpRelay relay;
        QVERIFY(relay.listen(QHostAddress::LocalHost, 0));
        relay.setTarget(server.serverPort());

        // QTcpSocket reports both the same way
        const int viewer = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(relay.port());
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::connect(viewer, reinterpret_cast<const sockaddr*>(&address), sizeof address);
        QTRY_VERIFY(server.hasPendingConnections());

        relay.dropConnections();
        char byte = 0;
        const ssize_t received = recv(viewer, &byte, 1, 0);
        const int error = errno;
        close(viewer);
        QCOMPARE(received, ssize_t(-1));
        QCOMPARE(error, ECONNRESET);
    }

    void swapsWhileSomeoneIsConnected() {
        const QTemporaryDir dir;
        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::OneMonitor, .monitor = QStringLiteral("LEFT")}));
        const RdpSwitch::Options opts = options(dir.path());
        RdpSwitch rdpSwitch(opts);
        QVERIFY(rdpSwitch.start(twoMonitors()));

        QTcpSocket viewer;
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 1"));
        QTRY_COMPARE(viewerCount(rdpSwitch), 1);

        QVERIFY(rdpSwitch.showNextMonitor());
        QTRY_COMPARE(viewer.state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(viewerCount(rdpSwitch), 0);
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 0"));

        // The choice survives a restart, and the last monitor is followed by the first
        QCOMPARE(RdpSetupIO::load(dir.path()).monitor, QStringLiteral("RIGHT"));
        QVERIFY(rdpSwitch.showNextMonitor());
        QCOMPARE(shownMonitors(rdpSwitch), QStringList{QStringLiteral("LEFT")});
        QVERIFY(!rdpSwitch.showMonitor(QStringLiteral("GONE")));
    }

    void showingTheSameMonitorDisconnectsNobody() {
        const QTemporaryDir dir;
        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::OneMonitor, .monitor = QStringLiteral("LEFT")}));
        const RdpSwitch::Options opts = options(dir.path());
        RdpSwitch rdpSwitch(opts);
        QVERIFY(rdpSwitch.start(twoMonitors()));
        QTcpSocket viewer;
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 1"));
        QVERIFY(rdpSwitch.showMonitor(QStringLiteral("LEFT")));
        rdpSwitch.reload();
        QVERIFY(answers(viewer));
    }

    void givesEachMonitorItsOwnPort() {
        const QTemporaryDir dir;
        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::OneMonitor, .monitor = QStringLiteral("LEFT")}));
        const RdpSwitch::Options opts = options(dir.path(), 2);
        RdpSwitch rdpSwitch(opts);
        QVERIFY(rdpSwitch.start(twoMonitors()));
        QTcpSocket left;
        QCOMPARE(connectViewer(left, opts.port), QByteArray("monitor 1"));

        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::EachMonitor, .monitor = QStringLiteral("LEFT")}));
        rdpSwitch.reload();
        QCOMPARE(shownMonitors(rdpSwitch), (QStringList{QStringLiteral("LEFT"), QStringLiteral("RIGHT")}));
        QTcpSocket right;
        QCOMPARE(connectViewer(right, static_cast<quint16>(opts.port + 1)), QByteArray("monitor 0"));
        QVERIFY(answers(left));
        QVERIFY(!rdpSwitch.showNextMonitor());

        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::OneMonitor, .monitor = QStringLiteral("LEFT")}));
        rdpSwitch.reload();
        QTRY_COMPARE(right.state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(left.state(), QAbstractSocket::ConnectedState);
    }

    void followsMonitorsThatComeAndGo() {
        const QTemporaryDir dir;
        QVERIFY(RdpSetupIO::save(dir.path(), {.mode = RdpSetup::Mode::OneMonitor, .monitor = QStringLiteral("LEFT")}));
        const RdpSwitch::Options opts = options(dir.path());
        RdpSwitch rdpSwitch(opts);
        QVERIFY(rdpSwitch.start(twoMonitors()));
        QTcpSocket viewer;
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 1"));

        // RIGHT is unplugged, so LEFT gets its number. Its viewer stays, and new ones get the right monitor.
        rdpSwitch.setMonitors({{.name = QStringLiteral("LEFT"), .index = 0, .position = {0, 0}}});
        QCOMPARE(shownMonitors(rdpSwitch), QStringList{QStringLiteral("LEFT")});
        QVERIFY(answers(viewer));
        QTcpSocket second;
        QCOMPARE(connectViewer(second, opts.port), QByteArray("monitor 0"));

        // The shown monitor itself is unplugged
        rdpSwitch.setMonitors({{.name = QStringLiteral("RIGHT"), .index = 0, .position = {0, 0}}});
        QTRY_COMPARE(viewer.state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 0"));
        QCOMPARE(shownMonitors(rdpSwitch), QStringList{QStringLiteral("RIGHT")});

        // It is still the chosen one when it returns
        rdpSwitch.setMonitors(twoMonitors());
        QCOMPARE(shownMonitors(rdpSwitch), QStringList{QStringLiteral("LEFT")});

        rdpSwitch.setMonitors({}); // Must not crash with no monitor at all
        QVERIFY(!rdpSwitch.showNextMonitor());
    }

    void replacesACrashedServer() {
        const QTemporaryDir dir;
        const RdpSwitch::Options opts = options(dir.path());
        RdpSwitch rdpSwitch(opts);
        QVERIFY(rdpSwitch.start(twoMonitors()));
        QTcpSocket viewer;
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 1"));
        viewer.write("crash");
        QTRY_COMPARE(viewer.state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(connectViewer(viewer, opts.port), QByteArray("monitor 1"));
    }

    void givesUpWhenTheServerKeepsFailing() {
        const QTemporaryDir dir;
        RdpSwitch::Options opts = options(dir.path());
        opts.serverArguments.append(QStringLiteral("--fail"));
        RdpSwitch rdpSwitch(opts);
        QSignalSpy failed(&rdpSwitch, &RdpSwitch::failed);
        QVERIFY(rdpSwitch.start(twoMonitors()));
        QTRY_VERIFY_WITH_TIMEOUT(failed.count() > 0, 15000);
    }

    void refusesAPortThatIsTaken() {
        const QTemporaryDir dir;
        const RdpSwitch::Options opts = options(dir.path());
        QTcpServer other;
        QVERIFY(other.listen(opts.address, opts.port));
        RdpSwitch rdpSwitch(opts);
        QVERIFY(!rdpSwitch.start(twoMonitors()));
    }

    void pageWritesAndRemovesTheOverride() {
        const QTemporaryDir dir;
        const QString program = QCoreApplication::applicationFilePath();
        const QString dropIn = RdpSetupIO::dropInPath(dir.path());
        RemoteDesktopModule module(dir.path(), program, false);
        QCOMPARE(module.mode(), QStringLiteral("plasma"));
        QVERIFY(!QFileInfo::exists(dropIn));

        const QString screen = QGuiApplication::primaryScreen()->name();
        QVERIFY(module.showMonitor(screen)); // A click on a monitor is enough
        QCOMPARE(module.mode(), QStringLiteral("one"));
        QVERIFY(QFileInfo::exists(dropIn));
        QCOMPARE(RdpSetupIO::load(dir.path()).monitor, screen);
        QCOMPARE(module.monitors().constFirst().toMap().value(QStringLiteral("shown")).toBool(), true);
        QCOMPARE(module.monitors().constFirst().toMap().value(QStringLiteral("port")).toInt(), 3389);

        // Overrides that someone else wrote stay
        QFile own(QFileInfo(dropIn).dir().filePath(QStringLiteral("monitor.conf")));
        QVERIFY(own.open(QIODevice::WriteOnly));
        own.close();
        QVERIFY(module.setMode(QStringLiteral("plasma")));
        QVERIFY(!QFileInfo::exists(dropIn));
        QVERIFY(own.exists());

        QVERIFY(module.showMonitor(screen));
        QVERIFY(QFile::remove(dropIn)); // Deleting the file by hand turns it off as well
        module.refresh();
        QCOMPARE(module.mode(), QStringLiteral("plasma"));
    }

    void pageOpensInEveryMode() {
        const QTemporaryDir dir;
        RemoteDesktopModule module(dir.path(), QCoreApplication::applicationFilePath(), false);
        QQmlEngine engine;
        KLocalization::setupLocalizedContext(&engine);
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&warnings](const QList<QQmlError>& errors) {
            for (const QQmlError& error : errors) {
                warnings.append(error.toString());
            }
        });
        QQmlComponent component(&engine, "io.github.joshjarm.plasmaqol.remotedesktop", "RemoteDesktopPage");
        const std::unique_ptr<QObject> page(
            component.createWithInitialProperties({{QStringLiteral("controller"), QVariant::fromValue(&module)}}));
        QVERIFY2(page != nullptr, qPrintable(component.errorString()));
        for (const char* mode : {"one", "each", "plasma"}) {
            QVERIFY(module.setMode(QLatin1StringView(mode)));
            QCOMPARE(page->property("mode").toString(), QLatin1StringView(mode));
        }
        QCOMPARE(warnings, QStringList());
    }

    void pageRefusesWithoutTheSwitch() {
        const QTemporaryDir dir;
        RemoteDesktopModule module(dir.path(), dir.filePath(QStringLiteral("missing")), false);
        QSignalSpy messages(&module, &RemoteDesktopModule::statusBannerRequested);
        QVERIFY(!module.setMode(QStringLiteral("one")));
        QCOMPARE(messages.count(), 1);
        QCOMPARE(module.mode(), QStringLiteral("plasma"));
        QVERIFY(!QFileInfo::exists(RdpSetupIO::dropInPath(dir.path())));
    }

    void snapshotKeepsTheMode() {
        const QTemporaryDir source;
        const QTemporaryDir target;
        const QString program = QCoreApplication::applicationFilePath();
        RemoteDesktopModule from(source.path(), program, false);
        QVERIFY(from.setMode(QStringLiteral("each")));
        RemoteDesktopModule to(target.path(), program, false);
        QVERIFY(to.restoreSnapshot(from.snapshot()).value(QStringLiteral("ok")).toBool());
        QCOMPARE(to.mode(), QStringLiteral("each"));
        QVERIFY(QFileInfo::exists(RdpSetupIO::dropInPath(target.path())));
    }
};

int main(int argc, char* argv[]) {
    if (argc > 1 && std::strcmp(argv[1], "--fake-server") == 0) {
        const QCoreApplication app(argc, argv);
        return runFakeServer(QCoreApplication::arguments());
    }
    const QGuiApplication app(argc, argv);
    TestRemoteDesktop test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestRemoteDesktop.moc"
