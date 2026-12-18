// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "Share.h"

namespace PlasmaQoL {

struct FstabCifsEntry {
    int lineNumber = 0; // 1-based line number in fstab
    QString rawLine;
    QString rawSpec;
    QString server;
    QString shareName;
    QString mountPoint;
    QString fsType;
    QStringList options;

    bool hasAutomount = false;
    bool hasNoauto = false;
    bool hasInlineCredentials = false;
    QString inlineUsername;
    QString inlineDomain;
    QString credentialsFile;

    Share toShareModel() const;
};

class FstabParser {
  public:
    static QVector<FstabCifsEntry> parse(const QString& content);
    static QVector<FstabCifsEntry> parseFile(const QString& filePath = QStringLiteral("/etc/fstab"));
    static QString unescapeOctal(const QString& input);
};

} // namespace PlasmaQoL
