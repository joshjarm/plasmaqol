// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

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

  private:
    static QJsonObject makeError(const QString& message);

    QString m_rootDir;
};

} // namespace PlasmaQoL::Helper
