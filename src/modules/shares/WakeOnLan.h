// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

namespace PlasmaQoL {

struct WolSendResult {
    bool ok = false;
    int packetsSent = 0;
    QString normalizedMac;
    QString errorMessage;
};

class WakeOnLan : public QObject {
    Q_OBJECT

  public:
    explicit WakeOnLan(QObject* parent = nullptr);

    /// Build the standard 102-byte Wake-on-LAN magic packet (6x 0xFF + 16x MAC).
    /// Returns an empty QByteArray if the MAC address is invalid.
    static QByteArray buildMagicPacket(const QString& macAddress);

    /// Broadcast the magic packet on UDP port 9 across 255.255.255.255 and
    /// every active IPv4 interface broadcast address.
    static WolSendResult sendMagicPacket(const QString& macAddress);

    /// Send a magic packet and asynchronously poll a TCP port of the server until
    /// it responds or timeoutSec elapses.
    void wakeAndWaitAsync(const QString& shareId, const QString& server, quint16 port, const QString& macAddress,
                          int timeoutSec);

  Q_SIGNALS:
    void wakeFinished(const QString& shareId, bool online, const QString& message);
};

} // namespace PlasmaQoL
