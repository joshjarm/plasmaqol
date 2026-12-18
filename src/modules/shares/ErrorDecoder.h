// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>

#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "Share.h"

namespace PlasmaQoL {

struct DiagnosticFix {
    QString actionId; // e.g. "update_password", "test_connection", "try_guest", "try_smb30", "try_smb21",
                      // "reset_advanced", "edit_options", "retry"
    QString label;
    bool primary = false;
};

struct DecodedError {
    bool recognized = false;
    QString title;
    QString explanation;
    QString technicalSummary;
    QString shortSummary;
    QVector<DiagnosticFix> fixes;

    QVariantMap toVariantMap() const;
};

class ErrorDecoder {
  public:
    static DecodedError decode(const QString& logText, const Share& share,
                               std::optional<bool> reachable = std::nullopt);
};

} // namespace PlasmaQoL
