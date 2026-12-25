// SPDX-License-Identifier: GPL-3.0-or-later

#include "UnitGenerator.h"

#include <algorithm>

#include <QDir>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <KLocalizedString>

#include "SystemdEscape.h"

namespace PlasmaQoL {

namespace {

bool containsControlChars(const QString& value) {
    return std::ranges::any_of(value, [](const QChar ch) { return ch.unicode() < 0x20 || ch.unicode() == 0x7F; });
}

const QSet<QString>& allowedExtraOptionKeys() {
    static const QSet<QString> kAllowed = {
        QStringLiteral("actimeo"),       QStringLiteral("acdirmax"),      QStringLiteral("acregmax"),
        QStringLiteral("bsize"),         QStringLiteral("closetimeo"),    QStringLiteral("cifsacl"),
        QStringLiteral("dynperm"),       QStringLiteral("echo_interval"), QStringLiteral("forcegid"),
        QStringLiteral("forceuid"),      QStringLiteral("fsc"),           QStringLiteral("handlecache"),
        QStringLiteral("hard"),          QStringLiteral("idsfromsid"),    QStringLiteral("mapchars"),
        QStringLiteral("mfsymlinks"),    QStringLiteral("multichannel"),  QStringLiteral("max_channels"),
        QStringLiteral("netbiosname"),   QStringLiteral("noautotune"),    QStringLiteral("nobrl"),
        QStringLiteral("noatime"),       QStringLiteral("nodev"),         QStringLiteral("noexec"),
        QStringLiteral("nosuid"),        QStringLiteral("relatime"),      QStringLiteral("nocase"),
        QStringLiteral("nohandlecache"), QStringLiteral("nolease"),       QStringLiteral("nolock"),
        QStringLiteral("nomapchars"),    QStringLiteral("noperm"),        QStringLiteral("noposix"),
        QStringLiteral("noserverino"),   QStringLiteral("nosharesock"),   QStringLiteral("nostrictsync"),
        QStringLiteral("nouser_xattr"),  QStringLiteral("port"),          QStringLiteral("posix"),
        QStringLiteral("rsize"),         QStringLiteral("sec"),           QStringLiteral("serverino"),
        QStringLiteral("sfu"),           QStringLiteral("sign"),          QStringLiteral("soft"),
        QStringLiteral("strictsync"),    QStringLiteral("unix"),          QStringLiteral("wsize"),
    };
    return kAllowed;
}

} // namespace

bool UnitGenerator::isValidExtraOption(const QString& option) {
    const QString trimmed = option.trimmed();
    if (trimmed.isEmpty() || containsControlChars(trimmed) || trimmed.contains(QLatin1Char(',')) ||
        trimmed.contains(QLatin1Char(' ')) || trimmed.contains(QLatin1Char(';'))) {
        return false;
    }

    const qsizetype eqIdx = trimmed.indexOf(QLatin1Char('='));
    const QString key = (eqIdx >= 0) ? trimmed.left(eqIdx) : trimmed;
    const QString val = (eqIdx >= 0) ? trimmed.mid(eqIdx + 1) : QString();

    if (!allowedExtraOptionKeys().contains(key)) {
        return false;
    }
    if (eqIdx >= 0) {
        static const QRegularExpression kValPattern(QStringLiteral("^[A-Za-z0-9_.:+-]{1,64}\\z"));
        return kValPattern.match(val).hasMatch();
    }
    return true;
}

ShareValidationResult UnitGenerator::validateShare(const Share& share) {
    ShareValidationResult res;

    static const QRegularExpression kIdPattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_-]{0,63}\\z"));
    if (!kIdPattern.match(share.id).hasMatch()) {
        res.errors.append(i18n("Share ID is invalid."));
    }

    if (share.displayName.trimmed().isEmpty() || share.displayName.size() > 128 ||
        containsControlChars(share.displayName)) {
        res.errors.append(i18n("Display name cannot be empty or contain control characters."));
    }

    // A leading "-" would let mount tools read the address as an option.
    if (share.server.trimmed().isEmpty() || share.server.size() > 255 || share.server.startsWith(QLatin1Char('-')) ||
        containsControlChars(share.server) || share.server.contains(QLatin1Char('/')) ||
        share.server.contains(QLatin1Char('\\')) || share.server.contains(QLatin1Char(' '))) {
        res.errors.append(i18n("Server address must be a valid hostname or IP address."));
    }

    if (share.shareName.trimmed().isEmpty() || share.shareName.size() > 255 || containsControlChars(share.shareName) ||
        share.shareName.contains(QLatin1StringView("..")) || share.shareName.contains(QLatin1Char('\\'))) {
        res.errors.append(i18n("Share name cannot be empty or contain '..'."));
    }

    if (containsControlChars(share.auth.username) || containsControlChars(share.auth.domain)) {
        res.errors.append(i18n("Username and domain cannot contain control characters."));
    }
    static const QRegularExpression kSshUser(QStringLiteral(R"(^(?!-)[^\s@:]*\z)"));
    if (share.protocol == ShareProtocol::Sshfs && !kSshUser.match(share.auth.username.trimmed()).hasMatch()) {
        res.errors.append(i18n(R"(SSH username cannot start with "-" or contain spaces, "@" or ":".)"));
    }
    // ssh would read our file with the password as a private key, and it has no terminal to ask for a password.
    if (share.protocol == ShareProtocol::Sshfs && share.auth.kind == ShareAuth::Kind::Password &&
        (share.auth.credentialFile.isEmpty() ||
         share.auth.credentialFile.startsWith(QLatin1StringView("/etc/plasmaqol/credentials/")))) {
        res.errors.append(i18n("SSHFS shares cannot sign in with a password. Choose \"Guest\" to sign in with the SSH "
                               "key of this PC's root user."));
    }
    if (!share.auth.credentialFile.isEmpty() &&
        (!share.auth.credentialFile.startsWith(QLatin1Char('/')) || containsControlChars(share.auth.credentialFile) ||
         share.auth.credentialFile.contains(QLatin1StringView("..")) ||
         share.auth.credentialFile.contains(QLatin1Char(',')) || share.auth.credentialFile.contains(QLatin1Char(' ')) ||
         QDir::cleanPath(share.auth.credentialFile) != share.auth.credentialFile)) {
        res.errors.append(i18n("Credential file path is invalid."));
    }

    const QString mp = share.mountPoint;
    if (mp.isEmpty() || !mp.startsWith(QLatin1Char('/')) || mp.contains(QLatin1StringView("..")) ||
        containsControlChars(mp) || QDir::cleanPath(mp) != mp || mp == QLatin1StringView("/") ||
        mp == QLatin1StringView("/mnt") || mp == QLatin1StringView("/var/mnt") ||
        mp.startsWith(QLatin1StringView("/mnt/"))) {
        res.errors.append(
            i18n("Mount point must be an absolute real path (on Bazzite use /var/mnt/<name>, not /mnt/<name>)."));
    }

    static const QSet<QString> kValidVers = {
        QStringLiteral("auto"), QStringLiteral("3.1.1"), QStringLiteral("3.0"),
        QStringLiteral("2.1"),  QStringLiteral("1.0"),
    };
    if (!kValidVers.contains(share.options.vers)) {
        res.errors.append(i18n("Unsupported SMB version: %1", share.options.vers));
    }

    static const QSet<QString> kValidCache = {
        QStringLiteral("strict"),
        QStringLiteral("loose"),
        QStringLiteral("none"),
    };
    if (!kValidCache.contains(share.options.cache)) {
        res.errors.append(i18n("Unsupported cache mode: %1", share.options.cache));
    }

    static const QRegularExpression kOctal(QStringLiteral("^0?[0-7]{3,4}\\z"));
    if (!share.options.fileMode.isEmpty() && !kOctal.match(share.options.fileMode).hasMatch()) {
        res.errors.append(i18n("File mode must be an octal permission such as 0644."));
    }
    if (!share.options.dirMode.isEmpty() && !kOctal.match(share.options.dirMode).hasMatch()) {
        res.errors.append(i18n("Directory mode must be an octal permission such as 0755."));
    }

    if (share.options.mountTimeoutSec < 5 || share.options.mountTimeoutSec > 300) {
        res.errors.append(i18n("Mount timeout must be between 5 and 300 seconds."));
    }

    for (const QString& extra : share.options.extra) {
        const QString trimmed = extra.trimmed();
        if (!trimmed.isEmpty() && !isValidExtraOption(trimmed)) {
            res.errors.append(i18n("Unsupported or unsafe extra mount option: %1", trimmed));
        }
    }

    if (!share.wolMac.trimmed().isEmpty() && Share::normalizeMacAddress(share.wolMac).isEmpty()) {
        res.errors.append(i18n("Wake-on-LAN MAC address must look like AA:BB:CC:DD:EE:FF."));
    }
    if (share.wolWaitSec < 5 || share.wolWaitSec > 120) {
        res.errors.append(i18n("Wake-on-LAN wait timeout must be between 5 and 120 seconds."));
    }
    for (const QString& net : share.allowedNetworks) {
        if (containsControlChars(net)) {
            res.errors.append(i18n("Trusted network name contains invalid characters."));
            break;
        }
    }

    res.valid = res.errors.isEmpty();
    return res;
}

QString UnitGenerator::keptPasswordProblem(const Share& before, const Share& after) {
    if (after.auth.kind != ShareAuth::Kind::Password) {
        return {};
    }
    if (before.auth.kind != ShareAuth::Kind::Password) {
        return i18n("Enter the password for %1.", after.auth.username);
    }
    // The user name and domain are saved in the same root-only file as the password.
    if (before.auth.username != after.auth.username || before.auth.domain != after.auth.domain) {
        return i18n("Enter the password again when you change the username or domain.");
    }
    if (before.auth.encryptCredentials != after.auth.encryptCredentials) {
        return i18n("Enter the password again when you change how it is encrypted.");
    }
    return {};
}

QString UnitGenerator::generateMountUnit(const Share& share) {
    QString out;
    out += QStringLiteral("# /etc/systemd/system/%1\n").arg(share.mountUnitName());
    out += QStringLiteral("# Managed by PlasmaQoL. Edit in the app; manual edits may be overwritten.\n");
    out += QStringLiteral("[Unit]\n");
    out += QStringLiteral("Description=PlasmaQoL share: %1 (%2)\n")
               .arg(systemdEscapeSpecifiers(share.displayName), systemdEscapeSpecifiers(share.uncPath()));
    out += QStringLiteral("Wants=network-online.target\n");
    out += QStringLiteral("After=network-online.target\n");
    out += QStringLiteral("X-PlasmaQoL-Id=%1\n\n").arg(share.id);

    out += QStringLiteral("[Mount]\n");
    out += QStringLiteral("What=%1\n").arg(systemdEscapeSpecifiers(share.uncPath()));
    out += QStringLiteral("Where=%1\n").arg(systemdEscapeSpecifiers(share.mountPoint));
    out += QStringLiteral("Type=%1\n").arg(share.fileSystemType());
    if (share.protocol == ShareProtocol::Cifs && share.auth.kind == ShareAuth::Kind::Password &&
        share.auth.encryptCredentials) {
        const QString encPath = share.auth.credentialFile.isEmpty()
                                    ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(share.id)
                                    : share.auth.credentialFile;
        out += QStringLiteral("LoadCredentialEncrypted=smb:%1\n").arg(systemdEscapeSpecifiers(encPath));
    }

    // Escape literal '%' in mount options EXCEPT systemd's own %d specifier for encrypted credentials.
    const QString rawOpts = share.toMountOptionsString(true);
    QString escapedOpts = systemdEscapeSpecifiers(rawOpts);
    if (share.protocol == ShareProtocol::Cifs && share.auth.kind == ShareAuth::Kind::Password &&
        share.auth.encryptCredentials) {
        escapedOpts.replace(QStringLiteral("credentials=%%d/smb"), QStringLiteral("credentials=%d/smb"));
    }
    out += QStringLiteral("Options=%1\n").arg(escapedOpts);
    out += QStringLiteral("TimeoutSec=%1\n").arg(share.options.mountTimeoutSec);

    if (share.mode == MountMode::Boot) {
        out += QStringLiteral("\n[Install]\n");
        out += QStringLiteral("WantedBy=remote-fs.target\n");
    }

    return out;
}

QString UnitGenerator::generateAutomountUnit(const Share& share) {
    QString out;
    out += QStringLiteral("# /etc/systemd/system/%1\n").arg(share.automountUnitName());
    out += QStringLiteral("# Managed by PlasmaQoL. Edit in the app; manual edits may be overwritten.\n");
    out += QStringLiteral("[Unit]\n");
    out += QStringLiteral("Description=PlasmaQoL automount: %1\n").arg(systemdEscapeSpecifiers(share.displayName));
    out += QStringLiteral("X-PlasmaQoL-Id=%1\n\n").arg(share.id);

    out += QStringLiteral("[Automount]\n");
    out += QStringLiteral("Where=%1\n").arg(systemdEscapeSpecifiers(share.mountPoint));
    if (share.idleTimeoutSec.has_value() && *share.idleTimeoutSec > 0) {
        out += QStringLiteral("TimeoutIdleSec=%1\n").arg(*share.idleTimeoutSec);
    }

    out += QStringLiteral("\n[Install]\n");
    out += QStringLiteral("WantedBy=remote-fs.target\n");
    return out;
}

QVector<GeneratedFilePreview> UnitGenerator::buildReviewPreview(const QVector<Share>& shares,
                                                                bool includeCredentialFiles) {
    QVector<GeneratedFilePreview> files;
    for (const Share& share : shares) {
        files.push_back(GeneratedFilePreview{
            .displayPath = QStringLiteral("…/system/%1").arg(share.mountUnitName()),
            .fullPath = QStringLiteral("/etc/systemd/system/%1").arg(share.mountUnitName()),
            .content = generateMountUnit(share),
            .isSecret = false,
        });

        if (share.mode == MountMode::Automount) {
            files.push_back(GeneratedFilePreview{
                .displayPath = QStringLiteral("…/system/%1").arg(share.automountUnitName()),
                .fullPath = QStringLiteral("/etc/systemd/system/%1").arg(share.automountUnitName()),
                .content = generateAutomountUnit(share),
                .isSecret = false,
            });
        }

        if (includeCredentialFiles && share.auth.kind == ShareAuth::Kind::Password) {
            const QString credPath = share.auth.encryptCredentials
                                         ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(share.id)
                                         : QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(share.id);
            files.push_back(GeneratedFilePreview{
                .displayPath = credPath,
                .fullPath = credPath,
                .content = share.auth.encryptCredentials
                               ? i18n("# %1\n# AES-256-GCM encrypted via systemd-creds (TPM2 + host key, mode 0600).\n"
                                      "# Decrypted on demand into RAM-only /run/credentials/ while mounting.\n"
                                      "# Username: %2\n# Password: •••••••••••• (hidden for security)\n",
                                      credPath, share.auth.username)
                               : i18n("# %1\n# Root-only file (mode 0600, directory 0700).\n"
                                      "# Username: %2\n# Password: •••••••••••• (hidden for security)\n",
                                      credPath, share.auth.username),
                .isSecret = true,
            });
        }

        const QString metaPath = QStringLiteral("/etc/plasmaqol/shares.d/%1.json").arg(share.id);
        files.push_back(GeneratedFilePreview{
            .displayPath = QStringLiteral("…/shares.d/%1.json").arg(share.id),
            .fullPath = metaPath,
            .content = QString::fromUtf8(QJsonDocument(share.toJson()).toJson(QJsonDocument::Indented)),
            .isSecret = false,
        });
    }
    return files;
}

Transaction UnitGenerator::buildCreateOrUpdateTransaction(const QVector<Share>& shares, const QString& password,
                                                          bool updateCredentials, const QVector<Share>& replacedShares,
                                                          const QString& description) {
    Transaction tx(description.isEmpty() ? i18n("Add or update %1 network share(s)", shares.size()) : description);

    // Tear down old units if mount point or mode changed on an edited share.
    for (const Share& oldShare : replacedShares) {
        if (oldShare.mode == MountMode::Automount) {
            tx.addStopUnit(oldShare.automountUnitName());
            tx.addDisableUnit(oldShare.automountUnitName());
            tx.addRemoveUnit(oldShare.automountUnitName());
        } else if (oldShare.mode == MountMode::Boot) {
            tx.addDisableUnit(oldShare.mountUnitName());
        }
        tx.addStopUnit(oldShare.mountUnitName());
        tx.addRemoveUnit(oldShare.mountUnitName());
    }

    for (Share share : shares) {
        if (share.auth.kind == ShareAuth::Kind::Password) {
            if (updateCredentials || share.auth.credentialFile.isEmpty()) {
                share.auth.credentialFile = share.auth.encryptCredentials
                                                ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(share.id)
                                                : QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(share.id);
            }
            if (updateCredentials) {
                tx.addWriteCredentials(share.id, share.auth.username, password, share.auth.domain,
                                       share.auth.encryptCredentials);
            }
        } else {
            share.auth.credentialFile.clear();
            const bool hadPassword = std::ranges::any_of(replacedShares, [&share](const Share& old) {
                return old.id == share.id && old.auth.kind == ShareAuth::Kind::Password;
            });
            if (updateCredentials || hadPassword) {
                tx.addRemoveCredentials(share.id);
            }
        }

        const QJsonObject shareJson = share.toJson();
        tx.addEnsureMountDir(share.mountPoint, share.options.uid, share.options.gid);
        tx.addWriteShareMeta(share.id, shareJson);
        tx.addWriteShareUnits(shareJson);
    }

    tx.addDaemonReload();

    for (const Share& share : shares) {
        if (share.mode == MountMode::Automount) {
            tx.addEnableUnit(share.automountUnitName());
            tx.addStartUnit(share.automountUnitName());
        } else if (share.mode == MountMode::Boot) {
            tx.addEnableUnit(share.mountUnitName());
            tx.addStartUnit(share.mountUnitName());
        }
    }

    return tx;
}

Transaction UnitGenerator::buildRemoveTransaction(const Share& share, bool removeEmptyMountDir) {
    Transaction tx(i18n("Remove share %1", share.displayName));

    // Always stop/disable automount BEFORE mount so autofs doesn't immediately re-trigger.
    if (share.mode == MountMode::Automount) {
        tx.addStopUnit(share.automountUnitName());
        tx.addDisableUnit(share.automountUnitName());
        tx.addRemoveUnit(share.automountUnitName());
    } else if (share.mode == MountMode::Boot) {
        tx.addDisableUnit(share.mountUnitName());
    }

    tx.addStopUnit(share.mountUnitName());
    tx.addRemoveUnit(share.mountUnitName());
    tx.addRemoveCredentials(share.id);
    tx.addRemoveShareMeta(share.id);

    if (removeEmptyMountDir) {
        tx.addRemoveMountDirIfEmpty(share.mountPoint);
    }

    tx.addDaemonReload();
    return tx;
}

} // namespace PlasmaQoL
