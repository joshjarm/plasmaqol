// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

namespace PlasmaQoL {

class Transaction {
  public:
    explicit Transaction(QString description = QString());

    void setDescription(const QString& description) { m_description = description; }
    const QString& description() const { return m_description; }

    void addWriteShareMeta(const QString& shareId, const QJsonObject& shareJson);
    void addRemoveShareMeta(const QString& shareId);
    void addWriteShareUnits(const QJsonObject& shareJson);
    void addRemoveUnit(const QString& unitName);
    void addWriteCredentials(const QString& shareId, const QString& username, const QString& password,
                             const QString& domain, bool encrypted = false);
    void addRemoveCredentials(const QString& shareId);
    void addEnsureMountDir(const QString& mountPoint, int uid, int gid);
    void addRemoveMountDirIfEmpty(const QString& mountPoint);
    void addUnmountIfMounted(const QString& mountPoint);
    void addDaemonReload();
    void addEnableUnit(const QString& unitName);
    void addDisableUnit(const QString& unitName);
    void addStartUnit(const QString& unitName);
    void addStopUnit(const QString& unitName);
    void addCommentFstabLine(int lineNumber, const QString& expectedRawLine, const QString& markerDate);
    void addWritePolkitRule(const QStringList& managedUnits);
    void addRemovePolkitRule();
    void addRestoreBackup(const QString& backupId);

    bool isEmpty() const { return m_ops.isEmpty(); }
    int opCount() const { return static_cast<int>(m_ops.size()); }

    QJsonObject toJson() const;
    QByteArray toJsonBytes() const;

  private:
    QString m_description;
    QJsonArray m_ops;
};

} // namespace PlasmaQoL
