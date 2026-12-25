// SPDX-License-Identifier: GPL-3.0-or-later

#include "KWinRules.h"

#include <algorithm>

#include <KConfig>
#include <KConfigGroup>

namespace PlasmaQoL {

bool isValidRuleId(const QString& ruleId) {
    // KConfig keeps its own data in groups such as [$Version].
    if (ruleId.isEmpty() || ruleId == QLatin1StringView("General") || ruleId.startsWith(QLatin1Char('$'))) {
        return false;
    }
    return std::ranges::all_of(ruleId, [](const QChar ch) {
        return ch != QLatin1Char('[') && ch != QLatin1Char(']') && ch != QLatin1Char('\n') && ch != QLatin1Char('\r') &&
               ch != QLatin1Char(',');
    });
}

namespace {

QStringList validUniqueIds(const QStringList& ids) {
    QStringList unique;
    unique.reserve(ids.size());
    for (const QString& raw : ids) {
        const QString trimmed = raw.trimmed();
        if (isValidRuleId(trimmed) && !unique.contains(trimmed)) {
            unique.append(trimmed);
        }
    }
    return unique;
}

} // namespace

bool usesOrderList(const KConfig& cfg) {
    const KConfigGroup general = cfg.group(QStringLiteral("General"));
    if (!validUniqueIds(general.readEntry(QStringLiteral("rules"), QStringList{})).isEmpty()) {
        return false;
    }
    if (general.hasKey(QStringLiteral("Order"))) {
        return true;
    }
    return std::ranges::any_of(cfg.groupList(), [&cfg](const QString& id) {
        return isValidRuleId(id) && cfg.group(id).hasKey(QStringLiteral("decorationpolicyrule"));
    });
}

QStringList readActiveRuleIds(const KConfig& cfg) {
    const KConfigGroup general = cfg.group(QStringLiteral("General"));
    if (usesOrderList(cfg)) {
        // Entries without a group here are rules from the system-wide file, so they stay in the list.
        QStringList ids = validUniqueIds(general.readEntry(QStringLiteral("Order"), QStringList{}));
        // KWin also applies rules missing from the list, and puts them first.
        const QStringList groups = cfg.groupList();
        for (const QString& id : groups) {
            if (isValidRuleId(id) && !ids.contains(id)) {
                ids.prepend(id);
            }
        }
        return ids;
    }

    QStringList ids = validUniqueIds(general.readEntry(QStringLiteral("rules"), QStringList{}));

    // Fallback for legacy Plasma 5 numeric kwinrulesrc files where only count= is set.
    if (ids.isEmpty()) {
        const int count = general.readEntry(QStringLiteral("count"), 0);
        for (int i = 1; i <= count; ++i) {
            const QString numId = QString::number(i);
            if (cfg.hasGroup(numId)) {
                ids.append(numId);
            }
        }
    }
    return ids;
}

void writeActiveRuleIds(KConfig& cfg, const QStringList& ids, bool orderList) {
    KConfigGroup general = cfg.group(QStringLiteral("General"));
    if (orderList) {
        // Leave rules= and count= alone: empty values there hide the ones in the system-wide file.
        general.writeEntry(QStringLiteral("Order"), ids);
        return;
    }
    general.writeEntry(QStringLiteral("rules"), ids);
    general.writeEntry(QStringLiteral("count"), static_cast<int>(ids.size()));
}

} // namespace PlasmaQoL
