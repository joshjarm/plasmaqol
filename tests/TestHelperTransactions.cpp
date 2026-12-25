// SPDX-License-Identifier: GPL-3.0-or-later

#include <sys/stat.h>
#include <unistd.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>

#include "HelperEngine.h"
#include "Transaction.h"

namespace {

QJsonObject makeValidShareJson(const QString& id, const QString& mountPoint,
                               const QString& mode = QStringLiteral("automount")) {
    return QJsonObject{
        {QStringLiteral("id"), id},
        {QStringLiteral("displayName"), QStringLiteral("Media")},
        {QStringLiteral("server"), QStringLiteral("nas.local")},
        {QStringLiteral("shareName"), QStringLiteral("media")},
        {QStringLiteral("mountPoint"), mountPoint},
        {QStringLiteral("mode"), mode},
        {QStringLiteral("idleTimeoutSec"), 600},
        {QStringLiteral("auth"),
         QJsonObject{
             {QStringLiteral("kind"), QStringLiteral("password")},
             {QStringLiteral("username"), QStringLiteral("alice")},
             {QStringLiteral("credentialFile"), QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(id)},
         }},
        {QStringLiteral("options"),
         QJsonObject{
             {QStringLiteral("vers"), QStringLiteral("auto")},
             {QStringLiteral("cache"), QStringLiteral("strict")},
             {QStringLiteral("uid"), 1000},
             {QStringLiteral("gid"), 1000},
             {QStringLiteral("mountTimeoutSec"), 30},
         }},
    };
}

void writeTo(const QString& path, const QByteArray& content) {
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(content);
}

QByteArray readFrom(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// A root folder with a stand-in for systemctl, which remembers unit states as files.
class FakeSystemd {
  public:
    FakeSystemd() {
        QDir(m_state.path()).mkpath(QStringLiteral("on"));
        writeTo(program(), QStringLiteral(R"(#!/bin/sh
state='%1/on'; units='%2/etc/systemd/system'
[ -f '%1/special' ] && . '%1/special'
for unit; do :; done
case $1 in
    is-active) test -e "$state/active $unit" ;;
    is-enabled) test -e "$state/enabled $unit" ;;
    show) test -e "$units/$unit" && echo loaded || echo not-found ;;
    start) test -e "$units/$unit" && : >"$state/active $unit" ;;
    stop) rm "$state/active $unit" 2>/dev/null || test -e "$units/$unit" ;;
    enable) test -e "$units/$unit" && : >"$state/enabled $unit" ;;
    disable) test -e "$units/$unit" && rm -f "$state/enabled $unit" ;;
esac
)")
                               .arg(m_state.path(), root.path())
                               .toUtf8());
        QFile::setPermissions(program(), QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    }
    QString program() const { return m_state.filePath(QStringLiteral("systemctl")); }
    QString state() const {
        return QDir(m_state.filePath(QStringLiteral("on"))).entryList(QDir::Files, QDir::Name).join(QLatin1Char('\n'));
    }
    bool hasUnit(const QString& unit) const {
        return QFileInfo::exists(root.filePath(QStringLiteral("etc/systemd/system/") + unit));
    }
    void runOn(const QString& command, const QString& script) {
        writeTo(m_state.filePath(QStringLiteral("special")),
                QStringLiteral("if [ \"$*\" = '%1' ]; then %2; fi\n").arg(command, script).toUtf8());
    }
    void failOn(const QString& command) { runOn(command, QStringLiteral("exit 1")); }
    static PlasmaQoL::Transaction addShare() {
        PlasmaQoL::Transaction tx(QStringLiteral("Add"));
        tx.addEnsureMountDir(QStringLiteral("/var/mnt/s"), -1, -1);
        tx.addWriteShareUnits(makeValidShareJson(QStringLiteral("s"), QStringLiteral("/var/mnt/s")));
        tx.addDaemonReload();
        tx.addEnableUnit(QStringLiteral("var-mnt-s.automount"));
        tx.addStartUnit(QStringLiteral("var-mnt-s.automount"));
        return tx;
    }

    QTemporaryDir root;

  private:
    QTemporaryDir m_state;
};

} // namespace

class TestHelperTransactions : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void createsShareUnitsCredentialsAndBackupWithStrictPermissions() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        const QJsonObject shareJson = makeValidShareJson(QStringLiteral("share-1"), QStringLiteral("/var/mnt/media"));

        PlasmaQoL::Transaction tx(QStringLiteral("Add Media share"));
        tx.addEnsureMountDir(QStringLiteral("/var/mnt/media"), 1000, 1000);
        tx.addWriteCredentials(QStringLiteral("share-1"), QStringLiteral("alice"), QStringLiteral("s3cr3t"),
                               QStringLiteral("HOME"));
        tx.addWriteShareMeta(QStringLiteral("share-1"), shareJson);
        tx.addWriteShareUnits(shareJson);
        tx.addDaemonReload();
        tx.addEnableUnit(QStringLiteral("var-mnt-media.automount"));

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY2(res.ok, qPrintable(res.payload.value(QStringLiteral("error")).toString()));

        const QString backupId = res.payload.value(QStringLiteral("backupId")).toString();
        QVERIFY(PlasmaQoL::Helper::HelperEngine::isValidBackupId(backupId));

        // Verify synthesized mount and automount units exist with strict Type=cifs and X-PlasmaQoL-Id
        const QString mountUnitPath = fakeRoot.filePath(QStringLiteral("etc/systemd/system/var-mnt-media.mount"));
        const QString autoUnitPath = fakeRoot.filePath(QStringLiteral("etc/systemd/system/var-mnt-media.automount"));
        QVERIFY(QFileInfo::exists(mountUnitPath));
        QVERIFY(QFileInfo::exists(autoUnitPath));
        {
            QFile f(mountUnitPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString content = QString::fromUtf8(f.readAll());
            QVERIFY(content.contains(QStringLiteral("X-PlasmaQoL-Id=share-1")));
            QVERIFY(content.contains(QStringLiteral("Type=cifs\n")));
            QVERIFY(content.contains(QStringLiteral("Where=/var/mnt/media\n")));
        }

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

    void refusesToOverwriteOrRemoveForeignUnitAndRejectsInjectionsAndSymlinks() {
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

        // Cannot overwrite foreign unit via write_share_units
        PlasmaQoL::Transaction overwriteTx(QStringLiteral("Attempt overwrite"));
        overwriteTx.addWriteShareUnits(
            makeValidShareJson(QStringLiteral("evil"), QStringLiteral("/var/mnt/foreign"), QStringLiteral("manual")));
        QVERIFY(!engine.executeTransaction(overwriteTx.toJsonBytes()).ok);

        // Cannot remove foreign unit
        PlasmaQoL::Transaction deleteTx(QStringLiteral("Attempt remove"));
        deleteTx.addRemoveUnit(QStringLiteral("var-mnt-foreign.mount"));
        QVERIFY(!engine.executeTransaction(deleteTx.toJsonBytes()).ok);

        // Rejects directive injection via newline in displayName
        QJsonObject injectedShare = makeValidShareJson(QStringLiteral("inj-1"), QStringLiteral("/var/mnt/inj"));
        injectedShare.insert(QStringLiteral("displayName"), QStringLiteral("Media\nOnFailure=evil.service"));
        PlasmaQoL::Transaction injectTx(QStringLiteral("Directive injection"));
        injectTx.addWriteShareUnits(injectedShare);
        QVERIFY(!engine.executeTransaction(injectTx.toJsonBytes()).ok);

        // Rejects a server or SSH user that mount tools would read as an option
        const auto sshfsAccepted = [&engine](const QString& server, const QString& user) {
            QJsonObject share = makeValidShareJson(QStringLiteral("ssh-1"), QStringLiteral("/var/mnt/ssh"));
            share.insert(QStringLiteral("protocol"), QStringLiteral("sshfs"));
            share.insert(QStringLiteral("server"), server);
            share.insert(QStringLiteral("shareName"), QStringLiteral("/srv"));
            share.insert(QStringLiteral("auth"), QJsonObject{{QStringLiteral("username"), user}});
            PlasmaQoL::Transaction tx(QStringLiteral("SSHFS share"));
            tx.addWriteShareUnits(share);
            return engine.executeTransaction(tx.toJsonBytes()).ok;
        };
        QVERIFY(!sshfsAccepted(QStringLiteral("-oProxyCommand=evil"), QString()));
        QVERIFY(!sshfsAccepted(QStringLiteral("nas.local"), QStringLiteral("-oProxyCommand=evil")));
        QVERIFY(sshfsAccepted(QStringLiteral("my-nas.local"), QStringLiteral("backup-user")));

        // Rejects fstab markerDate newline injection (S2)
        PlasmaQoL::Transaction fstabInjTx(QStringLiteral("fstab markerDate injection"));
        fstabInjTx.addCommentFstabLine(1, QStringLiteral("//nas/a /var/mnt/a cifs guest 0 0"),
                                       QStringLiteral("2026-12-19\n//evil/root /etc cifs guest 0 0"));
        QVERIFY(!engine.executeTransaction(fstabInjTx.toJsonBytes()).ok);

        // Rejects forbidden system prefixes (S3)
        QVERIFY(!PlasmaQoL::Helper::HelperEngine::isValidMountPoint(QStringLiteral("/root/.ssh")));
        QVERIFY(!PlasmaQoL::Helper::HelperEngine::isValidMountPoint(QStringLiteral("/run/systemd/test")));
        QVERIFY(!PlasmaQoL::Helper::HelperEngine::isValidMountPoint(QStringLiteral("/tmp/evil")));
        QVERIFY(!PlasmaQoL::Helper::HelperEngine::isValidMountPoint(QStringLiteral("/var/lib/evil")));
        QVERIFY(!PlasmaQoL::Helper::HelperEngine::isValidMountPoint(QStringLiteral("/var/roothome/evil")));
        QVERIFY(PlasmaQoL::Helper::HelperEngine::isValidMountPoint(QStringLiteral("/var/mnt/media")));

        // Rejects symlink traversal in ensure_mount_dir (S3)
        QVERIFY(QDir().mkpath(fakeRoot.filePath(QStringLiteral("var/mnt"))));
        const QString targetDir = fakeRoot.filePath(QStringLiteral("etc"));
        QVERIFY(QDir().mkpath(targetDir));
        const QString symlinkPath = fakeRoot.filePath(QStringLiteral("var/mnt/linkdir"));
        QCOMPARE(::symlink(QFile::encodeName(targetDir).constData(), QFile::encodeName(symlinkPath).constData()), 0);
        PlasmaQoL::Transaction symlinkTx(QStringLiteral("Symlink escape"));
        symlinkTx.addEnsureMountDir(QStringLiteral("/var/mnt/linkdir/pwn"), 1000, 1000);
        QVERIFY(!engine.executeTransaction(symlinkTx.toJsonBytes()).ok);

        // Rejects foreign units in write_polkit_rule (S4)
        PlasmaQoL::Transaction polkitTx(QStringLiteral("Foreign polkit unit"));
        polkitTx.addWritePolkitRule({QStringLiteral("var-mnt-foreign.mount")});
        QVERIFY(!engine.executeTransaction(polkitTx.toJsonBytes()).ok);

        // Rejects path traversal and newline credential injection
        PlasmaQoL::Transaction traversalTx(QStringLiteral("Path traversal"));
        traversalTx.addEnsureMountDir(QStringLiteral("/var/mnt/../../etc/pwn"), 1000, 1000);
        QVERIFY(!engine.executeTransaction(traversalTx.toJsonBytes()).ok);

        PlasmaQoL::Transaction newlineCredTx(QStringLiteral("Newline injection"));
        newlineCredTx.addWriteCredentials(QStringLiteral("s1"), QStringLiteral("alice\npassword=hack"),
                                          QStringLiteral("pw"), QString());
        QVERIFY(!engine.executeTransaction(newlineCredTx.toJsonBytes()).ok);
    }

    void rollsBackAllChangesAndCleansBackupDirWhenLaterOperationFails() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        const QString etcDir = fakeRoot.filePath(QStringLiteral("etc"));
        QVERIFY(QDir().mkpath(etcDir));
        {
            QFile f(QDir(etcDir).filePath(QStringLiteral("fstab")));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("UUID=123 / btrfs defaults 0 0\n");
        }

        PlasmaQoL::Transaction tx(QStringLiteral("Failing tx"));
        tx.addWriteShareUnits(
            makeValidShareJson(QStringLiteral("rb-1"), QStringLiteral("/var/mnt/rollback"), QStringLiteral("manual")));
        tx.addWriteCredentials(QStringLiteral("rb-1"), QStringLiteral("bob"), QStringLiteral("pw"), QString());
        // This op will fail at runtime because line 1 does not match expectedLine:
        tx.addCommentFstabLine(1, QStringLiteral("//wrong/line /var/mnt/x cifs guest 0 0"),
                               QStringLiteral("2026-12-18"));

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY(!res.ok);

        // Both newly created files AND the partial backup directory must have been cleaned up!
        QVERIFY(!QFileInfo::exists(fakeRoot.filePath(QStringLiteral("etc/systemd/system/var-mnt-rollback.mount"))));
        QVERIFY(!QFileInfo::exists(fakeRoot.filePath(QStringLiteral("etc/plasmaqol/credentials/rb-1.cred"))));
        const QDir backupsDir(fakeRoot.filePath(QStringLiteral("etc/plasmaqol/backups")));
        QVERIFY(backupsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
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
        tx.addUnmountIfMounted(QStringLiteral("/var/mnt/nas"));
        tx.addCommentFstabLine(2, fstabLine, QStringLiteral("2026-12-18"));
        tx.addWriteShareUnits(makeValidShareJson(QStringLiteral("nas-1"), QStringLiteral("/var/mnt/nas")));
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

    void commentsOutOneFstabLineAndKeepsEveryOtherByte() {
        QTemporaryDir fakeRoot;
        const QString fstab = fakeRoot.filePath(QStringLiteral("etc/fstab"));
        QVERIFY(QDir().mkpath(fakeRoot.filePath(QStringLiteral("etc"))));
        // Tabs between the fields, and a comment in an old encoding
        const QByteArray line = "//nas/media\t/var/mnt/media\tcifs\tguest\t0 0";
        const QByteArray others = "# B\xfcro\nLABEL=data /data ext4 defaults 0 0\n";
        writeTo(fstab, others + line + "\n");
        QVERIFY(QFile::setPermissions(fstab, QFileDevice::ReadOwner | QFileDevice::WriteOwner));

        PlasmaQoL::Transaction tx(QStringLiteral("Take over"));
        tx.addCommentFstabLine(3, QString::fromUtf8(line), QStringLiteral("2026-12-24"));
        const auto res = PlasmaQoL::Helper::HelperEngine(fakeRoot.path()).executeTransaction(tx.toJsonBytes());
        QVERIFY2(res.ok, qPrintable(res.payload.value(QStringLiteral("error")).toString()));
        QCOMPARE(readFrom(fstab), others + "# moved to PlasmaQoL 2026-12-24\n# " + line + "\n");
        QCOMPARE(QFile::permissions(fstab) & (QFileDevice::ReadGroup | QFileDevice::ReadOther), 0);
    }

    void acceptsDomainAccountsAndRefusesNamesWithALineBreak() {
        QTemporaryDir fakeRoot;
        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        PlasmaQoL::Transaction domainUser(QStringLiteral("Account from a domain"));
        domainUser.addEnsureMountDir(QStringLiteral("/var/mnt/a"), 1668601105, 1668600513);
        QVERIFY(engine.executeTransaction(domainUser.toJsonBytes()).ok);
        QJsonObject share = makeValidShareJson(QStringLiteral("dom"), QStringLiteral("/var/mnt/a"));
        const auto withUid = [&share](const QJsonValue& uid) {
            QJsonObject options = share.value(QStringLiteral("options")).toObject();
            options.insert(QStringLiteral("uid"), uid);
            share.insert(QStringLiteral("options"), options);
            return PlasmaQoL::Helper::HelperEngine::synthesizeShareUnits(share);
        };
        QVERIFY(withUid(1668601105).mountUnitContent.contains(QStringLiteral("uid=1668601105,")));
        // 2^32 - 1 tells chown to change nothing
        QVERIFY(!withUid(4294967295.0).ok);
        QVERIFY(!withUid(-5).ok);

        using Engine = PlasmaQoL::Helper::HelperEngine;
        QVERIFY(!Engine::isValidShareId(QStringLiteral("a\n")));
        QVERIFY(!Engine::isValidUnitName(QStringLiteral("a.mount\n")));
        QVERIFY(!Engine::isValidBackupId(QStringLiteral("20261224T120000Z\n")));
        QVERIFY(!Engine::isValidMarkerDate(QStringLiteral("2026-12-24\n")));
    }

    void tellsTheApplicationAboutThePolkitRuleAndLeavesOutMissingUnits() {
        QTemporaryDir fakeRoot;
        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        const QString rule = fakeRoot.filePath(QStringLiteral("etc/polkit-1/rules.d/50-plasmaqol.rules"));
        const QString marker = fakeRoot.filePath(QStringLiteral("etc/plasmaqol/passwordless"));

        PlasmaQoL::Transaction on(QStringLiteral("On"));
        on.addWriteShareUnits(makeValidShareJson(QStringLiteral("s"), QStringLiteral("/var/mnt/s")));
        on.addWritePolkitRule({QStringLiteral("var-mnt-s.mount"), QStringLiteral("var-mnt-deleted.mount")});
        const auto res = engine.executeTransaction(on.toJsonBytes());
        QVERIFY2(res.ok, qPrintable(res.payload.value(QStringLiteral("error")).toString()));
        QVERIFY(readFrom(rule).contains("var-mnt-s.mount"));
        QVERIFY(!readFrom(rule).contains("var-mnt-deleted.mount"));
        QVERIFY(QFile::permissions(marker) & QFileDevice::ReadOther);

        PlasmaQoL::Transaction off(QStringLiteral("Off"));
        off.addRemovePolkitRule();
        QVERIFY(engine.executeTransaction(off.toJsonBytes()).ok);
        QVERIFY(!QFileInfo::exists(rule));
        QVERIFY(!QFileInfo::exists(marker));
    }

    void failedRequestPutsUnitsAndFoldersBack() {
        FakeSystemd systemd;
        const PlasmaQoL::Helper::HelperEngine engine(systemd.root.path(), systemd.program());
        QVERIFY(engine.executeTransaction(systemd.addShare().toJsonBytes()).ok);
        QCOMPARE(systemd.state(), QStringLiteral("active var-mnt-s.automount\nenabled var-mnt-s.automount"));
        const QString folder = systemd.root.filePath(QStringLiteral("var/mnt/s"));
        QVERIFY(QFile::setPermissions(folder, QFileDevice::ReadOwner | QFileDevice::ExeOwner));

        // Removes everything, then fails at the last step
        PlasmaQoL::Transaction tx(QStringLiteral("Edit that fails"));
        tx.addStopUnit(QStringLiteral("var-mnt-s.automount"));
        tx.addDisableUnit(QStringLiteral("var-mnt-s.automount"));
        tx.addRemoveUnit(QStringLiteral("var-mnt-s.automount"));
        tx.addRemoveMountDirIfEmpty(QStringLiteral("/var/mnt/s"));
        tx.addWriteShareUnits(
            makeValidShareJson(QStringLiteral("s"), QStringLiteral("/var/mnt/new"), QStringLiteral("boot")));
        tx.addDaemonReload();
        tx.addEnableUnit(QStringLiteral("var-mnt-new.mount"));
        systemd.failOn(QStringLiteral("start var-mnt-new.mount"));
        tx.addStartUnit(QStringLiteral("var-mnt-new.mount"));
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY(!res.ok);
        QVERIFY(res.payload.value(QStringLiteral("error")).toString().contains(QStringLiteral("var-mnt-new.mount")));

        QCOMPARE(systemd.state(), QStringLiteral("active var-mnt-s.automount\nenabled var-mnt-s.automount"));
        QVERIFY(systemd.hasUnit(QStringLiteral("var-mnt-s.automount")));
        QVERIFY(!systemd.hasUnit(QStringLiteral("var-mnt-new.mount")));
        QCOMPARE(QFile::permissions(folder) & QFileDevice::ReadOther, 0);
        QVERIFY(QFileInfo(folder).isDir());
    }

    void removesAShareWhoseUnitsWereDeletedByHand() {
        FakeSystemd systemd;
        const PlasmaQoL::Helper::HelperEngine engine(systemd.root.path(), systemd.program());
        PlasmaQoL::Transaction tx(QStringLiteral("Remove"));
        tx.addStopUnit(QStringLiteral("var-mnt-gone.automount"));
        tx.addDisableUnit(QStringLiteral("var-mnt-gone.automount"));
        tx.addRemoveUnit(QStringLiteral("var-mnt-gone.automount"));
        const auto res = engine.executeTransaction(tx.toJsonBytes());
        QVERIFY2(res.ok, qPrintable(res.payload.value(QStringLiteral("error")).toString()));
    }

    void restoringABackupSwitchesUnitsToo() {
        FakeSystemd systemd;
        const PlasmaQoL::Helper::HelperEngine engine(systemd.root.path(), systemd.program());
        const auto restore = [&engine](const PlasmaQoL::Helper::ExecutionResult& earlier) {
            PlasmaQoL::Transaction tx(QStringLiteral("Restore"));
            tx.addRestoreBackup(earlier.payload.value(QStringLiteral("backupId")).toString());
            return engine.executeTransaction(tx.toJsonBytes());
        };
        // Undo adding a share: the unit must not keep running without its file
        const auto added = engine.executeTransaction(systemd.addShare().toJsonBytes());
        QVERIFY(added.ok);
        const auto undone = restore(added);
        QVERIFY2(undone.ok, qPrintable(undone.payload.value(QStringLiteral("error")).toString()));
        QCOMPARE(systemd.state(), QString());
        QVERIFY(!systemd.hasUnit(QStringLiteral("var-mnt-s.automount")));
        // Undo that again: the share must work without another step
        QVERIFY(restore(undone).ok);
        QCOMPARE(systemd.state(), QStringLiteral("active var-mnt-s.automount\nenabled var-mnt-s.automount"));
        QVERIFY(systemd.hasUnit(QStringLiteral("var-mnt-s.automount")));
    }

    void keepsTheBackupIfAFileCannotBePutBack() {
        QTemporaryDir fakeRoot;
        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        PlasmaQoL::Transaction add(QStringLiteral("Add"));
        add.addWriteShareMeta(QStringLiteral("s"), QJsonObject{{QStringLiteral("id"), QStringLiteral("first")}});
        QVERIFY(engine.executeTransaction(add.toJsonBytes()).ok);
        const QString shares = fakeRoot.filePath(QStringLiteral("etc/plasmaqol/shares.d"));

        // The fake systemctl takes the folder away in the middle of the request
        FakeSystemd systemd;
        systemd.runOn(QStringLiteral("daemon-reload"),
                      QStringLiteral("rm -r '%1'; ln -s /proc/nowhere '%1'; exit 1").arg(shares));
        const PlasmaQoL::Helper::HelperEngine unlucky(fakeRoot.path(), systemd.program());
        PlasmaQoL::Transaction tx(QStringLiteral("Change"));
        tx.addWriteShareMeta(QStringLiteral("s"), QJsonObject{{QStringLiteral("id"), QStringLiteral("second")}});
        tx.addDaemonReload();
        const auto res = unlucky.executeTransaction(tx.toJsonBytes());
        QVERIFY(!res.ok);
        static const QRegularExpression kFolder(QStringLiteral("/etc/plasmaqol/backups/\\S+/files"));
        const QString copies = kFolder.match(res.payload.value(QStringLiteral("error")).toString()).captured();
        QVERIFY(!copies.isEmpty());
        QVERIFY(
            readFrom(fakeRoot.path() + copies + QStringLiteral("/etc/plasmaqol/shares.d/s.json")).contains("first"));
    }

    void synthesizesNfsAndSshfsUnitsSafely() {
        QJsonObject nfsShare = makeValidShareJson(QStringLiteral("nfs-1"), QStringLiteral("/var/mnt/nfsdata"));
        nfsShare.insert(QStringLiteral("protocol"), QStringLiteral("nfs"));
        nfsShare.insert(QStringLiteral("shareName"), QStringLiteral("/export/data"));

        const auto nfsSynth = PlasmaQoL::Helper::HelperEngine::synthesizeShareUnits(nfsShare);
        QVERIFY2(nfsSynth.ok, qPrintable(nfsSynth.error));
        QVERIFY(nfsSynth.mountUnitContent.contains(QStringLiteral("Type=nfs4\n")));
        QVERIFY(nfsSynth.mountUnitContent.contains(QStringLiteral("What=nas.local:/export/data\n")));
        QVERIFY(nfsSynth.mountUnitContent.contains(QStringLiteral("nfsvers=4")));

        QJsonObject sshShare = makeValidShareJson(QStringLiteral("ssh-1"), QStringLiteral("/var/mnt/devbox"));
        sshShare.insert(QStringLiteral("protocol"), QStringLiteral("sshfs"));
        sshShare.insert(QStringLiteral("shareName"), QStringLiteral("/home/alice/work"));
        const auto sshSynth = PlasmaQoL::Helper::HelperEngine::synthesizeShareUnits(sshShare);
        QVERIFY2(sshSynth.ok, qPrintable(sshSynth.error));
        QVERIFY(sshSynth.mountUnitContent.contains(QStringLiteral("Type=fuse.sshfs\n")));
        QVERIFY(sshSynth.mountUnitContent.contains(QStringLiteral("What=alice@nas.local:/home/alice/work\n")));
        QVERIFY(sshSynth.mountUnitContent.contains(QStringLiteral("reconnect")));
    }
};

QTEST_MAIN(TestHelperTransactions)
#include "TestHelperTransactions.moc"
