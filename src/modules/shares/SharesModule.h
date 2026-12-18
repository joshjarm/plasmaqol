// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>

#include "MountMonitor.h"
#include "SharesListModel.h"

namespace PlasmaQoL {

class ModuleRegistry;
class SettingsStore;

class SharesModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* managedModel READ managedModel CONSTANT)
    Q_PROPERTY(QObject* externalModel READ externalModel CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int mountedCount READ mountedCount NOTIFY countsChanged)
    Q_PROPERTY(int problemCount READ problemCount NOTIFY countsChanged)
    Q_PROPERTY(int managedCount READ managedCount NOTIFY countsChanged)
    Q_PROPERTY(int externalCount READ externalCount NOTIFY countsChanged)
    Q_PROPERTY(bool passwordlessEnabled READ passwordlessEnabled NOTIFY passwordlessEnabledChanged)
    Q_PROPERTY(QString lastCheckedLabel READ lastCheckedLabel NOTIFY lastCheckedChanged)
    Q_PROPERTY(QString selectedShareId READ selectedShareId WRITE setSelectedShareId NOTIFY selectedShareIdChanged)

  public:
    explicit SharesModule(ModuleRegistry* registry = nullptr, SettingsStore* settings = nullptr,
                          const MountMonitorConfig& monitorConfig = MountMonitorConfig{}, QObject* parent = nullptr);

    QObject* managedModel() { return &m_managedModel; }
    QObject* externalModel() { return &m_externalModel; }

    int totalCount() const;
    int mountedCount() const;
    int problemCount() const;
    int managedCount() const;
    int externalCount() const;
    bool passwordlessEnabled() const;
    QString lastCheckedLabel() const;

    QString selectedShareId() const { return m_selectedShareId; }
    void setSelectedShareId(const QString& shareId);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openInDolphin(const QString& mountPoint);
    Q_INVOKABLE void openSelectedShare();
    Q_INVOKABLE bool copyToClipboard(const QString& text);
    Q_INVOKABLE QString fstabLineForShare(const QString& shareId) const;

  Q_SIGNALS:
    void countsChanged();
    void passwordlessEnabledChanged();
    void lastCheckedChanged();
    void selectedShareIdChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private Q_SLOTS:
    void onEntriesUpdated(const QVector<PlasmaQoL::ShareEntry>& entries);
    void onFilterChanged();

  private:
    void rebuildFilteredModels();
    void syncRegistryBadge();

    ModuleRegistry* m_registry = nullptr;
    SettingsStore* m_settings = nullptr;
    MountMonitor m_monitor;
    SharesListModel m_managedModel;
    SharesListModel m_externalModel;

    QVector<ShareEntry> m_allEntries;
    int m_managedCount = 0;
    int m_externalCount = 0;
    int m_mountedCount = 0;
    int m_problemCount = 0;
    bool m_passwordlessEnabled = false;
    QDateTime m_lastChecked;
    QString m_selectedShareId;
};

} // namespace PlasmaQoL
