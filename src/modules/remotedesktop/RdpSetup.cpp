// SPDX-License-Identifier: GPL-3.0-or-later

#include "RdpSetup.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <KConfig>
#include <KConfigGroup>

namespace PlasmaQoL::RdpSetupIO {

namespace {

constexpr int kDefaultPort = 3389;

KConfigGroup serverSettings(const KConfig& config) {
    return config.group(QStringLiteral("General"));
}

QString serverConfigPath(const QString& configDir) {
    return QDir(configDir).filePath(QStringLiteral("krdpserverrc"));
}

} // namespace

QString modeId(RdpSetup::Mode mode) {
    switch (mode) {
    case RdpSetup::Mode::OneMonitor:
        return QStringLiteral("one");
    case RdpSetup::Mode::EachMonitor:
        return QStringLiteral("each");
    case RdpSetup::Mode::Plasma:
        break;
    }
    return QStringLiteral("plasma");
}

RdpSetup::Mode modeFromId(const QString& id) {
    if (id == QLatin1StringView("one")) {
        return RdpSetup::Mode::OneMonitor;
    }
    if (id == QLatin1StringView("each")) {
        return RdpSetup::Mode::EachMonitor;
    }
    return RdpSetup::Mode::Plasma;
}

QString setupPath(const QString& configDir) {
    return QDir(configDir).filePath(QStringLiteral("plasmaqol/remote-desktop.json"));
}

RdpSetup load(const QString& configDir) {
    QFile file(setupPath(configDir));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonObject json = QJsonDocument::fromJson(file.readAll()).object();
    return RdpSetup{
        .mode = modeFromId(json.value(QStringLiteral("mode")).toString()),
        .monitor = json.value(QStringLiteral("monitor")).toString(),
    };
}

bool save(const QString& configDir, const RdpSetup& setup) {
    const QString path = setupPath(configDir);
    const QByteArray json = QJsonDocument(QJsonObject{
                                              {QStringLiteral("mode"), modeId(setup.mode)},
                                              {QStringLiteral("monitor"), setup.monitor},
                                          })
                                .toJson();
    if (!QDir().mkpath(QFileInfo(path).path())) {
        return false;
    }
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit();
}

QString dropInPath(const QString& configDir) {
    // systemd reads overrides in alphabetical order and the last ExecStart wins
    return QDir(configDir).filePath(
        QStringLiteral("systemd/user/%1.d/zz-plasmaqol.conf").arg(QLatin1StringView(kServerUnit)));
}

QByteArray dropIn(const QString& switchProgram) {
    QString quoted = switchProgram;
    quoted.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
        .replace(QLatin1Char('"'), QStringLiteral("\\\""))
        .replace(QLatin1Char('%'), QStringLiteral("%%"))
        .replace(QLatin1Char('$'), QStringLiteral("$$"));
    // If the switch was uninstalled or no longer runs after a system update, start the plain server. Nobody should lose
    // remote access to a PC because of that.
    return QStringLiteral(
               "# Written by PlasmaQoL (Remote Desktop). Delete this file to go back to Plasma's own server.\n"
               "[Service]\n"
               "ExecStart=\n"
               "ExecStart=/bin/sh -c '\"$$1\" --check && exec \"$$1\"; exec krdpserver' sh \"%1\"\n")
        .arg(quoted)
        .toUtf8();
}

quint16 listenPort(const QString& configDir) {
    const KConfig config(serverConfigPath(configDir), KConfig::SimpleConfig);
    const int port = serverSettings(config).readEntry(QStringLiteral("ListenPort"), kDefaultPort);
    return port > 0 && port <= 0xFFFF ? static_cast<quint16>(port) : kDefaultPort;
}

bool usesVirtualMonitor(const QString& configDir) {
    const KConfig config(serverConfigPath(configDir), KConfig::SimpleConfig);
    return serverSettings(config).readEntry(QStringLiteral("ExclusiveMode"), false);
}

} // namespace PlasmaQoL::RdpSetupIO
