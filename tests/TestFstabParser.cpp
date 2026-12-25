// SPDX-License-Identifier: GPL-3.0-or-later

#include <QJsonDocument>
#include <QTest>

#include <KLocalizedString>

#include "FstabParser.h"
#include "UnitGenerator.h"

class TestFstabParser : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void leavesOutOptionsThatOnlyMeanSomethingInFstab() {
        const auto entries = PlasmaQoL::FstabParser::parse(QStringLiteral(
            "//nas/media\t/var/mnt/media\tcifs\tguest,users,x-gvfs-show,comment=nas,nosuid,nodev,noatime,"
            "vers=3,x-systemd.requires=network.target,x-systemd.idle-timeout=2min\t0 0\n"));
        QCOMPARE(entries.size(), 1);
        const PlasmaQoL::Share share = entries.first().toShareModel();
        QCOMPARE(share.options.extra,
                 QStringList({QStringLiteral("nosuid"), QStringLiteral("nodev"), QStringLiteral("noatime")}));
        QCOMPARE(share.options.vers, QStringLiteral("auto"));
        QCOMPARE(share.idleTimeoutSec.value_or(0), 120);
        // Taking over this line must pass the same checks as a new share
        const auto checked = PlasmaQoL::UnitGenerator::validateShare(share);
        QVERIFY2(checked.valid, qPrintable(checked.errors.join(QLatin1Char(' '))));
    }

    void parsesCifsAndSmb3EntriesAndIgnoresOthers() {
        const QString fstab = QStringLiteral(R"(
# /etc/fstab sample
UUID=abc-123 / btrfs subvol=root 0 0
//192.168.1.50/share /mnt/nas cifs credentials=/etc/samba/cred,x-systemd.automount,x-systemd.idle-timeout=10min,uid=1000,gid=1000,nobrl,custom_opt=1 0 0
# //commented.local/old /var/mnt/old cifs guest 0 0
//truenas.local/My\040Media /var/mnt/My\040Media smb3 username=alice,password=supersecret,domain=HOME,ro,noauto 0 0
192.168.1.10:/export /var/mnt/nfs nfs defaults 0 0
malformed line
)");

        const auto entries = PlasmaQoL::FstabParser::parse(fstab);
        QCOMPARE(entries.size(), 2);

        // First entry
        QCOMPARE(entries.at(0).lineNumber, 4);
        QCOMPARE(entries.at(0).server, QStringLiteral("192.168.1.50"));
        QCOMPARE(entries.at(0).shareName, QStringLiteral("share"));
        QCOMPARE(entries.at(0).mountPoint, QStringLiteral("/mnt/nas"));
        QCOMPARE(entries.at(0).hasAutomount, true);
        QCOMPARE(entries.at(0).credentialsFile, QStringLiteral("/etc/samba/cred"));
        QCOMPARE(entries.at(0).hasInlineCredentials, false);

        const PlasmaQoL::Share s0 = entries.at(0).toShareModel();
        QCOMPARE(s0.mountPoint, QStringLiteral("/var/mnt/nas"));
        QCOMPARE(s0.mode, PlasmaQoL::MountMode::Automount);
        QCOMPARE(s0.idleTimeoutSec.value_or(-1), 600);
        QCOMPARE(s0.options.nobrl, true);
        QCOMPARE(s0.options.extra, QStringList{QStringLiteral("custom_opt=1")});

        // Second entry with spaces + inline credentials
        QCOMPARE(entries.at(1).lineNumber, 6);
        QCOMPARE(entries.at(1).server, QStringLiteral("truenas.local"));
        QCOMPARE(entries.at(1).shareName, QStringLiteral("My Media"));
        QCOMPARE(entries.at(1).mountPoint, QStringLiteral("/var/mnt/My Media"));
        QCOMPARE(entries.at(1).hasInlineCredentials, true);
        QCOMPARE(entries.at(1).inlineUsername, QStringLiteral("alice"));
        QCOMPARE(entries.at(1).inlineDomain, QStringLiteral("HOME"));

        const PlasmaQoL::Share s1 = entries.at(1).toShareModel();
        QCOMPARE(s1.mode, PlasmaQoL::MountMode::Manual);
        QCOMPARE(s1.options.readOnly, true);
        // Secret must never appear in serialized Share JSON.
        const QByteArray jsonBytes = QJsonDocument(s1.toJson()).toJson(QJsonDocument::Compact);
        QVERIFY(!jsonBytes.contains("supersecret"));
    }
};

QTEST_MAIN(TestFstabParser)
#include "TestFstabParser.moc"
