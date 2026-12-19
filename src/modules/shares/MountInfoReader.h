// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct MountInfoEntry {
    int mountId = 0;
    QString mountPoint;
    QString fsType;
    QString source;
    QStringList mountOptions;
    QStringList superOptions;

    bool isCifs() const;
    bool isNetworkMount() const;
    bool isAutofs() const;
};

class MountInfoReader {
  public:
    static QVector<MountInfoEntry> parse(const QString& content);
    static QVector<MountInfoEntry> readSystem(const QString& path = QStringLiteral("/proc/self/mountinfo"));
};

} // namespace PlasmaQoL
