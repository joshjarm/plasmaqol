// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "Share.h"
#include "Transaction.h"

namespace PlasmaQoL {

struct ShareValidationResult {
    bool valid = true;
    QStringList errors;
};

struct GeneratedFilePreview {
    QString displayPath;
    QString fullPath;
    QString content;
    bool isSecret = false;
};

class UnitGenerator {
  public:
    static ShareValidationResult validateShare(const Share& share);

    /// Why `after` cannot go on using the password saved for `before`. Empty if it can.
    static QString keptPasswordProblem(const Share& before, const Share& after);
    static bool isValidExtraOption(const QString& option);

    static QString generateMountUnit(const Share& share);
    static QString generateAutomountUnit(const Share& share);

    static QVector<GeneratedFilePreview> buildReviewPreview(const QVector<Share>& shares,
                                                            bool includeCredentialFiles = true);

    static Transaction buildCreateOrUpdateTransaction(const QVector<Share>& shares, const QString& password,
                                                      bool updateCredentials, const QVector<Share>& replacedShares = {},
                                                      const QString& description = QString());

    static Transaction buildRemoveTransaction(const Share& share, bool removeEmptyMountDir = true);
};

} // namespace PlasmaQoL
