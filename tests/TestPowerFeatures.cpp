// SPDX-License-Identifier: GPL-3.0-or-later

#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "NetworkWatcher.h"
#include "Share.h"
#include "ShareProfileIO.h"
#include "UnitGenerator.h"
#include "WakeOnLan.h"

class TestPowerFeatures : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void normalizesAndValidatesWolMacAndNetworks() {
        QCOMPARE(PlasmaQoL::Share::normalizeMacAddress(QStringLiteral("aa-bb-cc-dd-ee-ff")),
                 QStringLiteral("AA:BB:CC:DD:EE:FF"));
        QCOMPARE(PlasmaQoL::Share::normalizeMacAddress(QStringLiteral("01:23:45:67:89:ab")),
                 QStringLiteral("01:23:45:67:89:AB"));
        QVERIFY(PlasmaQoL::Share::normalizeMacAddress(QStringLiteral("not-a-mac")).isEmpty());
        QVERIFY(PlasmaQoL::Share::normalizeMacAddress(QStringLiteral("AA:BB:CC:DD:EE")).isEmpty());

        PlasmaQoL::Share s;
        s.id = QStringLiteral("nas-media");
        s.displayName = QStringLiteral("Media");
        s.server = QStringLiteral("truenas.local");
        s.shareName = QStringLiteral("media");
        s.mountPoint = QStringLiteral("/var/mnt/media");
        s.wolMac = QStringLiteral("de-ad-be-ef-00-01");
        s.wolWaitSec = 45;
        s.allowedNetworks = {QStringLiteral("uuid-home-eth"), QStringLiteral("Home-WiFi")};

        QVERIFY(PlasmaQoL::UnitGenerator::validateShare(s).valid);

        const auto roundTrip = PlasmaQoL::Share::fromJson(s.toJson());
        QVERIFY(roundTrip.has_value());
        QCOMPARE(roundTrip->wolMac, QStringLiteral("DE:AD:BE:EF:00:01"));
        QCOMPARE(roundTrip->wolWaitSec, 45);
        QCOMPARE(roundTrip->allowedNetworks, s.allowedNetworks);

        // Invalid MAC must fail validation
        s.wolMac = QStringLiteral("ZZ:ZZ:ZZ:ZZ:ZZ:ZZ");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(s).valid);
    }

    void eachProtocolHasItsOwnPortAndFileSystem() {
        PlasmaQoL::Share s;
        s.server = QStringLiteral("nas.local");
        s.shareName = QStringLiteral("/srv/data");
        s.mountPoint = QStringLiteral("/var/mnt/data");
        const auto lineStartsWith = [&s](const char* text) {
            return s.toFstabLine().startsWith(QLatin1StringView(text));
        };

        s.protocol = PlasmaQoL::ShareProtocol::Nfs;
        QCOMPARE(s.serverPort(), 2049);
        QVERIFY(lineStartsWith("nas.local:/srv/data /var/mnt/data nfs4 "));
        s.protocol = PlasmaQoL::ShareProtocol::Sshfs;
        QCOMPARE(s.serverPort(), 22);
        QVERIFY(lineStartsWith("nas.local:/srv/data /var/mnt/data fuse.sshfs "));
        s.protocol = PlasmaQoL::ShareProtocol::Cifs;
        s.shareName = QStringLiteral("data");
        QCOMPARE(s.serverPort(), 445);
        QVERIFY(lineStartsWith("//nas.local/data /var/mnt/data cifs "));

        // The helper refuses these, so the wizard must say so before it asks for a password
        s.id = QStringLiteral("a");
        s.displayName = QStringLiteral("Data");
        QVERIFY(PlasmaQoL::UnitGenerator::validateShare(s).valid);
        s.server = QStringLiteral("-oProxyCommand=x");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(s).valid);
        s.server = QStringLiteral("nas.local");
        s.protocol = PlasmaQoL::ShareProtocol::Sshfs;
        s.auth.username = QStringLiteral("me@home");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(s).valid);
        s.auth.username = QStringLiteral("backup-user");
        QVERIFY(PlasmaQoL::UnitGenerator::validateShare(s).valid);
    }

    void buildsExact102ByteWolMagicPacket() {
        const QByteArray pkt = PlasmaQoL::WakeOnLan::buildMagicPacket(QStringLiteral("00:11:22:33:44:55"));
        QCOMPARE(pkt.size(), 102);

        for (int i = 0; i < 6; ++i) {
            QCOMPARE(static_cast<unsigned char>(pkt.at(i)), static_cast<unsigned char>(0xFF));
        }

        const QByteArray expectedMac("\x00\x11\x22\x33\x44\x55", 6);
        for (int rep = 0; rep < 16; ++rep) {
            QCOMPARE(pkt.mid(6 + (rep * 6), 6), expectedMac);
        }

        QVERIFY(PlasmaQoL::WakeOnLan::buildMagicPacket(QStringLiteral("invalid")).isEmpty());
    }

    void exportsAndImportsProfilesWithoutSecrets() {
        PlasmaQoL::Share s;
        s.id = QStringLiteral("old-share-id");
        s.displayName = QStringLiteral("Projects");
        s.server = QStringLiteral("truenas.local");
        s.shareName = QStringLiteral("projects");
        s.mountPoint = QStringLiteral("/var/mnt/projects");
        s.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        s.auth.username = QStringLiteral("josh");
        s.auth.credentialFile = QStringLiteral("/etc/plasmaqol/credentials/old-share-id.cred");
        s.wolMac = QStringLiteral("AA:BB:CC:DD:EE:FF");
        s.wolWaitSec = 40;
        s.allowedNetworks = {QStringLiteral("Home-LAN")};

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString exportPath = dir.filePath(QStringLiteral("shares-backup.json"));

        QString writeErr;
        QVERIFY(PlasmaQoL::ShareProfileIO::writeExportFile(exportPath, {s}, &writeErr));

        const QByteArray raw = PlasmaQoL::ShareProfileIO::exportToJson({s});
        QVERIFY(!raw.contains("old-share-id.cred"));
        QVERIFY(!raw.contains("\"password\":"));
        QVERIFY(raw.contains("\"secretsExcluded\": true"));

        // Import onto another machine with different UID/GID
        const auto imported = PlasmaQoL::ShareProfileIO::readImportFile(exportPath, 1005, 1005);
        QVERIFY(imported.ok);
        QCOMPARE(imported.shares.size(), 1);

        const PlasmaQoL::Share& out = imported.shares.at(0);
        QVERIFY(out.id != s.id); // Fresh UUID assigned
        QCOMPARE(out.displayName, QStringLiteral("Projects"));
        QCOMPARE(out.server, QStringLiteral("truenas.local"));
        QCOMPARE(out.auth.kind, PlasmaQoL::ShareAuth::Kind::Password);
        QCOMPARE(out.auth.username, QStringLiteral("josh"));
        QVERIFY(out.auth.credentialFile.isEmpty());
        QCOMPARE(out.options.uid, 1005);
        QCOMPARE(out.options.gid, 1005);
        QCOMPARE(out.wolMac, QStringLiteral("AA:BB:CC:DD:EE:FF"));
        QCOMPARE(out.wolWaitSec, 40);
        QCOMPARE(out.allowedNetworks, QStringList({QStringLiteral("Home-LAN")}));

        // Reject unrelated JSON files cleanly
        const auto bad =
            PlasmaQoL::ShareProfileIO::parseFromJson(QByteArrayLiteral("{\"format\":\"other\"}"), 1000, 1000);
        QVERIFY(!bad.ok);
    }

    void evaluatesTrustedNetworkGatingCorrectly() {
        QVERIFY(PlasmaQoL::NetworkWatcher::isRelevantConnectionType(QStringLiteral("802-3-ethernet")));
        QVERIFY(PlasmaQoL::NetworkWatcher::isRelevantConnectionType(QStringLiteral("802-11-wireless")));
        QVERIFY(PlasmaQoL::NetworkWatcher::isRelevantConnectionType(QStringLiteral("wireguard")));
        QVERIFY(!PlasmaQoL::NetworkWatcher::isRelevantConnectionType(QStringLiteral("loopback")));
        QVERIFY(!PlasmaQoL::NetworkWatcher::isRelevantConnectionType(QStringLiteral("bridge")));

        PlasmaQoL::NetworkWatcher watcher(false);
        watcher.setProfilesForTesting({
            {.uuid = QStringLiteral("uuid-home-eth"),
             .name = QStringLiteral("Home Ethernet"),
             .type = QStringLiteral("802-3-ethernet"),
             .active = true},
            {.uuid = QStringLiteral("uuid-starbucks"),
             .name = QStringLiteral("Starbucks Wi-Fi"),
             .type = QStringLiteral("802-11-wireless"),
             .active = false},
        });

        // Empty rule allows any network
        QVERIFY(watcher.isShareAllowedNow({}));
        // Matches active Ethernet by UUID or name
        QVERIFY(watcher.isShareAllowedNow({QStringLiteral("uuid-home-eth")}));
        QVERIFY(watcher.isShareAllowedNow({QStringLiteral("home ethernet")}));
        QCOMPARE(watcher.formatAllowedNames({QStringLiteral("uuid-home-eth")}), QStringLiteral("Home Ethernet"));

        // Switch to Starbucks Wi-Fi only -> Home Ethernet share must be blocked/paused!
        watcher.setProfilesForTesting({
            {.uuid = QStringLiteral("uuid-home-eth"),
             .name = QStringLiteral("Home Ethernet"),
             .type = QStringLiteral("802-3-ethernet"),
             .active = false},
            {.uuid = QStringLiteral("uuid-starbucks"),
             .name = QStringLiteral("Starbucks Wi-Fi"),
             .type = QStringLiteral("802-11-wireless"),
             .active = true},
        });

        QVERIFY(!watcher.isShareAllowedNow({QStringLiteral("uuid-home-eth")}));
        QVERIFY(watcher.isShareAllowedNow({})); // Unrestricted share still allowed
        QCOMPARE(watcher.activeSummary(), QStringLiteral("Starbucks Wi-Fi"));
    }
};

QTEST_MAIN(TestPowerFeatures)
#include "TestPowerFeatures.moc"
