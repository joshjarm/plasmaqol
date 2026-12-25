// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusObjectPath>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QSocketNotifier>
#include <QString>
#include <QTimer>
#include <QVector>

#include "Share.h"

namespace PlasmaQoL {

struct MountMonitorConfig {
    QString sharesDir = QStringLiteral("/etc/plasmaqol/shares.d");
    QString fstabPath = QStringLiteral("/etc/fstab");
    QString mountInfoPath = QStringLiteral("/proc/self/mountinfo");
    // The rule itself is in a folder that only root may read, so the helper leaves this file next to the shares.
    QString passwordlessMarkerPath = QStringLiteral("/etc/plasmaqol/passwordless");
    bool useSystemdDbus = true;
    bool watchMountInfo = true;
    bool probeReachability = true;
};

struct SystemdUnitState {
    bool loaded = false;
    QString activeState;
    QString subState;
    QString result;
    QDateTime activeEnterTime;
    QDateTime stateChangeTime;
};

class MountMonitor : public QObject {
    Q_OBJECT

  public:
    explicit MountMonitor(MountMonitorConfig config = MountMonitorConfig{}, QObject* parent = nullptr);
    ~MountMonitor() override;

    void refresh();

    const QVector<ShareEntry>& entries() const { return m_entries; }
    bool passwordlessRulePresent() const { return m_passwordlessRulePresent; }
    const MountMonitorConfig& config() const { return m_config; }

    static QVector<Share> loadManagedShares(const QString& sharesDir);
    static bool queryDiskUsage(const QString& mountPoint, quint64& totalBytesOut, quint64& usedBytesOut);
    static QString formatByteSize(quint64 bytes);

  Q_SIGNALS:
    void entriesUpdated(const QVector<PlasmaQoL::ShareEntry>& entries);
    void passwordlessRuleChanged(bool present);

  private Q_SLOTS:
    void scheduleRefresh();
    void onSystemdJobRemoved(quint32 id, const QDBusObjectPath& job, const QString& unit, const QString& result);

  private:
    void setupMountInfoWatcher();
    void setupSystemdDbusWatcher();
    SystemdUnitState queryUnitState(const QString& unitName) const;
    void probeServer(const Share& share);
    void requestDiskUsageAsync(const QString& mountPoint);

    struct DiskUsageSample {
        quint64 total = 0;
        quint64 used = 0;
    };

    MountMonitorConfig m_config;
    QVector<ShareEntry> m_entries;
    bool m_passwordlessRulePresent = false;

    int m_mountInfoFd = -1;
    QSocketNotifier* m_mountInfoNotifier = nullptr;
    QTimer m_debounceTimer;

    QSet<QString> m_activeProbes;
    QHash<QString, bool> m_reachabilityCache;
    QHash<QString, QString> m_resolvedAddressCache;
    QSet<QString> m_pendingUsagePaths;
    QHash<QString, DiskUsageSample> m_usageCache;
};

} // namespace PlasmaQoL
