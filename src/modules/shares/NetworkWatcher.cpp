// SPDX-License-Identifier: GPL-3.0-or-later

#include "NetworkWatcher.h"

#include <algorithm>

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QHash>
#include <QSet>
#include <QVariantMap>

#include <KLocalizedString>

using PlasmaQoLNmSettingsMap = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(PlasmaQoLNmSettingsMap)

namespace PlasmaQoL {

NetworkWatcher::NetworkWatcher(bool connectDbus, QObject* parent) : QObject(parent), m_connectDbus(connectDbus) {
    if (m_connectDbus) {
        qDBusRegisterMetaType<PlasmaQoLNmSettingsMap>();
        setupDbusWatcher();
        refresh();
    }
}

bool NetworkWatcher::isRelevantConnectionType(const QString& type) {
    static const QSet<QString> kIgnored = {
        QStringLiteral("loopback"), QStringLiteral("bridge"), QStringLiteral("tun"),
        QStringLiteral("veth"),     QStringLiteral("dummy"),  QStringLiteral("generic"),
    };
    return !type.isEmpty() && !kIgnored.contains(type);
}

QString NetworkWatcher::friendlyTypeLabel(const QString& type) {
    if (type == QLatin1StringView("802-3-ethernet")) {
        return i18n("Ethernet");
    }
    if (type == QLatin1StringView("802-11-wireless")) {
        return i18n("Wi-Fi");
    }
    if (type == QLatin1StringView("vpn") || type == QLatin1StringView("wireguard")) {
        return i18n("VPN");
    }
    return type;
}

bool NetworkWatcher::matchesActiveNetworks(const QStringList& allowedNetworks,
                                           const QVector<NetworkProfile>& profiles) {
    if (allowedNetworks.isEmpty()) {
        return true;
    }

    for (const NetworkProfile& p : profiles) {
        if (!p.active) {
            continue;
        }
        for (const QString& rule : allowedNetworks) {
            const QString trimmed = rule.trimmed();
            if (trimmed.isEmpty()) {
                continue;
            }
            if ((!p.uuid.isEmpty() && p.uuid.compare(trimmed, Qt::CaseInsensitive) == 0) ||
                (!p.name.isEmpty() && p.name.compare(trimmed, Qt::CaseInsensitive) == 0)) {
                return true;
            }
        }
    }
    return false;
}

void NetworkWatcher::setupDbusWatcher() {
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return;
    }
    bus.connect(QStringLiteral("org.freedesktop.NetworkManager"), QStringLiteral("/org/freedesktop/NetworkManager"),
                QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("PropertiesChanged"), this,
                SLOT(onNmPropertiesChanged(QString, QVariantMap, QStringList)));
}

void NetworkWatcher::onNmPropertiesChanged(const QString& /*interfaceName*/, const QVariantMap& changedProps,
                                           const QStringList& /*invalidatedProps*/) {
    if (changedProps.contains(QStringLiteral("ActiveConnections")) ||
        changedProps.contains(QStringLiteral("PrimaryConnection")) || changedProps.contains(QStringLiteral("State"))) {
        refresh();
    }
}

void NetworkWatcher::refresh() {
    if (!m_connectDbus) {
        return;
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return;
    }

    QHash<QString, NetworkProfile> byUuid;

    // 1. Read active connections from org.freedesktop.NetworkManager
    QDBusInterface nmProps(QStringLiteral("org.freedesktop.NetworkManager"),
                           QStringLiteral("/org/freedesktop/NetworkManager"),
                           QStringLiteral("org.freedesktop.DBus.Properties"), bus);
    if (nmProps.isValid()) {
        const QDBusReply<QDBusVariant> activeReply =
            nmProps.call(QStringLiteral("Get"), QStringLiteral("org.freedesktop.NetworkManager"),
                         QStringLiteral("ActiveConnections"));
        if (activeReply.isValid()) {
            const auto paths = qdbus_cast<QList<QDBusObjectPath>>(activeReply.value().variant());
            for (const QDBusObjectPath& path : paths) {
                QDBusInterface acProps(QStringLiteral("org.freedesktop.NetworkManager"), path.path(),
                                       QStringLiteral("org.freedesktop.DBus.Properties"), bus);
                if (!acProps.isValid()) {
                    continue;
                }
                const QDBusReply<QVariantMap> allProps = acProps.call(
                    QStringLiteral("GetAll"), QStringLiteral("org.freedesktop.NetworkManager.Connection.Active"));
                if (!allProps.isValid()) {
                    continue;
                }
                const QVariantMap map = allProps.value();
                const QString type = map.value(QStringLiteral("Type")).toString();
                if (!isRelevantConnectionType(type)) {
                    continue;
                }
                const QString uuid = map.value(QStringLiteral("Uuid")).toString();
                const QString id = map.value(QStringLiteral("Id")).toString();
                if (uuid.isEmpty() && id.isEmpty()) {
                    continue;
                }
                const QString key = !uuid.isEmpty() ? uuid : id;
                byUuid.insert(key, NetworkProfile{
                                       .uuid = uuid,
                                       .name = id,
                                       .type = type,
                                       .active = true,
                                   });
            }
        }
    }

    // 2. Also discover saved (inactive) profiles from NetworkManager.Settings
    QDBusInterface nmSettings(QStringLiteral("org.freedesktop.NetworkManager"),
                              QStringLiteral("/org/freedesktop/NetworkManager/Settings"),
                              QStringLiteral("org.freedesktop.NetworkManager.Settings"), bus);
    if (nmSettings.isValid()) {
        const QDBusReply<QList<QDBusObjectPath>> listReply = nmSettings.call(QStringLiteral("ListConnections"));
        if (listReply.isValid()) {
            for (const QDBusObjectPath& connPath : listReply.value()) {
                QDBusInterface conn(QStringLiteral("org.freedesktop.NetworkManager"), connPath.path(),
                                    QStringLiteral("org.freedesktop.NetworkManager.Settings.Connection"), bus);
                if (!conn.isValid()) {
                    continue;
                }
                const QDBusReply<PlasmaQoLNmSettingsMap> settingsReply = conn.call(QStringLiteral("GetSettings"));
                if (!settingsReply.isValid()) {
                    continue;
                }
                const QVariantMap connSection = settingsReply.value().value(QStringLiteral("connection"));
                const QString type = connSection.value(QStringLiteral("type")).toString();
                if (!isRelevantConnectionType(type)) {
                    continue;
                }
                const QString uuid = connSection.value(QStringLiteral("uuid")).toString();
                const QString id = connSection.value(QStringLiteral("id")).toString();
                if (uuid.isEmpty() && id.isEmpty()) {
                    continue;
                }
                const QString key = !uuid.isEmpty() ? uuid : id;
                if (!byUuid.contains(key)) {
                    byUuid.insert(key, NetworkProfile{
                                           .uuid = uuid,
                                           .name = id,
                                           .type = type,
                                           .active = false,
                                       });
                }
            }
        }
    }

    QVector<NetworkProfile> next;
    next.reserve(byUuid.size());
    for (auto it = byUuid.cbegin(); it != byUuid.cend(); ++it) {
        next.push_back(it.value());
    }
    std::ranges::sort(next, [](const NetworkProfile& a, const NetworkProfile& b) {
        if (a.active != b.active) {
            return a.active; // Active networks first
        }
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });

    const bool changed = (next.size() != m_profiles.size()) || [&] {
        for (qsizetype i = 0; i < next.size(); ++i) {
            if (next.at(i).uuid != m_profiles.at(i).uuid || next.at(i).active != m_profiles.at(i).active ||
                next.at(i).name != m_profiles.at(i).name) {
                return true;
            }
        }
        return false;
    }();

    m_profiles = std::move(next);
    if (changed) {
        Q_EMIT networksChanged();
    }
}

void NetworkWatcher::setProfilesForTesting(QVector<NetworkProfile> profiles) {
    m_profiles = std::move(profiles);
    Q_EMIT networksChanged();
}

QVariantList NetworkWatcher::profilesVariantList() const {
    QVariantList out;
    out.reserve(m_profiles.size());
    for (const NetworkProfile& p : m_profiles) {
        out.append(QVariantMap{
            {QStringLiteral("uuid"), p.uuid},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("type"), p.type},
            {QStringLiteral("typeLabel"), friendlyTypeLabel(p.type)},
            {QStringLiteral("active"), p.active},
        });
    }
    return out;
}

QString NetworkWatcher::activeSummary() const {
    QStringList names;
    for (const NetworkProfile& p : m_profiles) {
        if (p.active && !p.name.isEmpty()) {
            names.append(p.name);
        }
    }
    return names.isEmpty() ? i18n("Offline") : names.join(QStringLiteral(", "));
}

bool NetworkWatcher::isShareAllowedNow(const QStringList& allowedNetworks) const {
    return matchesActiveNetworks(allowedNetworks, m_profiles);
}

QString NetworkWatcher::formatAllowedNames(const QStringList& allowedNetworks) const {
    if (allowedNetworks.isEmpty()) {
        return i18n("Any network");
    }
    QStringList labels;
    for (const QString& rule : allowedNetworks) {
        QString label = rule;
        for (const NetworkProfile& p : m_profiles) {
            if ((!p.uuid.isEmpty() && p.uuid.compare(rule, Qt::CaseInsensitive) == 0) ||
                (!p.name.isEmpty() && p.name.compare(rule, Qt::CaseInsensitive) == 0)) {
                label = p.name;
                break;
            }
        }
        labels.append(label);
    }
    labels.removeDuplicates();
    return labels.join(QStringLiteral(", "));
}

} // namespace PlasmaQoL
