// SPDX-License-Identifier: GPL-3.0-or-later

#include "WakeOnLan.h"

#include <memory>

#include <QElapsedTimer>
#include <QHostAddress>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QSet>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

#include <KLocalizedString>

#include "Share.h"

namespace PlasmaQoL {

namespace {
constexpr quint16 kWolPort = 9;
constexpr int kPollIntervalMs = 2000;
constexpr int kConnectAttemptTimeoutMs = 1500;
} // namespace

WakeOnLan::WakeOnLan(QObject* parent) : QObject(parent) {}

QByteArray WakeOnLan::buildMagicPacket(const QString& macAddress) {
    const QString norm = Share::normalizeMacAddress(macAddress);
    if (norm.isEmpty()) {
        return {};
    }

    const QStringList octets = norm.split(QLatin1Char(':'));
    if (octets.size() != 6) {
        return {};
    }

    QByteArray macBytes;
    macBytes.reserve(6);
    for (const QString& part : octets) {
        bool ok = false;
        const auto val = static_cast<char>(part.toUInt(&ok, 16));
        if (!ok) {
            return {};
        }
        macBytes.append(val);
    }

    QByteArray packet;
    packet.reserve(102);
    packet.append(6, static_cast<char>(0xFF));
    for (int i = 0; i < 16; ++i) {
        packet.append(macBytes);
    }
    return packet;
}

WolSendResult WakeOnLan::sendMagicPacket(const QString& macAddress) {
    WolSendResult res;
    res.normalizedMac = Share::normalizeMacAddress(macAddress);
    const QByteArray packet = buildMagicPacket(res.normalizedMac);
    if (packet.isEmpty()) {
        res.errorMessage = i18n("Invalid MAC address (expected format AA:BB:CC:DD:EE:FF).");
        return res;
    }

    QUdpSocket udp;
    QSet<QString> targets;
    targets.insert(QStringLiteral("255.255.255.255"));

    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack) || !flags.testFlag(QNetworkInterface::CanBroadcast)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.broadcast().isNull()) {
                targets.insert(entry.broadcast().toString());
            }
        }
    }

    int sent = 0;
    for (const QString& addrStr : targets) {
        const QHostAddress target(addrStr);
        if (udp.writeDatagram(packet, target, kWolPort) == packet.size()) {
            ++sent;
        }
    }

    res.packetsSent = sent;
    if (sent == 0) {
        res.errorMessage = i18n("Could not broadcast Wake-on-LAN packet: %1", udp.errorString());
        return res;
    }

    res.ok = true;
    return res;
}

void WakeOnLan::wakeAndWaitAsync(const QString& shareId, const QString& server, quint16 port, const QString& macAddress,
                                 int timeoutSec) {
    const WolSendResult sendRes = sendMagicPacket(macAddress);
    if (!sendRes.ok) {
        Q_EMIT wakeFinished(shareId, false, sendRes.errorMessage);
        return;
    }

    const int clampedTimeoutMs = std::clamp(timeoutSec, 5, 120) * 1000;
    auto elapsed = std::make_shared<QElapsedTimer>();
    elapsed->start();

    auto finished = std::make_shared<bool>(false);
    auto* pollTimer = new QTimer(this);
    pollTimer->setInterval(kPollIntervalMs);

    auto probeOnce = [this, shareId, server, port, mac = sendRes.normalizedMac, clampedTimeoutMs, elapsed, finished,
                      pollTimer] {
        if (*finished) {
            return;
        }
        auto* sock = new QTcpSocket(pollTimer);
        auto* attemptTimer = new QTimer(sock);
        attemptTimer->setSingleShot(true);
        attemptTimer->setInterval(kConnectAttemptTimeoutMs);

        auto onAttemptDone = [this, shareId, server, port, mac, clampedTimeoutMs, elapsed, finished, pollTimer, sock,
                              attemptTimer](bool connected) {
            attemptTimer->stop();
            sock->abort();
            sock->deleteLater();
            if (*finished) {
                return;
            }
            if (connected) {
                *finished = true;
                pollTimer->stop();
                pollTimer->deleteLater();
                Q_EMIT wakeFinished(shareId, true, i18n("%1 is awake and accepting connections.", server));
                return;
            }
            if (elapsed->elapsed() >= clampedTimeoutMs) {
                *finished = true;
                pollTimer->stop();
                pollTimer->deleteLater();
                Q_EMIT wakeFinished(shareId, false,
                                    i18n("Sent Wake-on-LAN to %1, but %2 did not respond on port %3 within %4 seconds.",
                                         mac, server, QString::number(port), clampedTimeoutMs / 1000));
            }
        };

        connect(sock, &QTcpSocket::connected, pollTimer, [onAttemptDone] { onAttemptDone(true); });
        connect(sock, &QTcpSocket::errorOccurred, pollTimer,
                [onAttemptDone](QAbstractSocket::SocketError) { onAttemptDone(false); });
        connect(attemptTimer, &QTimer::timeout, pollTimer, [onAttemptDone] { onAttemptDone(false); });

        attemptTimer->start();
        sock->connectToHost(server, port);
    };

    connect(pollTimer, &QTimer::timeout, this, probeOnce);
    pollTimer->start();
    // Kick off first check quickly after sending the packet.
    QTimer::singleShot(1000, pollTimer, probeOnce);
}

} // namespace PlasmaQoL
