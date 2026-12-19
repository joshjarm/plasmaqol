// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "MountMonitor.h"
#include "NetworkDiscovery.h"
#include "NetworkWatcher.h"
#include "Notifier.h"
#include "PlacesManager.h"
#include "PrivilegedBroker.h"
#include "SharesListModel.h"
#include "SmbClientProbe.h"
#include "WakeOnLan.h"

namespace PlasmaQoL {

class ModuleRegistry;
class SettingsStore;

class SharesModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* managedModel READ managedModel CONSTANT)
    Q_PROPERTY(QObject* externalModel READ externalModel CONSTANT)
    Q_PROPERTY(QObject* discoveryModel READ discoveryModel CONSTANT)
    Q_PROPERTY(bool probeBusy READ probeBusy NOTIFY probeBusyChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int mountedCount READ mountedCount NOTIFY countsChanged)
    Q_PROPERTY(int problemCount READ problemCount NOTIFY countsChanged)
    Q_PROPERTY(int managedCount READ managedCount NOTIFY countsChanged)
    Q_PROPERTY(int externalCount READ externalCount NOTIFY countsChanged)
    Q_PROPERTY(bool passwordlessEnabled READ passwordlessEnabled NOTIFY passwordlessEnabledChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool helperInstalled READ helperInstalled CONSTANT)
    Q_PROPERTY(QString lastCheckedLabel READ lastCheckedLabel NOTIFY lastCheckedChanged)
    Q_PROPERTY(QString selectedShareId READ selectedShareId WRITE setSelectedShareId NOTIFY selectedShareIdChanged)
    Q_PROPERTY(QString activeDetailsShareId READ activeDetailsShareId WRITE setActiveDetailsShareId NOTIFY
                   activeDetailsShareIdChanged)
    Q_PROPERTY(int currentUid READ currentUid CONSTANT)
    Q_PROPERTY(int currentGid READ currentGid CONSTANT)
    Q_PROPERTY(bool systemdCredsAvailable READ systemdCredsAvailable CONSTANT)
    Q_PROPERTY(bool tpm2Available READ tpm2Available CONSTANT)
    Q_PROPERTY(QVariantList networkProfiles READ networkProfiles NOTIFY networksChanged)
    Q_PROPERTY(QString activeNetworkSummary READ activeNetworkSummary NOTIFY networksChanged)

  public:
    explicit SharesModule(ModuleRegistry* registry = nullptr, SettingsStore* settings = nullptr,
                          MountMonitorConfig monitorConfig = MountMonitorConfig{}, QObject* parent = nullptr);

    QObject* managedModel() { return &m_managedModel; }
    QObject* externalModel() { return &m_externalModel; }
    QObject* discoveryModel() { return &m_discovery; }
    bool probeBusy() const { return m_probe.busy(); }

    int totalCount() const;
    int mountedCount() const;
    int problemCount() const;
    int managedCount() const;
    int externalCount() const;
    bool passwordlessEnabled() const;
    bool busy() const { return m_busy; }
    bool helperInstalled() const { return m_broker.isHelperInstalled(); }
    QString lastCheckedLabel() const;

    int currentUid() const;
    int currentGid() const;
    bool systemdCredsAvailable() const;
    bool tpm2Available() const;
    QVariantList networkProfiles() const;
    QString activeNetworkSummary() const;

    QString selectedShareId() const { return m_selectedShareId; }
    void setSelectedShareId(const QString& shareId);

    QString activeDetailsShareId() const { return m_activeDetailsShareId; }
    void setActiveDetailsShareId(const QString& shareId);

    Notifier* notifier() { return &m_notifier; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void openInDolphin(const QString& mountPoint);
    Q_INVOKABLE void openSelectedShare();
    Q_INVOKABLE bool copyToClipboard(const QString& text);
    Q_INVOKABLE QString fstabLineForShare(const QString& shareId) const;

    // Wizard & transaction helpers
    Q_INVOKABLE QVariantMap parseServerInput(const QString& rawInput) const;
    Q_INVOKABLE QString suggestMountPoint(const QString& shareName) const;
    Q_INVOKABLE QString checkMountPointWarning(const QString& mountPoint,
                                               const QString& ignoreShareId = QString()) const;
    Q_INVOKABLE QVariantMap validateDraftShare(const QVariantMap& draft) const;
    Q_INVOKABLE QVariantList buildReviewPreview(const QVariantList& drafts, bool updateCredentials) const;
    Q_INVOKABLE QString fstabLinesForDrafts(const QVariantList& drafts) const;
    Q_INVOKABLE QString allFilesTextForDrafts(const QVariantList& drafts, bool updateCredentials) const;

    Q_INVOKABLE void startDiscovery();
    Q_INVOKABLE void stopDiscovery();
    Q_INVOKABLE void testConnection(const QString& server, bool guest, const QString& username, const QString& password,
                                    const QString& domain = QString());

    Q_INVOKABLE void applyDraftShares(const QVariantList& drafts, const QString& password, bool updateCredentials,
                                      const QString& editingShareId = QString());
    Q_INVOKABLE void removeShare(const QString& shareId, bool removeEmptyDir = true);
    Q_INVOKABLE void toggleMount(const QString& shareId, bool currentlyMounted, bool ignoreNetworkPolicy = false);
    Q_INVOKABLE void mountAll();
    Q_INVOKABLE void wakeShare(const QString& shareId, bool mountAfterWake = false);
    Q_INVOKABLE void refreshNetworks();
    Q_INVOKABLE QVariantMap exportManagedSharesToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap previewImportProfile(const QString& filePathOrUrl) const;
    Q_INVOKABLE void applyImportedShares(const QVariantList& importItems);
    Q_INVOKABLE QVariantList managedSummaryList() const;
    Q_INVOKABLE QVariantMap shareDetails(const QString& shareId) const;
    Q_INVOKABLE QString loadShareLogs(const QString& shareId) const;
    Q_INVOKABLE QVariantMap diagnoseShare(const QString& shareId, const QString& logs) const;
    Q_INVOKABLE void updateSharePassword(const QString& shareId, const QString& newPassword);
    Q_INVOKABLE void applyQuickFix(const QString& shareId, const QString& actionId);
    Q_INVOKABLE QVariantMap shareForEdit(const QString& shareId) const;
    Q_INVOKABLE QVariantMap takeOverPreview(const QString& externalShareId) const;
    Q_INVOKABLE void takeOverExternalShare(const QString& externalShareId, const QString& newPassword = QString());
    Q_INVOKABLE QVariantList listBackups() const;
    Q_INVOKABLE void restoreBackup(const QString& backupId);
    Q_INVOKABLE void setPasswordlessMountEnabled(bool enabled);
    Q_INVOKABLE QString previewPolkitRule() const;
    Q_INVOKABLE bool isShareAlreadyAdded(const QString& server, const QString& shareName) const;
    Q_INVOKABLE QString existingShareLabel(const QString& server, const QString& shareName) const;

  Q_SIGNALS:
    void countsChanged();
    void passwordlessEnabledChanged();
    void busyChanged();
    void probeBusyChanged();
    void lastCheckedChanged();
    void selectedShareIdChanged();
    void activeDetailsShareIdChanged();
    void openShareDetailsRequested(const QString& shareId);
    void statusBannerRequested(const QString& message, bool isError);
    void applyFinished(bool ok, const QString& errorMessage);
    void backupsChanged();
    void connectionTestFinished(const QVariantMap& result);
    void networksChanged();

  private Q_SLOTS:
    void onEntriesUpdated(const QVector<PlasmaQoL::ShareEntry>& entries);
    void onFilterChanged();
    void onBrokerFinished(const PlasmaQoL::BrokerResult& result);
    void onNetworksChanged();
    void onWakeFinished(const QString& shareId, bool online, const QString& message);

  private:
    enum class PendingActionKind {
        None,
        AddOrEdit,
        Remove,
        PolkitToggle,
        RestoreBackup,
    };

    void rebuildFilteredModels();
    void syncRegistryBadge();
    void setBusy(bool busy);
    Share shareFromVariantMap(const QVariantMap& map) const;
    const ShareEntry* findEntryById(const QString& shareId) const;
    QStringList allManagedUnitNames() const;
    void callSystemdUnitAction(const QString& unitName, const QString& method, const QString& displayName,
                               bool interactive, bool emitBanner);

    ModuleRegistry* m_registry = nullptr;
    SettingsStore* m_settings = nullptr;
    MountMonitor m_monitor;
    NetworkDiscovery m_discovery;
    NetworkWatcher m_networkWatcher;
    SmbClientProbe m_probe;
    WakeOnLan m_wol;
    Notifier m_notifier;
    PrivilegedBroker m_broker;
    PlacesManager m_places;
    SharesListModel m_managedModel;
    SharesListModel m_externalModel;

    QVector<ShareEntry> m_allEntries;
    int m_managedCount = 0;
    int m_externalCount = 0;
    int m_mountedCount = 0;
    int m_problemCount = 0;
    bool m_passwordlessEnabled = false;
    bool m_busy = false;
    QDateTime m_lastChecked;
    QString m_selectedShareId;
    QString m_activeDetailsShareId;
    bool m_initialStatusRecorded = false;
    QHash<QString, ShareStatus> m_lastKnownStatus;
    QHash<QString, QString> m_decodedErrorCache;
    QSet<QString> m_pendingLogDecodes;
    QSet<QString> m_pendingMountAfterWake;
    QSet<QString> m_pausedByNetworkRule;

    PendingActionKind m_pendingKind = PendingActionKind::None;
    QVector<Share> m_pendingShares;
    QVector<Share> m_pendingRemovedShares;
};

} // namespace PlasmaQoL
