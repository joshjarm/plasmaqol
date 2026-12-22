// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>

#include "DesktopEntryItem.h"

namespace PlasmaQoL {

class StartMenuListModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

  public:
    enum Roles {
        DesktopIdRole = Qt::UserRole + 1,
        NameRole,
        CommentRole,
        IconNameRole,
        CategoriesRole,
        PrimaryCategoryRole,
        HiddenRole,
        HasOverrideRole,
        IsUserOnlyRole,
        IsFavoriteRole,
        SourceKindRole,
    };

    explicit StartMenuListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }

    void setFilteredEntries(const QVector<DesktopAppEntry>& allEntries, const QString& filterMode,
                            const QString& categoryFilter, const QString& searchQuery,
                            const QStringList& customCategoryDesktopIds = {});

  Q_SIGNALS:
    void countChanged();

  private:
    QVector<DesktopAppEntry> m_items;
};

} // namespace PlasmaQoL
