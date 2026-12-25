// SPDX-License-Identifier: GPL-3.0-or-later

#include "Share.h"

#include <algorithm>

#include <QJsonArray>
#include <QRegularExpression>

#include <KLocalizedString>

#include "SystemdEscape.h"

namespace PlasmaQoL {

namespace {
QString fstabEscapeField(const QString& field) {
    QString out = field;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\134"));
    out.replace(QLatin1Char(' '), QStringLiteral("\\040"));
    out.replace(QLatin1Char('\t'), QStringLiteral("\\011"));
    return out;
}
} // namespace

QString Share::uncPath() const {
    if (protocol == ShareProtocol::Nfs) {
        const QString exportPath = shareName.startsWith(QLatin1Char('/')) ? shareName : (QLatin1Char('/') + shareName);
        return QStringLiteral("%1:%2").arg(server, exportPath);
    }
    if (protocol == ShareProtocol::Sshfs) {
        const QString userPrefix =
            auth.username.trimmed().isEmpty() ? QString() : (auth.username.trimmed() + QLatin1Char('@'));
        return QStringLiteral("%1%2:%3").arg(userPrefix, server, shareName);
    }
    return QStringLiteral("//%1/%2").arg(server, shareName);
}

quint16 Share::serverPort() const {
    switch (protocol) {
    case ShareProtocol::Nfs:
        return 2049;
    case ShareProtocol::Sshfs:
        return 22;
    case ShareProtocol::Cifs:
        break;
    }
    return 445;
}

QString Share::mountUnitName() const {
    return systemdUnitName(mountPoint, QStringLiteral("mount"));
}

QString Share::automountUnitName() const {
    return systemdUnitName(mountPoint, QStringLiteral("automount"));
}

QString Share::fileSystemType() const {
    switch (protocol) {
    case ShareProtocol::Nfs:
        return QStringLiteral("nfs4");
    case ShareProtocol::Sshfs:
        return QStringLiteral("fuse.sshfs");
    case ShareProtocol::Cifs:
        break;
    }
    return QStringLiteral("cifs");
}

QString Share::toMountOptionsString(bool includeNofailForBoot) const {
    QStringList opts;

    if (protocol == ShareProtocol::Nfs) {
        opts.append(QStringLiteral("nfsvers=4"));
        if (options.readOnly) {
            opts.append(QStringLiteral("ro"));
        }
        opts.append(QStringLiteral("_netdev"));
        if (includeNofailForBoot && mode == MountMode::Boot) {
            opts.append(QStringLiteral("nofail"));
        }
        for (const QString& extraOpt : options.extra) {
            const QString trimmed = extraOpt.trimmed();
            if (!trimmed.isEmpty()) {
                opts.append(trimmed);
            }
        }
        return opts.join(QLatin1Char(','));
    }

    if (protocol == ShareProtocol::Sshfs) {
        opts.append(QStringLiteral("allow_other"));
        opts.append(QStringLiteral("reconnect"));
        opts.append(QStringLiteral("ServerAliveInterval=15"));
        opts.append(QStringLiteral("ServerAliveCountMax=3"));
        if (!auth.credentialFile.isEmpty()) {
            opts.append(QStringLiteral("IdentityFile=%1").arg(auth.credentialFile));
        }
        if (options.readOnly) {
            opts.append(QStringLiteral("ro"));
        }
        opts.append(QStringLiteral("_netdev"));
        if (includeNofailForBoot && mode == MountMode::Boot) {
            opts.append(QStringLiteral("nofail"));
        }
        for (const QString& extraOpt : options.extra) {
            const QString trimmed = extraOpt.trimmed();
            if (!trimmed.isEmpty()) {
                opts.append(trimmed);
            }
        }
        return opts.join(QLatin1Char(','));
    }

    if (auth.kind == ShareAuth::Kind::Guest) {
        opts.append(QStringLiteral("guest"));
    } else if (auth.encryptCredentials) {
        // Resolved at mount time by systemd LoadCredentialEncrypted=smb:... into RAM-only /run/credentials/<unit>/smb.
        opts.append(QStringLiteral("credentials=%d/smb"));
    } else if (!auth.credentialFile.isEmpty()) {
        opts.append(QStringLiteral("credentials=%1").arg(auth.credentialFile));
    }

    opts.append(QStringLiteral("uid=%1").arg(options.uid));
    opts.append(QStringLiteral("gid=%1").arg(options.gid));
    opts.append(QStringLiteral("forceuid"));
    opts.append(QStringLiteral("forcegid"));
    opts.append(QStringLiteral("iocharset=utf8"));

    if (!options.vers.isEmpty() && options.vers != QLatin1StringView("auto")) {
        opts.append(QStringLiteral("vers=%1").arg(options.vers));
    }
    if (options.seal) {
        opts.append(QStringLiteral("seal"));
    }
    if (!options.cache.isEmpty() && options.cache != QLatin1StringView("strict")) {
        opts.append(QStringLiteral("cache=%1").arg(options.cache));
    }
    if (options.readOnly) {
        opts.append(QStringLiteral("ro"));
    }
    if (options.nobrl) {
        opts.append(QStringLiteral("nobrl"));
    }
    if (options.noserverino) {
        opts.append(QStringLiteral("noserverino"));
    }
    if (options.mfsymlinks) {
        opts.append(QStringLiteral("mfsymlinks"));
    }
    if (!options.fileMode.isEmpty()) {
        opts.append(QStringLiteral("file_mode=%1").arg(options.fileMode));
    }
    if (!options.dirMode.isEmpty()) {
        opts.append(QStringLiteral("dir_mode=%1").arg(options.dirMode));
    }

    opts.append(QStringLiteral("_netdev"));
    if (includeNofailForBoot && mode == MountMode::Boot) {
        opts.append(QStringLiteral("nofail"));
    }

    for (const QString& extraOpt : options.extra) {
        const QString trimmed = extraOpt.trimmed();
        if (!trimmed.isEmpty()) {
            opts.append(trimmed);
        }
    }

    return opts.join(QLatin1Char(','));
}

QString Share::toFstabLine() const {
    QStringList opts = toMountOptionsString(false).split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (auth.kind == ShareAuth::Kind::Password && auth.encryptCredentials) {
        for (QString& opt : opts) {
            if (opt == QLatin1StringView("credentials=%d/smb")) {
                opt = QStringLiteral("credentials=/etc/plasmaqol/credentials/%1.cred").arg(id);
            }
        }
    }
    if (mode == MountMode::Automount) {
        opts.append(QStringLiteral("x-systemd.automount"));
        if (idleTimeoutSec.has_value() && *idleTimeoutSec > 0) {
            opts.append(QStringLiteral("x-systemd.idle-timeout=%1").arg(*idleTimeoutSec));
        }
        opts.append(QStringLiteral("noauto"));
    } else if (mode == MountMode::Manual) {
        opts.append(QStringLiteral("noauto"));
    } else if (mode == MountMode::Boot) {
        opts.append(QStringLiteral("nofail"));
    }

    if (options.mountTimeoutSec > 0) {
        opts.append(QStringLiteral("x-systemd.mount-timeout=%1").arg(options.mountTimeoutSec));
    }

    return QStringLiteral("%1 %2 %3 %4 0 0")
        .arg(fstabEscapeField(uncPath()), fstabEscapeField(mountPoint), fileSystemType(), opts.join(QLatin1Char(',')));
}

QJsonObject Share::toJson() const {
    // Secrets (passwords) are NEVER serialized into shares.d/*.json.
    QJsonObject authObj{
        {
            QStringLiteral("kind"),
            auth.kind == ShareAuth::Kind::Password ? QStringLiteral("password") : QStringLiteral("guest"),
        },
    };
    if (!auth.username.isEmpty()) {
        authObj.insert(QStringLiteral("username"), auth.username);
    }
    if (!auth.domain.isEmpty()) {
        authObj.insert(QStringLiteral("domain"), auth.domain);
    }
    if (!auth.credentialFile.isEmpty()) {
        authObj.insert(QStringLiteral("credentialFile"), auth.credentialFile);
    }
    if (auth.kind == ShareAuth::Kind::Password && auth.encryptCredentials) {
        authObj.insert(QStringLiteral("encrypted"), true);
    }

    QJsonArray extraArr;
    for (const QString& item : options.extra) {
        extraArr.append(item);
    }

    QJsonObject optsObj{
        {QStringLiteral("vers"), options.vers},
        {QStringLiteral("seal"), options.seal},
        {QStringLiteral("cache"), options.cache},
        {QStringLiteral("readOnly"), options.readOnly},
        {QStringLiteral("nobrl"), options.nobrl},
        {QStringLiteral("noserverino"), options.noserverino},
        {QStringLiteral("mfsymlinks"), options.mfsymlinks},
        {QStringLiteral("uid"), options.uid},
        {QStringLiteral("gid"), options.gid},
        {QStringLiteral("mountTimeoutSec"), options.mountTimeoutSec},
        {QStringLiteral("extra"), extraArr},
    };
    if (!options.fileMode.isEmpty()) {
        optsObj.insert(QStringLiteral("fileMode"), options.fileMode);
    }
    if (!options.dirMode.isEmpty()) {
        optsObj.insert(QStringLiteral("dirMode"), options.dirMode);
    }

    QJsonObject obj{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("id"), id},
        {QStringLiteral("displayName"), displayName},
        {QStringLiteral("protocol"), protocolToString(protocol)},
        {QStringLiteral("server"), server},
        {QStringLiteral("shareName"), shareName},
        {QStringLiteral("mountPoint"), mountPoint},
        {QStringLiteral("auth"), authObj},
        {QStringLiteral("mode"), modeToString(mode)},
        {QStringLiteral("idleTimeoutSec"), idleTimeoutSec.has_value() ? QJsonValue(*idleTimeoutSec) : QJsonValue()},
        {QStringLiteral("options"), optsObj},
        {QStringLiteral("addToPlaces"), addToPlaces},
    };
    if (!wolMac.trimmed().isEmpty()) {
        obj.insert(QStringLiteral("wolMac"), normalizeMacAddress(wolMac));
        obj.insert(QStringLiteral("wolWaitSec"), wolWaitSec);
    }
    if (!allowedNetworks.isEmpty()) {
        QJsonArray netArr;
        for (const QString& net : allowedNetworks) {
            const QString trimmed = net.trimmed();
            if (!trimmed.isEmpty()) {
                netArr.append(trimmed);
            }
        }
        if (!netArr.isEmpty()) {
            obj.insert(QStringLiteral("allowedNetworks"), netArr);
        }
    }
    return obj;
}

std::optional<Share> Share::fromJson(const QJsonObject& obj) {
    const QString id = obj.value(QStringLiteral("id")).toString().trimmed();
    const QString server = obj.value(QStringLiteral("server")).toString().trimmed();
    const QString shareName = obj.value(QStringLiteral("shareName")).toString().trimmed();
    const QString mountPoint = obj.value(QStringLiteral("mountPoint")).toString().trimmed();
    if (id.isEmpty() || server.isEmpty() || shareName.isEmpty() || mountPoint.isEmpty()) {
        return std::nullopt;
    }

    Share share;
    share.id = id;
    share.protocol = protocolFromString(obj.value(QStringLiteral("protocol")).toString(QStringLiteral("cifs")));
    share.displayName = obj.value(QStringLiteral("displayName")).toString().trimmed();
    if (share.displayName.isEmpty()) {
        share.displayName = shareName;
    }
    share.server = server;
    share.shareName = shareName;
    share.mountPoint = mountPoint;

    const QJsonObject authObj = obj.value(QStringLiteral("auth")).toObject();
    const QString authKind = authObj.value(QStringLiteral("kind")).toString();
    share.auth.kind = (authKind == QLatin1StringView("password")) ? ShareAuth::Kind::Password : ShareAuth::Kind::Guest;
    share.auth.username = authObj.value(QStringLiteral("username")).toString();
    share.auth.domain = authObj.value(QStringLiteral("domain")).toString();
    share.auth.credentialFile = authObj.value(QStringLiteral("credentialFile")).toString();
    share.auth.encryptCredentials = authObj.value(QStringLiteral("encrypted")).toBool(false);

    share.mode = modeFromString(obj.value(QStringLiteral("mode")).toString());
    const QJsonValue idleVal = obj.value(QStringLiteral("idleTimeoutSec"));
    if (idleVal.isDouble()) {
        share.idleTimeoutSec = idleVal.toInt();
    } else {
        share.idleTimeoutSec = std::nullopt;
    }

    const QJsonObject optsObj = obj.value(QStringLiteral("options")).toObject();
    share.options.vers = optsObj.value(QStringLiteral("vers")).toString(QStringLiteral("auto"));
    share.options.seal = optsObj.value(QStringLiteral("seal")).toBool(false);
    share.options.cache = optsObj.value(QStringLiteral("cache")).toString(QStringLiteral("strict"));
    share.options.readOnly = optsObj.value(QStringLiteral("readOnly")).toBool(false);
    share.options.nobrl = optsObj.value(QStringLiteral("nobrl")).toBool(false);
    share.options.noserverino = optsObj.value(QStringLiteral("noserverino")).toBool(false);
    share.options.mfsymlinks = optsObj.value(QStringLiteral("mfsymlinks")).toBool(false);
    share.options.fileMode = optsObj.value(QStringLiteral("fileMode")).toString();
    share.options.dirMode = optsObj.value(QStringLiteral("dirMode")).toString();
    share.options.uid = optsObj.value(QStringLiteral("uid")).toInt(1000);
    share.options.gid = optsObj.value(QStringLiteral("gid")).toInt(1000);
    share.options.mountTimeoutSec = optsObj.value(QStringLiteral("mountTimeoutSec")).toInt(30);

    const QJsonArray extraArr = optsObj.value(QStringLiteral("extra")).toArray();
    for (const auto& item : extraArr) {
        if (item.isString()) {
            share.options.extra.append(item.toString());
        }
    }

    share.addToPlaces = obj.value(QStringLiteral("addToPlaces")).toBool(true);
    share.wolMac = normalizeMacAddress(obj.value(QStringLiteral("wolMac")).toString());
    share.wolWaitSec = std::clamp(obj.value(QStringLiteral("wolWaitSec")).toInt(30), 5, 120);
    const QJsonArray netArr = obj.value(QStringLiteral("allowedNetworks")).toArray();
    for (const auto& item : netArr) {
        if (item.isString()) {
            const QString trimmed = item.toString().trimmed();
            if (!trimmed.isEmpty()) {
                share.allowedNetworks.append(trimmed);
            }
        }
    }
    share.allowedNetworks.removeDuplicates();
    return share;
}

QString Share::normalizeMacAddress(const QString& raw) {
    const QString cleaned = raw.trimmed().toUpper();
    if (cleaned.isEmpty()) {
        return {};
    }
    static const QRegularExpression kMacRe(QStringLiteral("^([0-9A-F]{2}[:-]){5}[0-9A-F]{2}\\z"));
    if (!kMacRe.match(cleaned).hasMatch()) {
        return {};
    }
    QString normalized = cleaned;
    normalized.replace(QLatin1Char('-'), QLatin1Char(':'));
    return normalized;
}

QString Share::protocolToString(ShareProtocol protocol) {
    switch (protocol) {
    case ShareProtocol::Nfs:
        return QStringLiteral("nfs");
    case ShareProtocol::Sshfs:
        return QStringLiteral("sshfs");
    case ShareProtocol::Cifs:
    default:
        return QStringLiteral("cifs");
    }
}

ShareProtocol Share::protocolFromString(const QString& value) {
    const QString lower = value.trimmed().toLower();
    if (lower == QLatin1StringView("nfs") || lower == QLatin1StringView("nfs4")) {
        return ShareProtocol::Nfs;
    }
    if (lower == QLatin1StringView("sshfs") || lower == QLatin1StringView("sftp")) {
        return ShareProtocol::Sshfs;
    }
    return ShareProtocol::Cifs;
}

QString Share::modeToString(MountMode mode) {
    switch (mode) {
    case MountMode::Automount:
        return QStringLiteral("automount");
    case MountMode::Boot:
        return QStringLiteral("boot");
    case MountMode::Manual:
        return QStringLiteral("manual");
    }
    return QStringLiteral("automount");
}

MountMode Share::modeFromString(const QString& value) {
    if (value == QLatin1StringView("boot")) {
        return MountMode::Boot;
    }
    if (value == QLatin1StringView("manual")) {
        return MountMode::Manual;
    }
    return MountMode::Automount;
}

QString Share::modeDisplayLabel(MountMode mode) {
    switch (mode) {
    case MountMode::Automount:
        return i18n("When first opened");
    case MountMode::Boot:
        return i18n("At startup");
    case MountMode::Manual:
        return i18n("Manual");
    }
    return i18n("When first opened");
}

QString Share::statusToString(ShareStatus status) {
    switch (status) {
    case ShareStatus::Mounted:
        return QStringLiteral("mounted");
    case ShareStatus::Ready:
        return QStringLiteral("ready");
    case ShareStatus::Paused:
        return QStringLiteral("paused");
    case ShareStatus::Unmounted:
        return QStringLiteral("unmounted");
    case ShareStatus::Connecting:
        return QStringLiteral("connecting");
    case ShareStatus::Unreachable:
        return QStringLiteral("unreachable");
    case ShareStatus::Failed:
        return QStringLiteral("failed");
    }
    return QStringLiteral("unmounted");
}

QString Share::statusDisplayLabel(ShareStatus status) {
    switch (status) {
    case ShareStatus::Mounted:
        return i18n("Mounted");
    case ShareStatus::Ready:
        return i18n("Ready");
    case ShareStatus::Paused:
        return i18n("Paused");
    case ShareStatus::Unmounted:
        return i18n("Unmounted");
    case ShareStatus::Connecting:
        return i18n("Connecting…");
    case ShareStatus::Unreachable:
        return i18n("Unreachable");
    case ShareStatus::Failed:
        return i18n("Couldn't mount");
    }
    return i18n("Unmounted");
}

} // namespace PlasmaQoL
