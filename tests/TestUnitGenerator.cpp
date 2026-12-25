// SPDX-License-Identifier: GPL-3.0-or-later

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "UnitGenerator.h"

class TestUnitGenerator : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void generatesAutomountAndBootUnitsCleanly() {
        PlasmaQoL::Share share;
        share.id = QStringLiteral("7f3c2a10");
        share.displayName = QStringLiteral("Media");
        share.server = QStringLiteral("truenas.local");
        share.shareName = QStringLiteral("media");
        share.mountPoint = QStringLiteral("/var/mnt/media");
        share.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        share.auth.username = QStringLiteral("media-user");
        share.auth.credentialFile = QStringLiteral("/etc/plasmaqol/credentials/7f3c2a10.cred");
        share.mode = PlasmaQoL::MountMode::Automount;
        share.idleTimeoutSec = 600;

        const QString mountUnit = PlasmaQoL::UnitGenerator::generateMountUnit(share);
        QVERIFY(mountUnit.contains(QStringLiteral("X-PlasmaQoL-Id=7f3c2a10")));
        QVERIFY(mountUnit.contains(QStringLiteral("What=//truenas.local/media")));
        QVERIFY(mountUnit.contains(QStringLiteral("Where=/var/mnt/media")));
        QVERIFY(mountUnit.contains(QStringLiteral("Type=cifs")));
        QVERIFY(mountUnit.contains(QStringLiteral("credentials=/etc/plasmaqol/credentials/7f3c2a10.cred")));
        QVERIFY(!mountUnit.contains(QStringLiteral("[Install]")));

        const QString autoUnit = PlasmaQoL::UnitGenerator::generateAutomountUnit(share);
        QVERIFY(autoUnit.contains(QStringLiteral("X-PlasmaQoL-Id=7f3c2a10")));
        QVERIFY(autoUnit.contains(QStringLiteral("Where=/var/mnt/media")));
        QVERIFY(autoUnit.contains(QStringLiteral("TimeoutIdleSec=600")));
        QVERIFY(autoUnit.contains(QStringLiteral("WantedBy=remote-fs.target")));

        // Boot mode must include nofail so offline servers never stall boot
        share.mode = PlasmaQoL::MountMode::Boot;
        const QString bootUnit = PlasmaQoL::UnitGenerator::generateMountUnit(share);
        QVERIFY(bootUnit.contains(QStringLiteral("nofail")));
        QVERIFY(bootUnit.contains(QStringLiteral("[Install]\nWantedBy=remote-fs.target")));
    }

    void rejectsUnsafeOptionsAndInvalidMountPoints() {
        PlasmaQoL::Share share;
        share.id = QStringLiteral("valid-id");
        share.displayName = QStringLiteral("Media");
        share.server = QStringLiteral("truenas.local");
        share.shareName = QStringLiteral("media");
        share.mountPoint = QStringLiteral("/mnt/media"); // symlink on Atomic — must reject

        auto res = PlasmaQoL::UnitGenerator::validateShare(share);
        QVERIFY(!res.valid);

        share.mountPoint = QStringLiteral("/var/mnt/media");
        share.options.extra = {QStringLiteral("credentials=/etc/shadow")};
        res = PlasmaQoL::UnitGenerator::validateShare(share);
        QVERIFY(!res.valid);

        share.options.extra = {QStringLiteral("soft"), QStringLiteral("actimeo=30")};
        res = PlasmaQoL::UnitGenerator::validateShare(share);
        QVERIFY(res.valid);

        // Reject newline/control injection in displayName, username, and credentialFile
        share.displayName = QStringLiteral("Media\nOnFailure=evil.service");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(share).valid);
        share.displayName = QStringLiteral("Media");

        share.auth.username = QStringLiteral("alice\npassword=hack");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(share).valid);
        share.auth.username = QStringLiteral("alice");

        share.auth.credentialFile = QStringLiteral("/etc/plasmaqol/credentials/x.cred,uid=0");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(share).valid);
    }

    void generatedUnitsPassSystemdAnalyzeVerify() {
        const QString bin = QStandardPaths::findExecutable(QStringLiteral("systemd-analyze"));
        if (bin.isEmpty()) {
            QSKIP("systemd-analyze not available");
        }

        PlasmaQoL::Share share;
        share.id = QStringLiteral("verify-123");
        share.displayName = QStringLiteral("100% Media");
        share.server = QStringLiteral("truenas.local");
        share.shareName = QStringLiteral("100%_media");
        share.mountPoint = QStringLiteral("/var/mnt/media");
        share.auth.kind = PlasmaQoL::ShareAuth::Kind::Guest;
        share.mode = PlasmaQoL::MountMode::Automount;
        share.idleTimeoutSec = 600;

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString mountFile = dir.filePath(share.mountUnitName());
        const QString autoFile = dir.filePath(share.automountUnitName());

        {
            QFile f(mountFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(PlasmaQoL::UnitGenerator::generateMountUnit(share).toUtf8());
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup |
                             QFileDevice::ReadOther);
        }
        {
            QFile f(autoFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(PlasmaQoL::UnitGenerator::generateAutomountUnit(share).toUtf8());
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup |
                             QFileDevice::ReadOther);
        }

        QProcess proc;
        proc.start(bin, {QStringLiteral("verify"), mountFile, autoFile});
        QVERIFY(proc.waitForFinished(5000));
        QCOMPARE(proc.exitCode(), 0);
    }

    void generatesAndVerifiesEncryptedCredentialMountUnit() {
        PlasmaQoL::Share share;
        share.id = QStringLiteral("enc-123");
        share.displayName = QStringLiteral("Private NAS");
        share.server = QStringLiteral("truenas.local");
        share.shareName = QStringLiteral("private");
        share.mountPoint = QStringLiteral("/var/mnt/private");
        share.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        share.auth.username = QStringLiteral("josh");
        share.auth.encryptCredentials = true;
        share.auth.credentialFile = QStringLiteral("/etc/plasmaqol/credentials/enc-123.cred.enc");
        share.mode = PlasmaQoL::MountMode::Automount;
        share.idleTimeoutSec = 600;

        const QString mountUnit = PlasmaQoL::UnitGenerator::generateMountUnit(share);
        QVERIFY(mountUnit.contains(
            QStringLiteral("LoadCredentialEncrypted=smb:/etc/plasmaqol/credentials/enc-123.cred.enc\n")));
        QVERIFY(mountUnit.contains(QStringLiteral("Options=credentials=%d/smb,")));
        QVERIFY(!mountUnit.contains(QStringLiteral("credentials=%%d/smb")));

        const QString bin = QStandardPaths::findExecutable(QStringLiteral("systemd-analyze"));
        if (!bin.isEmpty()) {
            QTemporaryDir dir;
            QVERIFY(dir.isValid());
            const QString mountFile = dir.filePath(share.mountUnitName());
            QFile f(mountFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(mountUnit.toUtf8());
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup |
                             QFileDevice::ReadOther);
            f.close();

            QProcess proc;
            proc.start(bin, {QStringLiteral("verify"), mountFile});
            QVERIFY(proc.waitForFinished(5000));
            QCOMPARE(proc.exitCode(), 0);
        }
    }

    void savedPasswordIsOnlyKeptForTheSameAccount() {
        using PlasmaQoL::ShareAuth;
        using PlasmaQoL::UnitGenerator;
        PlasmaQoL::Share before;
        before.id = QStringLiteral("a");
        before.auth.kind = ShareAuth::Kind::Password;
        before.auth.username = QStringLiteral("anna");

        PlasmaQoL::Share after = before;
        after.options.readOnly = true;
        QVERIFY(UnitGenerator::keptPasswordProblem(before, after).isEmpty());

        // The file with the password also holds these, so the change would never reach the server.
        after.auth.username = QStringLiteral("ben");
        QVERIFY(!UnitGenerator::keptPasswordProblem(before, after).isEmpty());
        after = before;
        after.auth.domain = QStringLiteral("OFFICE");
        QVERIFY(!UnitGenerator::keptPasswordProblem(before, after).isEmpty());
        after = before;
        after.auth.encryptCredentials = true;
        QVERIFY(!UnitGenerator::keptPasswordProblem(before, after).isEmpty());

        // There is no saved password yet
        PlasmaQoL::Share guest = before;
        guest.auth.kind = ShareAuth::Kind::Guest;
        QVERIFY(!UnitGenerator::keptPasswordProblem(guest, before).isEmpty());
        QVERIFY(UnitGenerator::keptPasswordProblem(before, guest).isEmpty());
    }

    void switchingToGuestRemovesTheSavedPassword() {
        PlasmaQoL::Share before;
        before.id = QStringLiteral("a");
        before.mountPoint = QStringLiteral("/var/mnt/a");
        before.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        PlasmaQoL::Share guest = before;
        guest.auth.kind = PlasmaQoL::ShareAuth::Kind::Guest;

        const auto removesPassword = [](const PlasmaQoL::Share& from, const PlasmaQoL::Share& to) {
            const auto tx =
                PlasmaQoL::UnitGenerator::buildCreateOrUpdateTransaction({to}, QString(), false, {from}, QString());
            return QJsonDocument(tx.toJson()).toJson().contains("remove_credentials");
        };
        QVERIFY(removesPassword(before, guest));
        QVERIFY(!removesPassword(guest, guest));
        QVERIFY(!removesPassword(before, before));
    }

    void sshfsRefusesPasswords() {
        PlasmaQoL::Share share;
        share.id = QStringLiteral("a");
        share.displayName = QStringLiteral("Data");
        share.server = QStringLiteral("nas.local");
        share.shareName = QStringLiteral("/srv/data");
        share.mountPoint = QStringLiteral("/var/mnt/data");
        share.protocol = PlasmaQoL::ShareProtocol::Sshfs;
        QVERIFY(PlasmaQoL::UnitGenerator::validateShare(share).valid);

        share.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        share.auth.credentialFile = QStringLiteral("/etc/plasmaqol/credentials/a.cred");
        QVERIFY(!PlasmaQoL::UnitGenerator::validateShare(share).valid);
        share.auth.credentialFile = QStringLiteral("/root/.ssh/id_ed25519"); // A real key works
        QVERIFY(PlasmaQoL::UnitGenerator::validateShare(share).valid);
    }
};

QTEST_MAIN(TestUnitGenerator)
#include "TestUnitGenerator.moc"
