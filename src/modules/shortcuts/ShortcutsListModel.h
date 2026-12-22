// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>

#include "ShortcutEntry.h"

namespace PlasmaQoL {

class ShortcutsListModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

  public:
    enum Roles {
        UniqueKeyRole = Qt::UserRole + 1,
        ComponentIdRole,
        ComponentNameRole,
        ActionIdRole,
        ActionNameRole,
        ActiveKeysRole,
        ActiveKeysLabelRole,
        DefaultKeysLabelRole,
        IsAssignedRole,
        IsCustomRole,
        HasConflictRole,
        ConflictSummaryRole,
        IsServiceShortcutRole,
        IsCommandShortcutRole,
        CommandExecRole,
        IconNameRole,
        SubCategoryRole,
    };

    explicit ShortcutsListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }

    void setFilteredEntries(const QVector<ShortcutAction>& allActions, const QString& filterMode,
                            const QString& componentFilter, const QString& searchQuery,
                            const QString& subCategoryFilter = QString());

  Q_SIGNALS:
    void countChanged();

  private:
    QVector<ShortcutAction> m_items;
};

} // namespace PlasmaQoL
