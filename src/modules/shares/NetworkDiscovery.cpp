// SPDX-License-Identifier: GPL-3.0-or-later

#include "NetworkDiscovery.h"

#include <WSDiscoveryClient>
#include <WSDiscoveryTargetService>

#include <QHostAddress>
#include <QHostInfo>
#include <QUrl>

#include <KDNSSD/RemoteService>
#include <KDNSSD/ServiceBrowser>
#include <KDSoapClient/KDQName>

namespace PlasmaQoL {

namespace {
constexpr int kDiscoveryDurationMs = 6000;

QString stripLocalSuffix(const QString& host) {
    QString lower = host.trimmed().toLower();
    if (lower.endsWith(QLatin1Char('.'))) {
        lower.chop(1);
    }
    if (lower.endsWith(QLatin1StringView(".local"))) {
        lower.chop(6);
    }
    return lower;
}
} // namespace

QString DiscoveredServer::preferredAddress() const {
    if (!hostName.isEmpty()) {
        return hostName;
    }
    return ipAddress;
}

NetworkDiscovery::NetworkDiscovery(QObject* parent) : QAbstractListModel(parent) {
    m_stopTimer.setSingleShot(true);
    m_stopTimer.setInterval(kDiscoveryDurationMs);
    connect(&m_stopTimer, &QTimer::timeout, this, &NetworkDiscovery::stopDiscovery);
}

NetworkDiscovery::~NetworkDiscovery() {
    stopDiscovery();
}

int NetworkDiscovery::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_servers.size());
}

QVariant NetworkDiscovery::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_servers.size()) {
        return {};
    }
    const DiscoveredServer& srv = m_servers.at(index.row());
    switch (role) {
    case DisplayNameRole:
        return srv.displayName;
    case HostNameRole:
        return srv.hostName;
    case IpAddressRole:
        return srv.ipAddress;
    case PreferredAddressRole:
        return srv.preferredAddress();
    case HintRole:
        return srv.hint;
    case ViaMdnsRole:
        return srv.viaMdns;
    case ViaWsdRole:
        return srv.viaWsd;
    default:
        return {};
    }
}

QHash<int, QByteArray> NetworkDiscovery::roleNames() const {
    return {
        {DisplayNameRole, QByteArrayLiteral("displayName")},
        {HostNameRole, QByteArrayLiteral("hostName")},
        {IpAddressRole, QByteArrayLiteral("ipAddress")},
        {PreferredAddressRole, QByteArrayLiteral("preferredAddress")},
        {HintRole, QByteArrayLiteral("hint")},
        {ViaMdnsRole, QByteArrayLiteral("viaMdns")},
        {ViaWsdRole, QByteArrayLiteral("viaWsd")},
    };
}

void NetworkDiscovery::startDiscovery() {
    stopDiscovery();

    if (!m_servers.isEmpty()) {
        beginResetModel();
        m_servers.clear();
        endResetModel();
        Q_EMIT countChanged();
    }
    m_resolvedEndpoints.clear();

    m_searching = true;
    Q_EMIT searchingChanged();

    // 1. mDNS / DNS-SD (_smb._tcp) via KF6::DNSSD
    m_dnssdBrowser = std::make_unique<KDNSSD::ServiceBrowser>(QStringLiteral("_smb._tcp"));
    connect(m_dnssdBrowser.get(), &KDNSSD::ServiceBrowser::serviceAdded, this,
            [this](const KDNSSD::RemoteService::Ptr& service) {
                if (!service) {
                    return;
                }
                connect(service.data(), &KDNSSD::RemoteService::resolved, this, [this, service](bool ok) {
                    if (!ok) {
                        return;
                    }
                    DiscoveredServer srv;
                    srv.displayName = service->serviceName();
                    srv.hostName = service->hostName();
                    if (srv.hostName.endsWith(QLatin1Char('.'))) {
                        srv.hostName.chop(1);
                    }
                    srv.viaMdns = true;
                    srv.hint = inferHostHint(srv.displayName, srv.hostName, true, false);
                    upsertServer(srv);

                    if (!srv.hostName.isEmpty()) {
                        const QString lookupHost = srv.hostName;
                        QHostInfo::lookupHost(lookupHost, this, [this, srv](const QHostInfo& info) {
                            if (info.error() != QHostInfo::NoError) {
                                return;
                            }
                            for (const QHostAddress& addr : info.addresses()) {
                                if (addr.protocol() == QAbstractSocket::IPv4Protocol) {
                                    DiscoveredServer updated = srv;
                                    updated.ipAddress = addr.toString();
                                    upsertServer(updated);
                                    break;
                                }
                            }
                        });
                    }
                });
                service->resolveAsync();
            });
    m_dnssdBrowser->startBrowse();

    // 2. WS-Discovery via KDSoapWSDiscoveryClient
    m_wsdClient = std::make_unique<WSDiscoveryClient>();
    connect(m_wsdClient.get(), &WSDiscoveryClient::probeMatchReceived, this, &NetworkDiscovery::handleWsdService);
    connect(m_wsdClient.get(), &WSDiscoveryClient::resolveMatchReceived, this, &NetworkDiscovery::handleWsdService);
    m_wsdClient->start(0);

    const KDQName computerType(QStringLiteral("http://schemas.microsoft.com/windows/pub/2005/07"),
                               QStringLiteral("Computer"));
    const KDQName deviceType(QStringLiteral("http://schemas.xmlsoap.org/ws/2006/02/devprof"), QStringLiteral("Device"));
    m_wsdClient->sendProbe({computerType}, {});
    m_wsdClient->sendProbe({deviceType}, {});

    m_stopTimer.start();
}

void NetworkDiscovery::stopDiscovery() {
    m_stopTimer.stop();
    m_dnssdBrowser.reset();
    m_wsdClient.reset();

    if (m_searching) {
        m_searching = false;
        Q_EMIT searchingChanged();
    }
}

void NetworkDiscovery::handleWsdService(const WSDiscoveryTargetService& service) {
    const QList<QUrl> xAddrs = service.xAddrList();
    if (xAddrs.isEmpty()) {
        const QString epr = service.endpointReference();
        if (!epr.isEmpty() && !m_resolvedEndpoints.contains(epr) && m_wsdClient) {
            m_resolvedEndpoints.insert(epr);
            m_wsdClient->sendResolve(epr);
        }
        return;
    }

    QString chosenIp;
    for (const QUrl& url : xAddrs) {
        const QString host = url.host();
        const QHostAddress addr(host);
        if (!addr.isNull() && addr.protocol() == QAbstractSocket::IPv4Protocol) {
            chosenIp = host;
            break;
        }
        if (chosenIp.isEmpty() && !host.isEmpty()) {
            chosenIp = host;
        }
    }

    if (chosenIp.isEmpty()) {
        return;
    }

    DiscoveredServer srv;
    srv.ipAddress = chosenIp;
    srv.displayName = chosenIp;
    srv.viaWsd = true;
    srv.hint = inferHostHint(srv.displayName, QString(), false, true);
    upsertServer(srv);

    QHostInfo::lookupHost(chosenIp, this, [this, chosenIp](const QHostInfo& info) {
        if (info.error() != QHostInfo::NoError || info.hostName().isEmpty() || info.hostName() == chosenIp) {
            return;
        }
        DiscoveredServer updated;
        updated.ipAddress = chosenIp;
        updated.hostName = info.hostName();
        updated.displayName = info.hostName().section(QLatin1Char('.'), 0, 0);
        updated.viaWsd = true;
        updated.hint = inferHostHint(updated.displayName, updated.hostName, false, true);
        upsertServer(updated);
    });
}

QString NetworkDiscovery::inferHostHint(const QString& displayName, const QString& hostName, bool viaMdns,
                                        bool viaWsd) {
    const QString combined = (displayName + QLatin1Char(' ') + hostName).toLower();
    if (combined.contains(QLatin1StringView("truenas")) || combined.contains(QLatin1StringView("synology")) ||
        combined.contains(QLatin1StringView("unraid")) || combined.contains(QLatin1StringView("nas")) ||
        combined.contains(QLatin1StringView("qnap"))) {
        return QStringLiteral("NAS");
    }
    if (viaWsd && !viaMdns) {
        return QStringLiteral("Windows");
    }
    if (viaMdns && !viaWsd) {
        return QStringLiteral("Samba");
    }
    return {};
}

void NetworkDiscovery::upsertServer(const DiscoveredServer& incoming) {
    const QString incomingNormHost = stripLocalSuffix(incoming.hostName);
    const QString incomingNormName = stripLocalSuffix(incoming.displayName);

    for (int i = 0; i < m_servers.size(); ++i) {
        DiscoveredServer& existing = m_servers[i];
        const bool sameIp =
            !incoming.ipAddress.isEmpty() && !existing.ipAddress.isEmpty() && incoming.ipAddress == existing.ipAddress;
        const bool sameHost = !incomingNormHost.isEmpty() && !stripLocalSuffix(existing.hostName).isEmpty() &&
                              incomingNormHost == stripLocalSuffix(existing.hostName);
        const bool sameName =
            !incomingNormName.isEmpty() && !stripLocalSuffix(existing.displayName).isEmpty() &&
            incomingNormName == stripLocalSuffix(existing.displayName) &&
            (incoming.ipAddress.isEmpty() || existing.ipAddress.isEmpty() || incoming.ipAddress == existing.ipAddress);

        if (sameIp || sameHost || sameName) {
            if (!incoming.hostName.isEmpty() && existing.hostName.isEmpty()) {
                existing.hostName = incoming.hostName;
            }
            if (!incoming.ipAddress.isEmpty() && existing.ipAddress.isEmpty()) {
                existing.ipAddress = incoming.ipAddress;
            }
            if (!incoming.displayName.isEmpty() &&
                (existing.displayName.isEmpty() || existing.displayName == existing.ipAddress)) {
                existing.displayName = incoming.displayName;
            }
            existing.viaMdns = existing.viaMdns || incoming.viaMdns;
            existing.viaWsd = existing.viaWsd || incoming.viaWsd;
            const QString inferred =
                inferHostHint(existing.displayName, existing.hostName, existing.viaMdns, existing.viaWsd);
            if (!inferred.isEmpty()) {
                existing.hint = inferred;
            }

            const QModelIndex idx = index(i);
            Q_EMIT dataChanged(idx, idx);
            return;
        }
    }

    const int row = static_cast<int>(m_servers.size());
    beginInsertRows(QModelIndex(), row, row);
    m_servers.push_back(incoming);
    endInsertRows();
    Q_EMIT countChanged();
}

} // namespace PlasmaQoL
