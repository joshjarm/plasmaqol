// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace PlasmaQoL::Helper {

struct ExecutionResult {
    bool ok = false;
    QJsonObject payload;
};

class HelperEngine {
  public:
    static constexpr int kProtocolVersion = 1;

    explicit HelperEngine(const QString& rootDir = QStringLiteral("/"));

    const QString& rootDir() const { return m_rootDir; }

    ExecutionResult executeTransaction(const QByteArray& rawJson) const;

    static QString resolveRootFromEnvironment();
    static bool fakeRootSupportEnabled();

    // Validation helpers exposed for unit testing
    static bool isValidShareId(const QString& shareId);
    static bool isValidUnitName(const QString& unitName);
    static bool isValidMountPoint(const QString& mountPoint);
    static bool isValidBackupId(const QString& backupId);
    static QString generatePolkitRuleContent(const QStringList& validatedUnits);

  private:
    static QJsonObject makeError(const QString& message);
    QString joinRoot(const QString& absoluteSystemPath) const;
    bool isRealRoot() const;

    QString m_rootDir;
};

} // namespace PlasmaQoL::Helper
