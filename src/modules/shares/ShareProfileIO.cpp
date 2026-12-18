// SPDX-License-Identifier: GPL-3.0-or-later

#include "ShareProfileIO.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <KLocalizedString>

#include "SettingsStore.h"
#include "UnitGenerator.h"

namespace PlasmaQoL {

QByteArray ShareProfileIO::exportToJson(const QVector<Share>& shares) {
    QJsonArray sharesArr;
    for (Share copy : shares) {
        // Portable export: strip local credentialFile path and never include secrets.
        copy.auth.credentialFile.clear();
        QJsonObject item = copy.toJson();
        if (item.contains(QStringLiteral("auth"))) {
            QJsonObject authObj = item.value(QStringLiteral("auth")).toObject();
            authObj.remove(QStringLiteral("credentialFile"));
            authObj.remove(QStringLiteral("password"));
            item.insert(QStringLiteral("auth"), authObj);
        }
        sharesArr.append(item);
    }

    const QJsonObject root{
        {QStringLiteral("format"), QString::fromLatin1(kFormatId)},
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("exportedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("secretsExcluded"), true},
        {QStringLiteral("shares"), sharesArr},
    };
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

ShareImportParseResult ShareProfileIO::parseFromJson(const QByteArray& jsonBytes, int targetUid, int targetGid) {
    ShareImportParseResult res;

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        res.errorMessage = i18n("Could not parse JSON profile: %1", parseErr.errorString());
        return res;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        res.errorMessage = i18n("This file is not a PlasmaQoL Network Shares export profile.");
        return res;
    }

    const int version = root.value(QStringLiteral("schemaVersion")).toInt(0);
    if (version != kSchemaVersion) {
        res.errorMessage = i18n("Unsupported profile schema version: %1", version);
        return res;
    }

    const QJsonArray arr = root.value(QStringLiteral("shares")).toArray();
    if (arr.isEmpty()) {
        res.errorMessage = i18n("This export profile does not contain any shares.");
        return res;
    }

    for (qsizetype i = 0; i < arr.size(); ++i) {
        if (!arr.at(i).isObject()) {
            res.errorMessage = i18n("Share entry #%1 is malformed.", i + 1);
            return res;
        }
        QJsonObject obj = arr.at(i).toObject();
        // Assign a fresh ID on import so imported shares never collide with local IDs.
        obj.insert(QStringLiteral("id"), QUuid::createUuid().toString(QUuid::WithoutBraces));
        auto parsed = Share::fromJson(obj);
        if (!parsed.has_value()) {
            res.errorMessage =
                i18n("Share entry #%1 is missing required fields (server, share name, or mount point).", i + 1);
            return res;
        }

        Share share = *parsed;
        share.mountPoint = SettingsStore::normalizeMountBase(share.mountPoint);
        share.auth.credentialFile.clear();
        share.options.uid = targetUid;
        share.options.gid = targetGid;

        const ShareValidationResult validation = UnitGenerator::validateShare(share);
        if (!validation.valid) {
            res.errorMessage = i18n("Share \"%1\" failed validation: %2", share.displayName,
                                    validation.errors.join(QStringLiteral("; ")));
            return res;
        }

        res.shares.push_back(share);
    }

    res.ok = true;
    return res;
}

bool ShareProfileIO::writeExportFile(const QString& filePath, const QVector<Share>& shares, QString* errorOut) {
    QFile f(filePath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write export file: %1", f.errorString());
        }
        return false;
    }
    const QByteArray payload = exportToJson(shares);
    if (f.write(payload) != payload.size()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Failed while writing export file: %1", f.errorString());
        }
        return false;
    }
    return true;
}

ShareImportParseResult ShareProfileIO::readImportFile(const QString& filePath, int targetUid, int targetGid) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        ShareImportParseResult res;
        res.errorMessage = i18n("Could not open profile file: %1", f.errorString());
        return res;
    }
    return parseFromJson(f.readAll(), targetUid, targetGid);
}

} // namespace PlasmaQoL
