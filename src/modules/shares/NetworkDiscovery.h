// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

#include <QAbstractListModel>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>

namespace KDNSSD {
class ServiceBrowser;
}

class WSDiscoveryClient;
class WSDiscoveryTargetService;

namespace PlasmaQoL {

struct DiscoveredServer {
    QString displayName;
    QString hostName;
    QString ipAddress;
    QString hint; // e.g. "NAS", "Windows", "Samba"
    bool viaMdns = false;
    bool viaWsd = false;

    QString preferredAddress() const;
};

class NetworkDiscovery : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(bool searching READ searching NOTIFY searchingChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

  public:
    enum Roles {
        DisplayNameRole = Qt::UserRole + 1,
        HostNameRole,
        IpAddressRole,
        PreferredAddressRole,
        HintRole,
        ViaMdnsRole,
        ViaWsdRole,
    };

    explicit NetworkDiscovery(QObject* parent = nullptr);
    ~NetworkDiscovery() override;

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool searching() const { return m_searching; }
    int count() const { return static_cast<int>(m_servers.size()); }

    Q_INVOKABLE void startDiscovery();
    Q_INVOKABLE void stopDiscovery();

    // Exposed for unit testing deduplication logic
    void upsertServer(const DiscoveredServer& incoming);

  Q_SIGNALS:
    void searchingChanged();
    void countChanged();

  private:
    void handleWsdService(const WSDiscoveryTargetService& service);
    static QString inferHostHint(const QString& displayName, const QString& hostName, bool viaMdns, bool viaWsd);

    QVector<DiscoveredServer> m_servers;
    QSet<QString> m_resolvedEndpoints;
    bool m_searching = false;

    std::unique_ptr<KDNSSD::ServiceBrowser> m_dnssdBrowser;
    std::unique_ptr<WSDiscoveryClient> m_wsdClient;
    QTimer m_stopTimer;
};

} // namespace PlasmaQoL
