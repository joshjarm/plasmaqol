// SPDX-License-Identifier: GPL-3.0-or-later

#include "Transaction.h"

#include <QJsonDocument>

namespace PlasmaQoL {

Transaction::Transaction(QString description) : m_description(std::move(description)) {}

void Transaction::addWriteShareMeta(const QString& shareId, const QJsonObject& shareJson) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("write_share_meta")},
        {QStringLiteral("shareId"), shareId},
        {QStringLiteral("data"), shareJson},
    });
}

void Transaction::addRemoveShareMeta(const QString& shareId) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("remove_share_meta")},
        {QStringLiteral("shareId"), shareId},
    });
}

void Transaction::addWriteShareUnits(const QJsonObject& shareJson) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("write_share_units")},
        {QStringLiteral("share"), shareJson},
    });
}

void Transaction::addRemoveUnit(const QString& unitName) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("remove_unit")},
        {QStringLiteral("unit"), unitName},
    });
}

void Transaction::addWriteCredentials(const QString& shareId, const QString& username, const QString& password,
                                      const QString& domain, bool encrypted) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("write_credentials")},
        {QStringLiteral("shareId"), shareId},
        {QStringLiteral("username"), username},
        {QStringLiteral("password"), password},
        {QStringLiteral("domain"), domain},
        {QStringLiteral("encrypted"), encrypted},
    });
}

void Transaction::addRemoveCredentials(const QString& shareId) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("remove_credentials")},
        {QStringLiteral("shareId"), shareId},
    });
}

void Transaction::addEnsureMountDir(const QString& mountPoint, int uid, int gid) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("ensure_mount_dir")},
        {QStringLiteral("path"), mountPoint},
        {QStringLiteral("uid"), uid},
        {QStringLiteral("gid"), gid},
    });
}

void Transaction::addRemoveMountDirIfEmpty(const QString& mountPoint) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("remove_mount_dir_if_empty")},
        {QStringLiteral("path"), mountPoint},
    });
}

void Transaction::addUnmountIfMounted(const QString& mountPoint) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("unmount_if_mounted")},
        {QStringLiteral("path"), mountPoint},
    });
}

void Transaction::addDaemonReload() {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("daemon_reload")},
    });
}

void Transaction::addEnableUnit(const QString& unitName) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("enable")},
        {QStringLiteral("unit"), unitName},
    });
}

void Transaction::addDisableUnit(const QString& unitName) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("disable")},
        {QStringLiteral("unit"), unitName},
    });
}

void Transaction::addStartUnit(const QString& unitName) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("start")},
        {QStringLiteral("unit"), unitName},
    });
}

void Transaction::addStopUnit(const QString& unitName) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("stop")},
        {QStringLiteral("unit"), unitName},
    });
}

void Transaction::addCommentFstabLine(int lineNumber, const QString& expectedRawLine, const QString& markerDate) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("comment_fstab_line")},
        {QStringLiteral("lineNumber"), lineNumber},
        {QStringLiteral("expectedLine"), expectedRawLine},
        {QStringLiteral("markerDate"), markerDate},
    });
}

void Transaction::addWritePolkitRule(const QStringList& managedUnits) {
    QJsonArray unitsArr;
    for (const QString& unit : managedUnits) {
        unitsArr.append(unit);
    }
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("write_polkit_rule")},
        {QStringLiteral("units"), unitsArr},
    });
}

void Transaction::addRemovePolkitRule() {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("remove_polkit_rule")},
    });
}

void Transaction::addRestoreBackup(const QString& backupId) {
    m_ops.append(QJsonObject{
        {QStringLiteral("op"), QStringLiteral("restore_backup")},
        {QStringLiteral("backupId"), backupId},
    });
}

QJsonObject Transaction::toJson() const {
    return {
        {QStringLiteral("version"), 2},
        {QStringLiteral("description"), m_description},
        {QStringLiteral("ops"), m_ops},
    };
}

QByteArray Transaction::toJsonBytes() const {
    return QJsonDocument(toJson()).toJson(QJsonDocument::Compact);
}

} // namespace PlasmaQoL
