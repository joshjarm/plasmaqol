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

struct SynthesizedUnits {
    bool ok = false;
    QString error;
    QString mountUnitName;
    QString mountUnitContent;
    QString automountUnitName;
    QString automountUnitContent;
};

class HelperEngine {
  public:
    static constexpr int kProtocolVersion = 2;

    // On a fake root, systemd steps are only simulated, unless a test passes a systemctl of its own.
    explicit HelperEngine(const QString& rootDir = QStringLiteral("/"), const QString& systemctlForTests = {});

    const QString& rootDir() const { return m_rootDir; }

    ExecutionResult executeTransaction(const QByteArray& rawJson) const;

    static QString resolveRootFromEnvironment();
    static bool fakeRootSupportEnabled();

    // Validation & unit synthesis helpers exposed for unit testing
    static bool isValidShareId(const QString& shareId);
    static bool isValidUnitName(const QString& unitName);
    static bool isValidMountPoint(const QString& mountPoint);
    static bool isValidBackupId(const QString& backupId);
    static bool isValidMarkerDate(const QString& markerDate);
    static bool isValidExtraOption(const QString& option);
    static SynthesizedUnits synthesizeShareUnits(const QJsonObject& shareObj);
    static QString generatePolkitRuleContent(const QStringList& validatedUnits);

  private:
    static QJsonObject makeError(const QString& message);
    QString joinRoot(const QString& absoluteSystemPath) const;
    bool isRealRoot() const;
    bool managesUnits() const;

    QString m_rootDir;
    QString m_systemctl;
};

} // namespace PlasmaQoL::Helper
