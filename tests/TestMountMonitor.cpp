// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "MountMonitor.h"
#include "Share.h"
#include "SharesListModel.h"

class TestMountMonitor : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void shareJsonRoundTripAndFstabLine() {
        PlasmaQoL::Share share;
        share.id = QStringLiteral("7f3c2a10-1111-2222-3333-444455556666");
        share.displayName = QStringLiteral("Media");
        share.server = QStringLiteral("truenas.local");
        share.shareName = QStringLiteral("media");
        share.mountPoint = QStringLiteral("/var/mnt/media");
        share.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        share.auth.username = QStringLiteral("media-user");
        share.auth.credentialFile = QStringLiteral("/etc/plasmaqol/credentials/7f3c2a10.cred");
        share.mode = PlasmaQoL::MountMode::Automount;
        share.idleTimeoutSec = 600;
        share.options.nobrl = true;

        const auto parsed = PlasmaQoL::Share::fromJson(share.toJson());
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->id, share.id);
        QCOMPARE(parsed->displayName, share.displayName);
        QCOMPARE(parsed->uncPath(), QStringLiteral("//truenas.local/media"));
        QCOMPARE(parsed->mountUnitName(), QStringLiteral("var-mnt-media.mount"));
        QCOMPARE(parsed->automountUnitName(), QStringLiteral("var-mnt-media.automount"));
        QCOMPARE(parsed->options.nobrl, true);

        const QString fstabLine = parsed->toFstabLine();
        QVERIFY(fstabLine.contains(QStringLiteral("//truenas.local/media")));
        QVERIFY(fstabLine.contains(QStringLiteral("x-systemd.automount")));
        QVERIFY(fstabLine.contains(QStringLiteral("x-systemd.idle-timeout=600")));
        QVERIFY(fstabLine.contains(QStringLiteral("nobrl")));
    }

    void aggregatesManagedFstabAndLiveMountsWithoutDuplicates() {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());

        const QString sharesDir = temp.filePath(QStringLiteral("shares.d"));
        QVERIFY(QDir().mkpath(sharesDir));

        // Create two real temp mount points so statvfs works for the mounted one
        const QString mediaMount = temp.filePath(QStringLiteral("mnt/media"));
        const QString backupsMount = temp.filePath(QStringLiteral("mnt/backups"));
        const QString nasMount = temp.filePath(QStringLiteral("mnt/nas"));
        const QString liveMount = temp.filePath(QStringLiteral("mnt/live"));
        QVERIFY(QDir().mkpath(mediaMount));
        QVERIFY(QDir().mkpath(backupsMount));
        QVERIFY(QDir().mkpath(nasMount));
        QVERIFY(QDir().mkpath(liveMount));

        // Write 2 managed shares
        auto writeShare = [&](const QString& fileName, const PlasmaQoL::Share& s) {
            QFile f(QDir(sharesDir).filePath(fileName));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(s.toJson()).toJson());
        };

        PlasmaQoL::Share media;
        media.id = QStringLiteral("id-media");
        media.displayName = QStringLiteral("Media");
        media.server = QStringLiteral("truenas.local");
        media.shareName = QStringLiteral("media");
        media.mountPoint = mediaMount;
        media.mode = PlasmaQoL::MountMode::Automount;
        writeShare(QStringLiteral("id-media.json"), media);

        PlasmaQoL::Share backups;
        backups.id = QStringLiteral("id-backups");
        backups.displayName = QStringLiteral("Backups");
        backups.server = QStringLiteral("truenas.local");
        backups.shareName = QStringLiteral("backups");
        backups.mountPoint = backupsMount;
        backups.mode = PlasmaQoL::MountMode::Automount;
        writeShare(QStringLiteral("id-backups.json"), backups);

        // Write fstab with 1 duplicate (media) and 1 external (nas)
        const QString fstabPath = temp.filePath(QStringLiteral("fstab"));
        {
            QFile f(fstabPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QStringLiteral("//truenas.local/media %1 cifs guest 0 0\n"
                                   "//192.168.1.50/share %2 cifs guest,x-systemd.automount 0 0\n")
                        .arg(mediaMount, nasMount)
                        .toUtf8());
        }

        // Write mountinfo: media is live cifs, backups is armed autofs, liveMount is external live cifs
        const QString mountInfoPath = temp.filePath(QStringLiteral("mountinfo"));
        {
            QFile f(mountInfoPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QStringLiteral("101 1 0:60 / %1 rw - cifs //truenas.local/media rw,vers=3.1.1\n"
                                   "102 1 0:61 / %2 rw - autofs systemd-1 rw\n"
                                   "103 1 0:62 / %3 rw - cifs //192.168.1.99/tmp rw,vers=3.0\n")
                        .arg(mediaMount, backupsMount, liveMount)
                        .toUtf8());
        }

        const QString passwordlessMarker = temp.filePath(QStringLiteral("passwordless"));
        PlasmaQoL::MountMonitorConfig cfg{
            .sharesDir = sharesDir,
            .fstabPath = fstabPath,
            .mountInfoPath = mountInfoPath,
            .passwordlessMarkerPath = passwordlessMarker,
            .useSystemdDbus = false,
            .watchMountInfo = false,
            .probeReachability = false,
        };

        PlasmaQoL::MountMonitor monitor(cfg);
        monitor.refresh();

        QCOMPARE(monitor.passwordlessRulePresent(), false);
        // 2 managed + 1 fstab (nas, duplicate media skipped) + 1 live external = 4 total
        QCOMPARE(monitor.entries().size(), 4);

        PlasmaQoL::SharesListModel managedModel(true);
        PlasmaQoL::SharesListModel externalModel(false);
        managedModel.setEntries(monitor.entries(), QStringLiteral("all"));
        externalModel.setEntries(monitor.entries(), QStringLiteral("all"));

        QCOMPARE(managedModel.count(), 2);
        QCOMPARE(externalModel.count(), 2);

        const auto* mediaEntry = managedModel.entryById(QStringLiteral("id-media"));
        QVERIFY(mediaEntry != nullptr);
        QCOMPARE(mediaEntry->status, PlasmaQoL::ShareStatus::Mounted);
        QCOMPARE(mediaEntry->negotiatedDialect, QStringLiteral("SMB 3.1.1"));

        // Disk usage is fetched asynchronously off the GUI thread to avoid blocking on hung CIFS mounts.
        QTRY_VERIFY_WITH_TIMEOUT(
            [&] {
                managedModel.setEntries(monitor.entries(), QStringLiteral("all"));
                const auto* updated = managedModel.entryById(QStringLiteral("id-media"));
                return updated != nullptr && updated->hasUsage;
            }(),
            2000);

        const auto* backupsEntry = managedModel.entryById(QStringLiteral("id-backups"));
        QVERIFY(backupsEntry != nullptr);
        QCOMPARE(backupsEntry->status, PlasmaQoL::ShareStatus::Ready);
        // Armed autofs must NEVER query statvfs
        QCOMPARE(backupsEntry->hasUsage, false);

        // Filter to mounted only: media (managed) + liveMount (external)
        managedModel.setEntries(monitor.entries(), QStringLiteral("mounted"));
        externalModel.setEntries(monitor.entries(), QStringLiteral("mounted"));
        QCOMPARE(managedModel.count(), 1);
        QCOMPARE(externalModel.count(), 1);

        // The rule itself is unreadable for a user, so the helper leaves a file that says it is there
        QFile marker(passwordlessMarker);
        QVERIFY(marker.open(QIODevice::WriteOnly));
        marker.close();
        monitor.refresh();
        QCOMPARE(monitor.passwordlessRulePresent(), true);
    }
};

QTEST_MAIN(TestMountMonitor)
#include "TestMountMonitor.moc"
