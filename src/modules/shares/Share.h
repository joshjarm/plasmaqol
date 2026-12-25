// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace PlasmaQoL {

struct ShareAuth {
    enum class Kind {
        Guest,
        Password,
    };

    Kind kind = Kind::Guest;
    QString username;
    QString domain;
    QString credentialFile;
    bool encryptCredentials = false;
};

struct ShareOptions {
    QString vers = QStringLiteral("auto");
    bool seal = false;
    QString cache = QStringLiteral("strict");
    bool readOnly = false;
    bool nobrl = false;
    bool noserverino = false;
    bool mfsymlinks = false;
    QString fileMode;
    QString dirMode;
    int uid = 1000;
    int gid = 1000;
    int mountTimeoutSec = 30;
    QStringList extra;
};

enum class ShareProtocol {
    Cifs,
    Nfs,
    Sshfs,
};

enum class MountMode {
    Automount,
    Boot,
    Manual,
};

enum class ShareStatus {
    Mounted,
    Ready,
    Paused,
    Unmounted,
    Connecting,
    Unreachable,
    Failed,
};

struct Share {
    QString id;
    QString displayName;
    ShareProtocol protocol = ShareProtocol::Cifs;
    QString server;
    QString shareName;
    QString mountPoint;
    ShareAuth auth;
    MountMode mode = MountMode::Automount;
    std::optional<int> idleTimeoutSec = 600;
    ShareOptions options;
    bool addToPlaces = true;

    // v1.1: Wake-on-LAN & Network-aware mounting
    QString wolMac;
    int wolWaitSec = 30;
    QStringList allowedNetworks;

    QString uncPath() const;
    QString mountUnitName() const;
    QString automountUnitName() const;
    QString toMountOptionsString(bool includeNofailForBoot = true) const;
    QString toFstabLine() const;

    QJsonObject toJson() const;
    static std::optional<Share> fromJson(const QJsonObject& obj);
    static QString normalizeMacAddress(const QString& raw);

    /// File system type for mount units and /etc/fstab.
    QString fileSystemType() const;
    /// TCP port that the server of this share answers on.
    quint16 serverPort() const;

    static QString protocolToString(ShareProtocol protocol);
    static ShareProtocol protocolFromString(const QString& value);

    static QString modeToString(MountMode mode);
    static MountMode modeFromString(const QString& value);
    static QString modeDisplayLabel(MountMode mode);
    static QString statusToString(ShareStatus status);
    static QString statusDisplayLabel(ShareStatus status);
};

struct ShareEntry {
    Share share;
    bool managed = true;
    ShareStatus status = ShareStatus::Unmounted;
    QString statusDetail;
    QString errorSummary;
    QString rawError;
    QDateTime lastSuccess;
    QDateTime lastAttempt;

    bool hasUsage = false;
    quint64 bytesTotal = 0;
    quint64 bytesUsed = 0;

    std::optional<bool> reachable;
    QString resolvedAddress;
    QString negotiatedDialect;

    // v1.1: Network-aware gating state
    bool networkAllowed = true;
    QString networkStatusNote;

    // External (/etc/fstab or live mountinfo) metadata
    int fstabLineNumber = 0;
    QString fstabRawLine;
    QStringList fstabOptions;
    bool externalAutomount = false;
    bool externalInlineCreds = false;
    bool inMountInfo = false;
};

} // namespace PlasmaQoL
