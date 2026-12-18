// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace PlasmaQoL {

struct ModuleInfo {
    enum class Status {
        Ready,
        Soon,
    };

    QString id;
    QString name;
    QString subtitle;
    QString description;
    QString iconName;
    Status status = Status::Soon;
    int badgeCount = 0;
};

class ModuleRegistry : public QAbstractListModel {
    Q_OBJECT

  public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        SubtitleRole,
        DescriptionRole,
        IconNameRole,
        IsReadyRole,
        StatusLabelRole,
        BadgeCountRole,
    };

    explicit ModuleRegistry(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void registerModule(const ModuleInfo& info);
    void registerDefaultModules();

    Q_INVOKABLE bool setBadgeCount(const QString& moduleId, int count);
    Q_INVOKABLE QVariantMap moduleById(const QString& moduleId) const;
    Q_INVOKABLE int indexOf(const QString& moduleId) const;

    const QVector<ModuleInfo>& modules() const { return m_modules; }

  private:
    QVector<ModuleInfo> m_modules;
};

} // namespace PlasmaQoL
