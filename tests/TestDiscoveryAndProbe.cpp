// SPDX-License-Identifier: GPL-3.0-or-later

#include <QTest>

#include <KLocalizedString>

#include "NetworkDiscovery.h"
#include "SmbClientProbe.h"

class TestDiscoveryAndProbe : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void parsesSmbClientShareListDialectAndSigning() {
        const QString stdOut = QStringLiteral("Disk|photos|Family photos and phone backups\n"
                                              "Disk|projects|Godot / Blender projects\n"
                                              "Disk|IPC$|IPC Service\n"
                                              "IPC|IPC$|IPC Service\n"
                                              "Printer|laser|Office Printer\n");
        const QString stdErr = QStringLiteral("negotiated dialect[SMB3_11] against server[truenas.local]\n"
                                              "SMB signing is active\n");

        const auto res = PlasmaQoL::SmbClientProbe::parseSmbClientOutput(stdOut, stdErr, 0);
        QVERIFY(res.ok);
        QCOMPARE(res.dialect, QStringLiteral("SMB 3.1.1"));
        QCOMPARE(res.signingKnown, true);
        QCOMPARE(res.signingOn, true);
        QCOMPARE(res.shares.size(), 3);
        QCOMPARE(res.shares.at(0).name, QStringLiteral("photos"));
        QCOMPARE(res.shares.at(0).comment, QStringLiteral("Family photos and phone backups"));
        QCOMPARE(res.shares.at(0).isHidden, false);
        QCOMPARE(res.shares.at(2).name, QStringLiteral("IPC$"));
        QCOMPARE(res.shares.at(2).isHidden, true);
    }

    void parsesSmbClientNtStatusErrors() {
        const auto logonFail = PlasmaQoL::SmbClientProbe::parseSmbClientOutput(
            QString(), QStringLiteral("session setup failed: NT_STATUS_LOGON_FAILURE\n"), 1);
        QVERIFY(!logonFail.ok);
        QCOMPARE(logonFail.ntStatusCode, QStringLiteral("NT_STATUS_LOGON_FAILURE"));
        QVERIFY(logonFail.errorMessage.contains(QStringLiteral("password"), Qt::CaseInsensitive));

        const auto refused = PlasmaQoL::SmbClientProbe::parseSmbClientOutput(
            QString(),
            QStringLiteral("do_connect: Connection to 192.168.1.99 failed (Error NT_STATUS_CONNECTION_REFUSED)\n"), 1);
        QVERIFY(!refused.ok);
        QCOMPARE(refused.ntStatusCode, QStringLiteral("NT_STATUS_CONNECTION_REFUSED"));
        QVERIFY(refused.errorMessage.contains(QStringLiteral("445")));

        // Samba 4.25 emits a non-fatal Kerberos NT_STATUS_INVALID_PARAMETER before session setup fails.
        const QString samba425Err = QStringLiteral(
            "gensec_gse_client_start: Not using kerberos to cifs/127.0.0.1: NT_STATUS_INVALID_PARAMETER\n"
            "Failed to start GENSEC client mech gse_krb5: NT_STATUS_INVALID_PARAMETER\n"
            "session setup failed: NT_STATUS_LOGON_FAILURE\n");
        const auto samba425Fail = PlasmaQoL::SmbClientProbe::parseSmbClientOutput(QString(), samba425Err, 1);
        QVERIFY(!samba425Fail.ok);
        QCOMPARE(samba425Fail.ntStatusCode, QStringLiteral("NT_STATUS_LOGON_FAILURE"));
        QVERIFY(samba425Fail.errorMessage.contains(QStringLiteral("password"), Qt::CaseInsensitive));

        // On exit 0, earlier non-fatal Kerberos NT_STATUS lines must not populate ntStatusCode.
        const auto samba425Ok = PlasmaQoL::SmbClientProbe::parseSmbClientOutput(
            QStringLiteral("Disk|public|Guest share\n"),
            QStringLiteral(" negotiated dialect[SMB3_11] against server[127.0.0.1]\n"
                           "gensec_gse_client_start: Not using kerberos: NT_STATUS_INVALID_PARAMETER\n"
                           " session setup ok\n"),
            0);
        QVERIFY(samba425Ok.ok);
        QCOMPARE(samba425Ok.dialect, QStringLiteral("SMB 3.1.1"));
        QVERIFY(samba425Ok.ntStatusCode.isEmpty());
    }

    void deduplicatesMdnsAndWsdServersCleanly() {
        PlasmaQoL::NetworkDiscovery disc;

        PlasmaQoL::DiscoveredServer mdnsEntry;
        mdnsEntry.displayName = QStringLiteral("truenas");
        mdnsEntry.hostName = QStringLiteral("truenas.local");
        mdnsEntry.ipAddress = QStringLiteral("192.168.55.4");
        mdnsEntry.viaMdns = true;
        disc.upsertServer(mdnsEntry);
        QCOMPARE(disc.count(), 1);

        PlasmaQoL::DiscoveredServer wsdEntry;
        wsdEntry.displayName = QStringLiteral("192.168.55.4");
        wsdEntry.ipAddress = QStringLiteral("192.168.55.4");
        wsdEntry.viaWsd = true;
        disc.upsertServer(wsdEntry);

        // Must merge into one entry with BOTH mDNS and WS-Discovery tags and NAS hint
        QCOMPARE(disc.count(), 1);
        const QModelIndex idx = disc.index(0);
        QCOMPARE(disc.data(idx, PlasmaQoL::NetworkDiscovery::DisplayNameRole).toString(), QStringLiteral("truenas"));
        QCOMPARE(disc.data(idx, PlasmaQoL::NetworkDiscovery::HostNameRole).toString(), QStringLiteral("truenas.local"));
        QCOMPARE(disc.data(idx, PlasmaQoL::NetworkDiscovery::ViaMdnsRole).toBool(), true);
        QCOMPARE(disc.data(idx, PlasmaQoL::NetworkDiscovery::ViaWsdRole).toBool(), true);
        QCOMPARE(disc.data(idx, PlasmaQoL::NetworkDiscovery::HintRole).toString(), QStringLiteral("NAS"));
    }
};

QTEST_MAIN(TestDiscoveryAndProbe)
#include "TestDiscoveryAndProbe.moc"
