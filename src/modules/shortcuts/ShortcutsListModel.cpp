// SPDX-License-Identifier: GPL-3.0-or-later

#include "ShortcutsListModel.h"

#include <algorithm>

#include <KLocalizedString>

namespace PlasmaQoL {

ShortcutsListModel::ShortcutsListModel(QObject* parent) : QAbstractListModel(parent) {}

int ShortcutsListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_items.size());
}

QVariant ShortcutsListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const ShortcutAction& act = m_items.at(index.row());
    switch (role) {
    case UniqueKeyRole:
        return act.uniqueKey();
    case ComponentIdRole:
        return act.componentId;
    case ComponentNameRole:
        return act.componentName;
    case ActionIdRole:
        return act.actionId;
    case ActionNameRole:
        return act.actionName;
    case ActiveKeysRole:
        return act.activeKeys;
    case ActiveKeysLabelRole:
        return act.activeKeys.isEmpty() ? i18n("Unassigned") : act.activeKeys.join(QStringLiteral(", "));
    case DefaultKeysLabelRole:
        return act.defaultKeys.isEmpty() ? i18n("None") : act.defaultKeys.join(QStringLiteral(", "));
    case IsAssignedRole:
        return act.isAssigned();
    case IsCustomRole:
        return act.isCustom;
    case HasConflictRole:
        return act.hasConflict;
    case ConflictSummaryRole:
        return act.conflictDescriptions.join(QStringLiteral(" · "));
    case IsServiceShortcutRole:
        return act.isServiceShortcut;
    case IsCommandShortcutRole:
        return act.isCommandShortcut;
    case CommandExecRole:
        return act.commandExec;
    case IconNameRole:
        return act.iconName.isEmpty() ? QStringLiteral("preferences-desktop-keyboard-shortcuts") : act.iconName;
    case SubCategoryRole:
        return act.subCategory;
    default:
        return {};
    }
}

QHash<int, QByteArray> ShortcutsListModel::roleNames() const {
    return {
        {UniqueKeyRole, QByteArrayLiteral("uniqueKey")},
        {ComponentIdRole, QByteArrayLiteral("componentId")},
        {ComponentNameRole, QByteArrayLiteral("componentName")},
        {ActionIdRole, QByteArrayLiteral("actionId")},
        {ActionNameRole, QByteArrayLiteral("actionName")},
        {ActiveKeysRole, QByteArrayLiteral("activeKeys")},
        {ActiveKeysLabelRole, QByteArrayLiteral("activeKeysLabel")},
        {DefaultKeysLabelRole, QByteArrayLiteral("defaultKeysLabel")},
        {IsAssignedRole, QByteArrayLiteral("isAssigned")},
        {IsCustomRole, QByteArrayLiteral("isCustom")},
        {HasConflictRole, QByteArrayLiteral("hasConflict")},
        {ConflictSummaryRole, QByteArrayLiteral("conflictSummary")},
        {IsServiceShortcutRole, QByteArrayLiteral("isServiceShortcut")},
        {IsCommandShortcutRole, QByteArrayLiteral("isCommandShortcut")},
        {CommandExecRole, QByteArrayLiteral("commandExec")},
        {IconNameRole, QByteArrayLiteral("iconName")},
        {SubCategoryRole, QByteArrayLiteral("subCategory")},
    };
}

void ShortcutsListModel::setFilteredEntries(const QVector<ShortcutAction>& allActions, const QString& filterMode,
                                            const QString& componentFilter, const QString& searchQuery,
                                            const QString& subCategoryFilter) {
    const QString query = searchQuery.trimmed();
    QVector<ShortcutAction> filtered;
    filtered.reserve(allActions.size());

    const bool isGroupFilter = componentFilter.startsWith(QLatin1StringView("group:"));
    const QString groupKey = isGroupFilter ? componentFilter.mid(6) : QString();

    for (const ShortcutAction& act : allActions) {
        if (filterMode == QLatin1StringView("assigned") && !act.isAssigned()) {
            continue;
        }
        if (filterMode == QLatin1StringView("customized") && !act.isCustom) {
            continue;
        }
        if (filterMode == QLatin1StringView("conflicts") && !act.hasConflict) {
            continue;
        }
        if (isGroupFilter) {
            if (act.groupCategory != groupKey) {
                continue;
            }
        } else if (!componentFilter.isEmpty() && componentFilter != QLatin1StringView("__all__") &&
                   act.componentId != componentFilter) {
            continue;
        }
        if (!subCategoryFilter.isEmpty() && subCategoryFilter != QLatin1StringView("all") &&
            act.subCategory != subCategoryFilter) {
            continue;
        }
        if (!query.isEmpty()) {
            const bool matchText = act.actionName.contains(query, Qt::CaseInsensitive) ||
                                   act.componentName.contains(query, Qt::CaseInsensitive) ||
                                   act.actionId.contains(query, Qt::CaseInsensitive) ||
                                   act.commandExec.contains(query, Qt::CaseInsensitive) ||
                                   std::ranges::any_of(act.activeKeys, [&](const QString& k) {
                                       return k.contains(query, Qt::CaseInsensitive);
                                   });
            if (!matchText) {
                continue;
            }
        }
        filtered.push_back(act);
    }

    const int oldCount = static_cast<int>(m_items.size());
    beginResetModel();
    m_items = std::move(filtered);
    endResetModel();

    if (oldCount != static_cast<int>(m_items.size())) {
        Q_EMIT countChanged();
    }
}

} // namespace PlasmaQoL
