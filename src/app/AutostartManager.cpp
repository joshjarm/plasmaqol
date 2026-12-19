// SPDX-License-Identifier: GPL-3.0-or-later

#include "AutostartManager.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

namespace PlasmaQoL {

QString AutostartManager::autostartDesktopFilePath() {
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return QDir(cfg).filePath(QStringLiteral("autostart/io.github.joshjarm.plasmaqol.desktop"));
}

bool AutostartManager::syncStartAtLogin(bool enabled, const QString& execPath) {
    const QString path = autostartDesktopFilePath();
    if (!enabled) {
        if (QFile::exists(path)) {
            return QFile::remove(path);
        }
        return true;
    }

    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }

    QString escapedExec = execPath;
    escapedExec.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escapedExec.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    escapedExec.replace(QLatin1Char('$'), QStringLiteral("\\$"));
    escapedExec.replace(QLatin1Char('`'), QStringLiteral("\\`"));

    const QString content = QStringLiteral("[Desktop Entry]\n"
                                           "Type=Application\n"
                                           "Name=PlasmaQoL\n"
                                           "Comment=Monitor KDE Plasma network shares in the system tray\n"
                                           "Exec=\"%1\" --minimized\n"
                                           "Icon=io.github.joshjarm.plasmaqol\n"
                                           "X-KDE-autostart-condition=plasmaqolrc:General:StartAtLogin:false\n"
                                           "Terminal=false\n")
                                .arg(escapedExec);
    file.write(content.toUtf8());
    return true;
}

} // namespace PlasmaQoL
