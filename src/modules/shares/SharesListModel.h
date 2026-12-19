// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>

#include "Share.h"

namespace PlasmaQoL {

class SharesListModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

  public:
    enum Roles {
        ShareIdRole = Qt::UserRole + 1,
        DisplayNameRole,
        ServerRole,
        ShareNameRole,
        UncPathRole,
        MountPointRole,
        ManagedRole,
        StatusRole,
        StatusLabelRole,
        IsMountedRole,
        IsProblemRole,
        ModeRole,
        ModeLabelRole,
        HasUsageRole,
        UsageRatioRole,
        UsageTextRole,
        StatusDetailRole,
        ErrorSummaryRole,
        FstabLineNumberRole,
        ExternalSourceTagRole,
        FstabLineRole,
        MountUnitNameRole,
        AutomountUnitNameRole,
        NegotiatedDialectRole,
        ExternalInlineCredsRole,
        WolMacRole,
        HasWolRole,
        AllowedNetworksRole,
        NetworkAllowedRole,
        NetworkStatusNoteRole,
        ReadOnlyRole,
    };

    explicit SharesListModel(bool managedOnly, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const;

    void setEntries(const QVector<ShareEntry>& allEntries, const QString& filter);
    const ShareEntry* entryById(const QString& shareId) const;
    Q_INVOKABLE QVariantMap itemAt(int row) const;

  Q_SIGNALS:
    void countChanged();

  private:
    static bool matchesFilter(const ShareEntry& entry, const QString& filter);

    bool m_managedOnly = true;
    QVector<ShareEntry> m_items;
};

} // namespace PlasmaQoL
