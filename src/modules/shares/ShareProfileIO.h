// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include "Share.h"

namespace PlasmaQoL {

struct ShareImportParseResult {
    bool ok = false;
    QString errorMessage;
    QVector<Share> shares;
};

class ShareProfileIO {
  public:
    static constexpr const char* kFormatId = "plasmaqol-shares-export";
    static constexpr int kSchemaVersion = 1;

    /// Serialize managed shares to a portable JSON document (strictly excluding
    /// passwords and host-specific credentialFile paths).
    static QByteArray exportToJson(const QVector<Share>& shares);

    /// Parse & validate an exported JSON bundle, assigning fresh share IDs and
    /// mapping uid/gid to the target user.
    static ShareImportParseResult parseFromJson(const QByteArray& jsonBytes, int targetUid, int targetGid);

    static bool writeExportFile(const QString& filePath, const QVector<Share>& shares, QString* errorOut = nullptr);
    static ShareImportParseResult readImportFile(const QString& filePath, int targetUid, int targetGid);
};

} // namespace PlasmaQoL
