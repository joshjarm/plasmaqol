// SPDX-License-Identifier: GPL-3.0-or-later

#include "MountInfoReader.h"

#include <QFile>

#include "FstabParser.h"

namespace PlasmaQoL {

bool MountInfoEntry::isCifs() const {
    return fsType == QLatin1StringView("cifs") || fsType == QLatin1StringView("smb3");
}

bool MountInfoEntry::isNetworkMount() const {
    return isCifs() || fsType == QLatin1StringView("nfs") || fsType == QLatin1StringView("nfs4") ||
           fsType == QLatin1StringView("fuse.sshfs");
}

bool MountInfoEntry::isAutofs() const {
    return fsType == QLatin1StringView("autofs");
}

QVector<MountInfoEntry> MountInfoReader::parse(const QString& content) {
    QVector<MountInfoEntry> entries;
    const QStringList lines = content.split(QLatin1Char('\n'), Qt::SkipEmptyParts);

    for (const QString& line : lines) {
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() < 10) {
            continue;
        }

        const qsizetype sepIdx = parts.indexOf(QStringLiteral("-"), 6);
        if (sepIdx < 6 || sepIdx + 3 >= parts.size()) {
            continue;
        }

        const QString fsType = parts.at(sepIdx + 1).toLower();
        if (fsType != QLatin1StringView("cifs") && fsType != QLatin1StringView("smb3") &&
            fsType != QLatin1StringView("nfs") && fsType != QLatin1StringView("nfs4") &&
            fsType != QLatin1StringView("fuse.sshfs") && fsType != QLatin1StringView("autofs")) {
            continue;
        }

        MountInfoEntry entry;
        entry.mountId = parts.at(0).toInt();
        entry.mountPoint = FstabParser::unescapeOctal(parts.at(4));
        entry.mountOptions = parts.at(5).split(QLatin1Char(','), Qt::SkipEmptyParts);
        entry.fsType = fsType;
        entry.source = FstabParser::unescapeOctal(parts.at(sepIdx + 2));
        entry.superOptions = parts.at(sepIdx + 3).split(QLatin1Char(','), Qt::SkipEmptyParts);
        entries.push_back(entry);
    }

    return entries;
}

QVector<MountInfoEntry> MountInfoReader::readSystem(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return parse(QString::fromUtf8(file.readAll()));
}

} // namespace PlasmaQoL
