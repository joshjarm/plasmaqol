// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>

#include "Transaction.h"

namespace PlasmaQoL {

struct BrokerResult {
    bool ok = false;
    bool cancelled = false;
    QString errorMessage;
    QString backupId;
    QJsonObject rawPayload;
};

class PrivilegedBroker : public QObject {
    Q_OBJECT

  public:
    static constexpr auto kDefaultHelperPath = "/usr/local/libexec/plasmaqol/plasmaqol-helper";
    static constexpr auto kSystemHelperPath = "/usr/libexec/plasmaqol/plasmaqol-helper";
    static QString resolveDefaultHelperPath();

    explicit PrivilegedBroker(QString helperPath = resolveDefaultHelperPath(), bool usePkexec = true,
                              QObject* parent = nullptr);

    bool isHelperInstalled() const;
    const QString& helperPath() const { return m_helperPath; }

    void executeAsync(const Transaction& transaction);

  Q_SIGNALS:
    void transactionFinished(const PlasmaQoL::BrokerResult& result);

  private:
    QString m_helperPath;
    bool m_usePkexec = true;
};

} // namespace PlasmaQoL
