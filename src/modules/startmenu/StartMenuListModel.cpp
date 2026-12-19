// SPDX-License-Identifier: GPL-3.0-or-later

#include "StartMenuListModel.h"

namespace PlasmaQoL {

StartMenuListModel::StartMenuListModel(QObject* parent) : QAbstractListModel(parent) {}

int StartMenuListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_items.size());
}

QVariant StartMenuListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const DesktopAppEntry& item = m_items.at(index.row());
    switch (role) {
    case DesktopIdRole:
        return item.desktopId;
    case NameRole:
        return item.name;
    case CommentRole:
        return item.comment;
    case IconNameRole:
        return item.iconName.isEmpty() ? QStringLiteral("application-x-executable") : item.iconName;
    case CategoriesRole:
        return item.categories;
    case PrimaryCategoryRole:
        return item.primaryCategory;
    case HiddenRole:
        return item.hidden;
    case HasOverrideRole:
        return item.hasOverride;
    case IsUserOnlyRole:
        return item.isUserOnly;
    case SourceKindRole:
        return item.sourceKind;
    default:
        return {};
    }
}

QHash<int, QByteArray> StartMenuListModel::roleNames() const {
    return {
        {DesktopIdRole, QByteArrayLiteral("desktopId")},   {NameRole, QByteArrayLiteral("name")},
        {CommentRole, QByteArrayLiteral("comment")},       {IconNameRole, QByteArrayLiteral("iconName")},
        {CategoriesRole, QByteArrayLiteral("categories")}, {PrimaryCategoryRole, QByteArrayLiteral("primaryCategory")},
        {HiddenRole, QByteArrayLiteral("hidden")},         {HasOverrideRole, QByteArrayLiteral("hasOverride")},
        {IsUserOnlyRole, QByteArrayLiteral("isUserOnly")}, {SourceKindRole, QByteArrayLiteral("sourceKind")},
    };
}

void StartMenuListModel::setFilteredEntries(const QVector<DesktopAppEntry>& allEntries, const QString& filterMode,
                                            const QString& categoryFilter, const QString& searchQuery) {
    const QString query = searchQuery.trimmed();
    QVector<DesktopAppEntry> filtered;
    filtered.reserve(allEntries.size());

    for (const DesktopAppEntry& item : allEntries) {
        if (filterMode == QLatin1StringView("visible") && item.hidden) {
            continue;
        }
        if (filterMode == QLatin1StringView("hidden") && !item.hidden) {
            continue;
        }
        if (filterMode == QLatin1StringView("customized") && !item.hasOverride) {
            continue;
        }
        if (!categoryFilter.isEmpty() && categoryFilter != QLatin1StringView("__all__") &&
            item.primaryCategory != categoryFilter) {
            continue;
        }
        if (!query.isEmpty()) {
            const bool matched = item.name.contains(query, Qt::CaseInsensitive) ||
                                 item.comment.contains(query, Qt::CaseInsensitive) ||
                                 item.desktopId.contains(query, Qt::CaseInsensitive) ||
                                 item.primaryCategory.contains(query, Qt::CaseInsensitive);
            if (!matched) {
                continue;
            }
        }
        filtered.push_back(item);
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
