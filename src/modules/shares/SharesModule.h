// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>

namespace PlasmaQoL {

class ModuleRegistry;

class SharesModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int mountedCount READ mountedCount NOTIFY countsChanged)
    Q_PROPERTY(int problemCount READ problemCount NOTIFY countsChanged)
    Q_PROPERTY(int managedCount READ managedCount NOTIFY countsChanged)
    Q_PROPERTY(int externalCount READ externalCount NOTIFY countsChanged)
    Q_PROPERTY(bool passwordlessEnabled READ passwordlessEnabled NOTIFY passwordlessEnabledChanged)
    Q_PROPERTY(QString lastCheckedLabel READ lastCheckedLabel NOTIFY lastCheckedChanged)

  public:
    explicit SharesModule(ModuleRegistry* registry = nullptr, QObject* parent = nullptr);

    int totalCount() const;
    int mountedCount() const;
    int problemCount() const;
    int managedCount() const;
    int externalCount() const;
    bool passwordlessEnabled() const;
    QString lastCheckedLabel() const;

    Q_INVOKABLE void refresh();

  Q_SIGNALS:
    void countsChanged();
    void passwordlessEnabledChanged();
    void lastCheckedChanged();

  private:
    void syncRegistryBadge();

    ModuleRegistry* m_registry = nullptr;
    int m_managedCount = 0;
    int m_externalCount = 0;
    int m_mountedCount = 0;
    int m_problemCount = 0;
    bool m_passwordlessEnabled = false;
    QDateTime m_lastChecked;
};

} // namespace PlasmaQoL
