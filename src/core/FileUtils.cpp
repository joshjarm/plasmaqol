// SPDX-License-Identifier: GPL-3.0-or-later

#include "FileUtils.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QUrl>

#include <KConfig>
#include <KLocalizedString>
#include <kconfig_version.h>

namespace PlasmaQoL {

QString localPath(const QString& pathOrUrl) {
    QString path = pathOrUrl.trimmed();
    const QUrl url(path);
    return url.isLocalFile() ? url.toLocalFile() : path;
}

bool writeWholeFile(const QString& path, const QByteArray& content, QString* errorOut) {
    QSaveFile file(path);
    file.setDirectWriteFallback(true); // For exports into a folder where only the file itself may be written
    if (path.isEmpty() || !QDir().mkpath(QFileInfo(path).absolutePath()) || !file.open(QIODevice::WriteOnly) ||
        file.write(content) != content.size() || !file.commit()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write %1: %2", path, file.errorString());
        }
        return false;
    }
    return true;
}

bool installFolder(const QString& source, const QString& target, QString* errorOut) {
    const auto read = [](const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    QDirIterator files(source, QDir::Files, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        const QString from = files.next();
        const QString to = target + from.mid(source.size());
        const QByteArray content = read(from);
        if (read(to) != content && !writeWholeFile(to, content, errorOut)) {
            return false;
        }
    }
    return true;
}

bool saveSettings(KConfig& config, QString* errorOut) {
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
    const bool saved = config.syncNow();
#else
    const bool saved = config.sync();
#endif
    if (!saved && errorOut != nullptr) {
        *errorOut = i18n("Could not save %1.", config.name());
    }
    return saved;
}

} // namespace PlasmaQoL
