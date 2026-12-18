// SPDX-License-Identifier: GPL-3.0-or-later

#include <sys/stat.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>

#include "HelperEngine.h"
#include "Transaction.h"

class TestHelperTransactions : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void createsShareUnitsCredentialsAndBackupWithStrictPermissions() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        PlasmaQoL::Transaction tx(QStringLiteral("Add Media share"));
        tx.addEnsureMountDir(QStringLiteral("/var/mnt/media"), 1000, 1000);
        tx.addWriteCredentials(QStringLiteral("share-1"), QStringLiteral("alice"), QStringLiteral("s3cr3t"),
                               QStringLiteral("HOME"));
        tx.addWriteShareMeta(QStringLiteral("share-1"),
                             QJsonObject{{QStringLiteral("id"), QStringLiteral("share-1")},
                                         {QStringLiteral("displayName"), QStringLiteral("Media")}});
        tx.addWriteUnit(
            QStringLiteral("var-mnt-media.mount"),
            QStringLiteral("[Unit]\nX-PlasmaQoL-Id=share-1\n[Mount]\nWhat=//nas/media\nWhere=/var/mnt/media\n"));
        tx.addDaemonReload();
        tx.addEnableUnit(QStringLiteral("var-mnt-media.mount"));

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY2(res.ok, qPrintable(res.payload.value(QStringLiteral("error")).toString()));

        const QString backupId = res.payload.value(QStringLiteral("backupId")).toString();
        QVERIFY(PlasmaQoL::Helper::HelperEngine::isValidBackupId(backupId));

        // Verify credential directory is 0700 and credential file is 0600
        struct stat dirSt{};
        const QString credDir = fakeRoot.filePath(QStringLiteral("etc/plasmaqol/credentials"));
        QCOMPARE(::stat(QFile::encodeName(credDir).constData(), &dirSt), 0);
        QCOMPARE(static_cast<unsigned int>(dirSt.st_mode & 0777U), 0700U);

        struct stat fileSt{};
        const QString credFile = fakeRoot.filePath(QStringLiteral("etc/plasmaqol/credentials/share-1.cred"));
        QCOMPARE(::stat(QFile::encodeName(credFile).constData(), &fileSt), 0);
        QCOMPARE(static_cast<unsigned int>(fileSt.st_mode & 0777U), 0600U);

        // Verify backup manifest exists and files/ subdir is strictly 0700 while backup dir is 0755
        const QString manifestPath =
            fakeRoot.filePath(QStringLiteral("etc/plasmaqol/backups/%1/manifest.json").arg(backupId));
        QVERIFY(QFileInfo::exists(manifestPath));
        struct stat backupFilesSt{};
        const QString backupFilesDir =
            fakeRoot.filePath(QStringLiteral("etc/plasmaqol/backups/%1/files").arg(backupId));
        QCOMPARE(::stat(QFile::encodeName(backupFilesDir).constData(), &backupFilesSt), 0);
        QCOMPARE(static_cast<unsigned int>(backupFilesSt.st_mode & 0777U), 0700U);
    }

    void refusesToOverwriteOrRemoveForeignUnitAndRejectsTraversal() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        const QString unitDir = fakeRoot.filePath(QStringLiteral("etc/systemd/system"));
        QVERIFY(QDir().mkpath(unitDir));
        const QString foreignUnit = QDir(unitDir).filePath(QStringLiteral("var-mnt-foreign.mount"));
        {
            QFile f(foreignUnit);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Unit]\nDescription=User manual mount\n[Mount]\nWhat=//x/y\nWhere=/var/mnt/foreign\n");
        }

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());

        PlasmaQoL::Transaction overwriteTx(QStringLiteral("Attempt overwrite"));
        overwriteTx.addWriteUnit(QStringLiteral("var-mnt-foreign.mount"),
                                 QStringLiteral("[Unit]\nX-PlasmaQoL-Id=evil\n"));
        QVERIFY(!engine.executeTransaction(overwriteTx.toJsonBytes()).ok);

        PlasmaQoL::Transaction deleteTx(QStringLiteral("Attempt remove"));
        deleteTx.addRemoveUnit(QStringLiteral("var-mnt-foreign.mount"));
        QVERIFY(!engine.executeTransaction(deleteTx.toJsonBytes()).ok);

        PlasmaQoL::Transaction traversalTx(QStringLiteral("Path traversal"));
        traversalTx.addEnsureMountDir(QStringLiteral("/var/mnt/../../etc/pwn"), 1000, 1000);
        QVERIFY(!engine.executeTransaction(traversalTx.toJsonBytes()).ok);

        PlasmaQoL::Transaction newlineCredTx(QStringLiteral("Newline injection"));
        newlineCredTx.addWriteCredentials(QStringLiteral("s1"), QStringLiteral("alice\npassword=hack"),
                                          QStringLiteral("pw"), QString());
        QVERIFY(!engine.executeTransaction(newlineCredTx.toJsonBytes()).ok);
    }

    void rollsBackAllChangesWhenLaterOperationFails() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        // Pre-populate an existing fstab so comment_fstab_line fails on mismatch AFTER writing a unit
        const QString etcDir = fakeRoot.filePath(QStringLiteral("etc"));
        QVERIFY(QDir().mkpath(etcDir));
        {
            QFile f(QDir(etcDir).filePath(QStringLiteral("fstab")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("UUID=123 / btrfs defaults 0 0\n");
        }

        PlasmaQoL::Transaction tx(QStringLiteral("Failing tx"));
        tx.addWriteUnit(QStringLiteral("var-mnt-rollback.mount"),
                        QStringLiteral("[Unit]\nX-PlasmaQoL-Id=rb-1\n[Mount]\n"));
        tx.addWriteCredentials(QStringLiteral("rb-1"), QStringLiteral("bob"), QStringLiteral("pw"), QString());
        // This op will fail at runtime because line 1 does not match expectedLine:
        tx.addCommentFstabLine(1, QStringLiteral("//wrong/line /var/mnt/x cifs guest 0 0"),
                               QStringLiteral("2026-12-18"));

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY(!res.ok);

        // Both newly created files must have been rolled back!
        QVERIFY(!QFileInfo::exists(fakeRoot.filePath(QStringLiteral("etc/systemd/system/var-mnt-rollback.mount"))));
        QVERIFY(!QFileInfo::exists(fakeRoot.filePath(QStringLiteral("etc/plasmaqol/credentials/rb-1.cred"))));
    }

    void removesOnlyEmptyMountDirAndSupportsFstabCommentPolkitAndRestore() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        // Create a non-empty mount dir — remove_mount_dir_if_empty must preserve it!
        const QString nonEmpty = fakeRoot.filePath(QStringLiteral("var/mnt/keepme"));
        QVERIFY(QDir().mkpath(nonEmpty));
        {
            QFile f(QDir(nonEmpty).filePath(QStringLiteral("important.txt")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("hello");
        }

        // Create fstab with a CIFS line
        const QString fstabPath = fakeRoot.filePath(QStringLiteral("etc/fstab"));
        QVERIFY(QDir().mkpath(fakeRoot.filePath(QStringLiteral("etc"))));
        const QString fstabLine = QStringLiteral("//192.168.1.50/share /var/mnt/nas cifs guest 0 0");
        {
            QFile f(fstabPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QStringLiteral("UUID=1 / btrfs defaults 0 0\n%1\n").arg(fstabLine).toUtf8());
        }

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());

        PlasmaQoL::Transaction tx(QStringLiteral("Take over + polkit"));
        tx.addCommentFstabLine(2, fstabLine, QStringLiteral("2026-12-18"));
        tx.addWritePolkitRule({QStringLiteral("var-mnt-nas.mount"), QStringLiteral("var-mnt-nas.automount")});
        tx.addRemoveMountDirIfEmpty(QStringLiteral("/var/mnt/keepme"));
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY2(res.ok, qPrintable(res.payload.value(QStringLiteral("error")).toString()));

        // Non-empty directory MUST still exist
        QVERIFY(QFileInfo::exists(QDir(nonEmpty).filePath(QStringLiteral("important.txt"))));

        // fstab line must be commented out with marker
        {
            QFile f(fstabPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString updated = QString::fromUtf8(f.readAll());
            QVERIFY(updated.contains(QStringLiteral("# moved to PlasmaQoL 2026-12-18")));
            QVERIFY(updated.contains(QStringLiteral("# //192.168.1.50/share")));
        }

        // Polkit rule must exist and contain both units & wheel/verb checks
        const QString rulePath = fakeRoot.filePath(QStringLiteral("etc/polkit-1/rules.d/50-plasmaqol.rules"));
        QVERIFY(QFileInfo::exists(rulePath));
        {
            QFile f(rulePath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString ruleText = QString::fromUtf8(f.readAll());
            QVERIFY(ruleText.contains(QStringLiteral("var-mnt-nas.mount")));
            QVERIFY(ruleText.contains(QStringLiteral("subject.isInGroup(\"wheel\")")));
            QVERIFY(ruleText.contains(QStringLiteral("verb !== \"start\"")));
        }

        // Now restore the backup and confirm fstab is restored & polkit rule removed!
        const QString backupId = res.payload.value(QStringLiteral("backupId")).toString();
        PlasmaQoL::Transaction restoreTx(QStringLiteral("Restore backup"));
        restoreTx.addRestoreBackup(backupId);
        const auto restoreRes = engine.executeTransaction(restoreTx.toJsonBytes());
        QVERIFY2(restoreRes.ok, qPrintable(restoreRes.payload.value(QStringLiteral("error")).toString()));

        QVERIFY(!QFileInfo::exists(rulePath));
        {
            QFile f(fstabPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString restored = QString::fromUtf8(f.readAll());
            QVERIFY(!restored.contains(QStringLiteral("# moved to PlasmaQoL")));
            QVERIFY(restored.contains(fstabLine));
        }
    }

    void writesEncryptedCredentialsRemovesStalePlaintextAndCleansUp() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());
        PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());

        // 1. Write plaintext credential first
        PlasmaQoL::Transaction txPlain(QStringLiteral("Plain cred"));
        txPlain.addWriteCredentials(QStringLiteral("enc-share"), QStringLiteral("alice"), QStringLiteral("topsecret!"),
                                    QString(), false);
        QVERIFY(engine.executeTransaction(txPlain.toJsonBytes()).ok);

        const QString plainPath = fakeRoot.filePath(QStringLiteral("etc/plasmaqol/credentials/enc-share.cred"));
        const QString encPath = fakeRoot.filePath(QStringLiteral("etc/plasmaqol/credentials/enc-share.cred.enc"));
        QVERIFY(QFileInfo::exists(plainPath));
        QVERIFY(!QFileInfo::exists(encPath));

        // 2. Switch to encrypted credential -> writes .cred.enc (0600, no raw plaintext) and removes stale .cred
        PlasmaQoL::Transaction txEnc(QStringLiteral("Encrypted cred"));
        txEnc.addWriteCredentials(QStringLiteral("enc-share"), QStringLiteral("alice"), QStringLiteral("topsecret!"),
                                  QString(), true);
        const auto encRes = engine.executeTransaction(txEnc.toJsonBytes());
        QVERIFY2(encRes.ok, qPrintable(encRes.payload.value(QStringLiteral("error")).toString()));

        QVERIFY(!QFileInfo::exists(plainPath));
        QVERIFY(QFileInfo::exists(encPath));
        struct stat st{};
        QCOMPARE(::stat(QFile::encodeName(encPath).constData(), &st), 0);
        QCOMPARE(static_cast<unsigned int>(st.st_mode & 0777), 0600U);

        QFile encFile(encPath);
        QVERIFY(encFile.open(QIODevice::ReadOnly));
        const QByteArray cipherBytes = encFile.readAll();
        QVERIFY(!cipherBytes.contains("topsecret!"));

        // 3. remove_credentials removes .cred.enc cleanly
        PlasmaQoL::Transaction txRem(QStringLiteral("Remove encrypted cred"));
        txRem.addRemoveCredentials(QStringLiteral("enc-share"));
        QVERIFY(engine.executeTransaction(txRem.toJsonBytes()).ok);
        QVERIFY(!QFileInfo::exists(encPath));
    }
};

QTEST_MAIN(TestHelperTransactions)
#include "TestHelperTransactions.moc"
