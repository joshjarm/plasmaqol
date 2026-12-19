// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

namespace PlasmaQoL {

struct NetworkProfile {
    QString uuid;
    QString name;
    QString type; // e.g. "802-3-ethernet", "802-11-wireless", "vpn", "wireguard"
    bool active = false;
};

class NetworkWatcher : public QObject {
    Q_OBJECT

  public:
    explicit NetworkWatcher(bool connectDbus = true, QObject* parent = nullptr);

    void refresh();

    const QVector<NetworkProfile>& profiles() const { return m_profiles; }
    QVariantList profilesVariantList() const;

    QString activeSummary() const;

    /// Returns true if allowedNetworks is empty OR at least one currently active
    /// network matches an entry (by UUID or profile name, case-insensitive).
    bool isShareAllowedNow(const QStringList& allowedNetworks) const;

    /// Format human-friendly names for a share's allowedNetworks list.
    QString formatAllowedNames(const QStringList& allowedNetworks) const;

    /// Static pure helpers for unit testing without D-Bus.
    static bool isRelevantConnectionType(const QString& type);
    static bool matchesActiveNetworks(const QStringList& allowedNetworks, const QVector<NetworkProfile>& profiles);
    static QString friendlyTypeLabel(const QString& type);

    /// Override profiles directly in tests.
    void setProfilesForTesting(QVector<NetworkProfile> profiles);

  Q_SIGNALS:
    void networksChanged();

  private Q_SLOTS:
    void onNmPropertiesChanged(const QString& interfaceName, const QVariantMap& changedProps,
                               const QStringList& invalidatedProps);
    void onNmSettingsChanged();

  private:
    void setupDbusWatcher();

    bool m_connectDbus = true;
    bool m_savedCacheLoaded = false;
    QVector<NetworkProfile> m_savedProfilesCache;
    QVector<NetworkProfile> m_profiles;
};

} // namespace PlasmaQoL
