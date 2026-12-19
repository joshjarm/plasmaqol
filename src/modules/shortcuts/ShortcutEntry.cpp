// SPDX-License-Identifier: GPL-3.0-or-later

#include "ShortcutEntry.h"

#include <algorithm>

#include <QDateTime>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>

#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

QString unescapeKConfigValue(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    for (qsizetype i = 0; i < raw.size(); ++i) {
        if (raw.at(i) == QLatin1Char('\\') && i + 1 < raw.size()) {
            const QChar next = raw.at(i + 1);
            if (next == QLatin1Char('t')) {
                out.append(QLatin1Char('\t'));
                ++i;
                continue;
            }
            if (next == QLatin1Char('s')) {
                out.append(QLatin1Char(' '));
                ++i;
                continue;
            }
            if (next == QLatin1Char('n')) {
                out.append(QLatin1Char('\n'));
                ++i;
                continue;
            }
            if (next == QLatin1Char('\\')) {
                out.append(QLatin1Char('\\'));
                ++i;
                continue;
            }
        }
        out.append(raw.at(i));
    }
    return out;
}

/// Split a KConfig comma-separated shortcut triple (<active>,<default>,<friendlyName>),
/// respecting escaped commas (\,).
QStringList splitKConfigTriple(const QString& value) {
    QStringList parts;
    QString current;
    for (qsizetype i = 0; i < value.size(); ++i) {
        if (value.at(i) == QLatin1Char('\\') && i + 1 < value.size()) {
            const QChar next = value.at(i + 1);
            if (next == QLatin1Char('\\')) {
                current.append(QStringLiteral("\\\\"));
                ++i;
                continue;
            }
            if (next == QLatin1Char(',')) {
                current.append(QLatin1Char(','));
                ++i;
                continue;
            }
        }
        if (value.at(i) == QLatin1Char(',') && parts.size() < 2) {
            parts.append(current);
            current.clear();
            continue;
        }
        current.append(value.at(i));
    }
    parts.append(current);
    return parts;
}

QStringList parseKeyListField(const QString& field) {
    const QString unescaped = unescapeKConfigValue(field).trimmed();
    if (unescaped.isEmpty() || unescaped.compare(QLatin1StringView("none"), Qt::CaseInsensitive) == 0) {
        return {};
    }

    QStringList keys;
    for (const QString& rawKey : unescaped.split(QLatin1Char('\t'), Qt::SkipEmptyParts)) {
        const QString trimmed = rawKey.trimmed();
        if (trimmed.isEmpty() || trimmed.compare(QLatin1StringView("none"), Qt::CaseInsensitive) == 0) {
            continue;
        }
        keys.append(ShortcutConfigIO::normalizeKeySequence(trimmed));
    }
    keys.removeDuplicates();
    return keys;
}

} // namespace

QString ShortcutConfigIO::normalizeKeySequence(const QString& raw) {
    QString trimmed = raw.trimmed();
    if (trimmed.isEmpty() || trimmed.compare(QLatin1StringView("none"), Qt::CaseInsensitive) == 0) {
        return {};
    }
    const QKeySequence seq = QKeySequence::fromString(trimmed, QKeySequence::PortableText);
    if (!seq.isEmpty()) {
        return seq.toString(QKeySequence::PortableText);
    }
    return trimmed;
}

void ShortcutConfigIO::computeConflicts(QVector<ShortcutAction>& actions) {
    // Map normalized key combo -> indices of actions currently bound to it
    QHash<QString, QVector<qsizetype>> keyOwners;

    for (qsizetype i = 0; i < actions.size(); ++i) {
        ShortcutAction& act = actions[i];
        act.isCustom = (act.activeKeys != act.defaultKeys);
        act.hasConflict = false;
        act.conflictDescriptions.clear();

        for (const QString& key : act.activeKeys) {
            const QString norm = normalizeKeySequence(key);
            if (!norm.isEmpty()) {
                keyOwners[norm].push_back(i);
            }
        }
    }

    for (auto it = keyOwners.cbegin(); it != keyOwners.cend(); ++it) {
        const QVector<qsizetype>& owners = it.value();
        if (owners.size() < 2) {
            continue;
        }
        for (const qsizetype idx : owners) {
            actions[idx].hasConflict = true;
            for (const qsizetype otherIdx : owners) {
                if (otherIdx == idx) {
                    continue;
                }
                const ShortcutAction& other = actions.at(otherIdx);
                const QString desc = i18n("%1 · %2 (%3)", other.componentName, other.actionName, it.key());
                if (!actions[idx].conflictDescriptions.contains(desc)) {
                    actions[idx].conflictDescriptions.append(desc);
                }
            }
        }
    }
}

QVector<ShortcutAction> ShortcutConfigIO::parseText(const QString& content) {
    struct RawGroup {
        QString id;
        QString friendlyName;
        QVector<QPair<QString, QString>> entries;
    };

    QVector<RawGroup> groups;
    RawGroup* current = nullptr;

    for (const QString& rawLine : content.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            const QString groupName = line.mid(1, line.size() - 2).trimmed();
            // Skip nested sub-groups like [services][foo.desktop] which are metadata markers
            if (groupName.isEmpty() || groupName.contains(QLatin1StringView("]["))) {
                current = nullptr;
                continue;
            }
            groups.push_back(RawGroup{.id = groupName, .friendlyName = groupName, .entries = {}});
            current = &groups.back();
            continue;
        }
        if (current == nullptr) {
            continue;
        }
        const qsizetype eqIdx = line.indexOf(QLatin1Char('='));
        if (eqIdx <= 0) {
            continue;
        }
        const QString key = line.left(eqIdx).trimmed();
        const QString val = line.mid(eqIdx + 1);
        if (key == QLatin1StringView("_k_friendly_name")) {
            const QString friendly = unescapeKConfigValue(val).trimmed();
            if (!friendly.isEmpty()) {
                current->friendlyName = friendly;
            }
            continue;
        }
        if (key.startsWith(QLatin1StringView("_k_"))) {
            continue;
        }
        current->entries.push_back({key, val});
    }

    QVector<ShortcutAction> actions;
    for (const RawGroup& grp : groups) {
        for (const auto& [actionId, rawVal] : grp.entries) {
            const QStringList triple = splitKConfigTriple(rawVal);
            if (triple.size() < 2) {
                continue;
            }
            ShortcutAction act;
            act.componentId = grp.id;
            act.componentName = grp.friendlyName;
            act.actionId = actionId;
            act.activeKeys = parseKeyListField(triple.at(0));
            act.defaultKeys = parseKeyListField(triple.at(1));
            act.actionName = (triple.size() >= 3 && !triple.at(2).trimmed().isEmpty())
                                 ? unescapeKConfigValue(triple.at(2)).trimmed()
                                 : actionId;
            actions.push_back(std::move(act));
        }
    }

    std::ranges::sort(actions, [](const ShortcutAction& a, const ShortcutAction& b) {
        const int cmpComp = QString::compare(a.componentName, b.componentName, Qt::CaseInsensitive);
        if (cmpComp != 0) {
            return cmpComp < 0;
        }
        return QString::compare(a.actionName, b.actionName, Qt::CaseInsensitive) < 0;
    });

    computeConflicts(actions);
    return actions;
}

QVector<ShortcutAction> ShortcutConfigIO::parseFile(const QString& filePath) {
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return parseText(QString::fromUtf8(f.readAll()));
}

QByteArray ShortcutConfigIO::exportToJson(const QVector<ShortcutAction>& actions, bool customizedOnly) {
    QJsonArray arr;
    for (const ShortcutAction& act : actions) {
        if (customizedOnly && !act.isCustom) {
            continue;
        }
        QJsonArray keysArr;
        for (const QString& key : act.activeKeys) {
            keysArr.append(key);
        }
        arr.append(QJsonObject{
            {QStringLiteral("componentId"), act.componentId},
            {QStringLiteral("componentName"), act.componentName},
            {QStringLiteral("actionId"), act.actionId},
            {QStringLiteral("actionName"), act.actionName},
            {QStringLiteral("activeKeys"), keysArr},
        });
    }

    const QJsonObject root{
        {QStringLiteral("format"), QString::fromLatin1(kFormatId)},
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("exportedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("customizedOnly"), customizedOnly},
        {QStringLiteral("shortcuts"), arr},
    };
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

ShortcutImportResult ShortcutConfigIO::parseImportJson(const QByteArray& jsonBytes) {
    ShortcutImportResult res;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        res.errorMessage = i18n("Could not parse shortcuts JSON: %1", err.errorString());
        return res;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        res.errorMessage = i18n("This file is not a PlasmaQoL Shortcuts export.");
        return res;
    }
    if (root.value(QStringLiteral("schemaVersion")).toInt(0) != kSchemaVersion) {
        res.errorMessage = i18n("Unsupported shortcuts export schema version.");
        return res;
    }

    const QJsonArray arr = root.value(QStringLiteral("shortcuts")).toArray();
    for (const auto& itemVal : arr) {
        if (!itemVal.isObject()) {
            continue;
        }
        const QJsonObject obj = itemVal.toObject();
        const QString compId = obj.value(QStringLiteral("componentId")).toString().trimmed();
        const QString actId = obj.value(QStringLiteral("actionId")).toString().trimmed();
        if (compId.isEmpty() || actId.isEmpty()) {
            continue;
        }
        QStringList keys;
        for (const auto& kv : obj.value(QStringLiteral("activeKeys")).toArray()) {
            const QString norm = normalizeKeySequence(kv.toString());
            if (!norm.isEmpty()) {
                keys.append(norm);
            }
        }
        keys.removeDuplicates();
        res.entries.push_back(ShortcutImportEntry{
            .componentId = compId,
            .actionId = actId,
            .activeKeys = std::move(keys),
        });
    }

    if (res.entries.isEmpty()) {
        res.errorMessage = i18n("No valid shortcut bindings were found in this file.");
        return res;
    }

    res.ok = true;
    return res;
}

} // namespace PlasmaQoL
