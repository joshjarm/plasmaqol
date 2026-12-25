// SPDX-License-Identifier: GPL-3.0-or-later

#include "MountMonitor.h"

#include <algorithm>
#include <fcntl.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMetaObject>
#include <QPointer>
#include <QTcpSocket>
#include <QThreadPool>

#include <KLocalizedString>

#include "FstabParser.h"
#include "MountInfoReader.h"
#include "SettingsStore.h"

namespace PlasmaQoL {

namespace {
constexpr int kDebounceMs = 150;
constexpr int kProbeTimeoutMs = 2000;

QDateTime fromMicrosSinceEpoch(quint64 usec) {
    if (usec == 0) {
        return {};
    }
    return QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(usec / 1000ULL));
}

// The same machine can offer SMB and NFS, and only one of them may be running.
QString serverKey(const Share& share) {
    return QStringLiteral("%1:%2").arg(share.server).arg(share.serverPort());
}

// Asking a mount whose server is gone can block for minutes. Qt waits for its own thread pool when the application
// quits, so these questions get a pool that nothing waits for.
QThreadPool* diskUsagePool() {
    static auto* const pool = new QThreadPool;
    return pool;
}

QString extractDialectFromOptions(const QStringList& opts) {
    for (const QString& opt : opts) {
        if (opt.startsWith(QLatin1StringView("vers="))) {
            return QStringLiteral("SMB %1").arg(opt.mid(5));
        }
    }
    return {};
}
} // namespace

MountMonitor::MountMonitor(MountMonitorConfig config, QObject* parent) : QObject(parent), m_config(std::move(config)) {
    m_debounceTimer.setSingleShot(true);
    m_debounceTimer.setInterval(kDebounceMs);
    connect(&m_debounceTimer, &QTimer::timeout, this, &MountMonitor::refresh);

    if (m_config.watchMountInfo) {
        setupMountInfoWatcher();
    }
    if (m_config.useSystemdDbus) {
        setupSystemdDbusWatcher();
    }
}

MountMonitor::~MountMonitor() {
    if (m_mountInfoNotifier != nullptr) {
        m_mountInfoNotifier->setEnabled(false);
    }
    if (m_mountInfoFd >= 0) {
        ::close(m_mountInfoFd);
        m_mountInfoFd = -1;
    }
}

void MountMonitor::setupMountInfoWatcher() {
    const QByteArray pathBytes = QFile::encodeName(m_config.mountInfoPath);
    m_mountInfoFd = ::open(pathBytes.constData(), O_RDONLY | O_CLOEXEC);
    if (m_mountInfoFd < 0) {
        return;
    }

    // Linux signals mount table changes via POLLPRI on /proc/self/mountinfo.
    m_mountInfoNotifier = new QSocketNotifier(m_mountInfoFd, QSocketNotifier::Exception, this);
    connect(m_mountInfoNotifier, &QSocketNotifier::activated, this, &MountMonitor::scheduleRefresh);
}

void MountMonitor::setupSystemdDbusWatcher() {
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return;
    }

    QDBusMessage subMsg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
        QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("Subscribe"));
    bus.asyncCall(subMsg);

    bus.connect(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
                QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("JobRemoved"), this,
                SLOT(onSystemdJobRemoved(quint32, QDBusObjectPath, QString, QString)));
}

void MountMonitor::scheduleRefresh() {
    if (!m_debounceTimer.isActive()) {
        m_debounceTimer.start();
    }
}

void MountMonitor::onSystemdJobRemoved(quint32 /*id*/, const QDBusObjectPath& /*job*/, const QString& unit,
                                       const QString& /*result*/) {
    if (unit.endsWith(QLatin1StringView(".mount")) || unit.endsWith(QLatin1StringView(".automount"))) {
        scheduleRefresh();
    }
}

QVector<Share> MountMonitor::loadManagedShares(const QString& sharesDir) {
    QVector<Share> shares;
    QDir dir(sharesDir);
    if (!dir.exists()) {
        return shares;
    }

    const QStringList files = dir.entryList({QStringLiteral("*.json")}, QDir::Files | QDir::Readable, QDir::Name);
    for (const QString& fileName : files) {
        QFile file(dir.filePath(fileName));
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject()) {
            continue;
        }
        if (auto parsed = Share::fromJson(doc.object())) {
            shares.push_back(*parsed);
        }
    }

    std::ranges::sort(shares, [](const Share& a, const Share& b) {
        return QString::compare(a.displayName, b.displayName, Qt::CaseInsensitive) < 0;
    });
    return shares;
}

bool MountMonitor::queryDiskUsage(const QString& mountPoint, quint64& totalBytesOut, quint64& usedBytesOut) {
    struct statvfs st{};
    const QByteArray encoded = QFile::encodeName(mountPoint);
    if (::statvfs(encoded.constData(), &st) != 0 || st.f_blocks == 0) {
        return false;
    }

    const quint64 blockSize = st.f_frsize > 0 ? static_cast<quint64>(st.f_frsize) : static_cast<quint64>(st.f_bsize);
    const quint64 total = static_cast<quint64>(st.f_blocks) * blockSize;
    const quint64 freeBlocks = static_cast<quint64>(st.f_bfree) * blockSize;
    totalBytesOut = total;
    usedBytesOut = (total >= freeBlocks) ? (total - freeBlocks) : 0;
    return total > 0;
}

QString MountMonitor::formatByteSize(quint64 bytes) {
    static constexpr double kUnit = 1024.0;
    const auto val = static_cast<double>(bytes);
    if (val >= kUnit * kUnit * kUnit * kUnit) {
        return QStringLiteral("%1 TB").arg(val / (kUnit * kUnit * kUnit * kUnit), 0, 'f', 1);
    }
    if (val >= kUnit * kUnit * kUnit) {
        return QStringLiteral("%1 GB").arg(val / (kUnit * kUnit * kUnit), 0, 'f', 1);
    }
    if (val >= kUnit * kUnit) {
        return QStringLiteral("%1 MB").arg(val / (kUnit * kUnit), 0, 'f', 0);
    }
    if (val >= kUnit) {
        return QStringLiteral("%1 KB").arg(val / kUnit, 0, 'f', 0);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

SystemdUnitState MountMonitor::queryUnitState(const QString& unitName) const {
    SystemdUnitState state;
    if (!m_config.useSystemdDbus) {
        return state;
    }

    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        return state;
    }

    QDBusMessage loadMsg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"),
        QStringLiteral("org.freedesktop.systemd1.Manager"), QStringLiteral("LoadUnit"));
    loadMsg << unitName;
    const QDBusReply<QDBusObjectPath> pathReply = bus.call(loadMsg, QDBus::Block, 2000);
    if (!pathReply.isValid()) {
        return state;
    }

    const QString objPath = pathReply.value().path();
    QDBusMessage unitPropsMsg =
        QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), objPath,
                                       QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
    unitPropsMsg << QStringLiteral("org.freedesktop.systemd1.Unit");
    const QDBusReply<QVariantMap> unitProps = bus.call(unitPropsMsg, QDBus::Block, 2000);
    if (unitProps.isValid()) {
        const QVariantMap map = unitProps.value();
        state.loaded = map.value(QStringLiteral("LoadState")).toString() == QLatin1StringView("loaded");
        state.activeState = map.value(QStringLiteral("ActiveState")).toString();
        state.subState = map.value(QStringLiteral("SubState")).toString();
        state.activeEnterTime = fromMicrosSinceEpoch(map.value(QStringLiteral("ActiveEnterTimestamp")).toULongLong());
        state.stateChangeTime = fromMicrosSinceEpoch(map.value(QStringLiteral("StateChangeTimestamp")).toULongLong());
    }

    if (unitName.endsWith(QLatin1StringView(".mount"))) {
        QDBusMessage mountPropsMsg =
            QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"), objPath,
                                           QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
        mountPropsMsg << QStringLiteral("org.freedesktop.systemd1.Mount");
        const QDBusReply<QVariantMap> mountProps = bus.call(mountPropsMsg, QDBus::Block, 2000);
        if (mountProps.isValid()) {
            state.result = mountProps.value().value(QStringLiteral("Result")).toString();
        }
    }

    return state;
}

void MountMonitor::requestDiskUsageAsync(const QString& mountPoint) {
    if (mountPoint.isEmpty() || m_pendingUsagePaths.contains(mountPoint)) {
        return;
    }
    m_pendingUsagePaths.insert(mountPoint);
    QPointer<MountMonitor> self(this);
    diskUsagePool()->start([self, mountPoint] {
        quint64 total = 0;
        quint64 used = 0;
        const bool ok = queryDiskUsage(mountPoint, total, used);
        if (!self) {
            return;
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, mountPoint, ok, total, used] {
                if (!self) {
                    return;
                }
                self->m_pendingUsagePaths.remove(mountPoint);
                if (!ok) {
                    return;
                }
                const auto prevIt = self->m_usageCache.constFind(mountPoint);
                const bool changed =
                    (prevIt == self->m_usageCache.cend()) || (prevIt->total != total) || (prevIt->used != used);
                self->m_usageCache.insert(mountPoint, DiskUsageSample{.total = total, .used = used});
                if (changed) {
                    self->scheduleRefresh();
                }
            },
            Qt::QueuedConnection);
    });
}

void MountMonitor::probeServer(const Share& share) {
    const QString server = serverKey(share);
    if (!m_config.probeReachability || share.server.isEmpty() || m_activeProbes.contains(server)) {
        return;
    }

    m_activeProbes.insert(server);
    auto* socket = new QTcpSocket(this);
    auto* timer = new QTimer(socket);
    timer->setSingleShot(true);
    timer->setInterval(kProbeTimeoutMs);

    auto finishProbe = [this, server, socket, timer](bool reachable, const QString& peerAddr) {
        if (!m_activeProbes.remove(server)) {
            return;
        }
        timer->stop();
        socket->abort();
        socket->deleteLater();

        const bool changed = !m_reachabilityCache.contains(server) || m_reachabilityCache.value(server) != reachable ||
                             (!peerAddr.isEmpty() && m_resolvedAddressCache.value(server) != peerAddr);
        m_reachabilityCache.insert(server, reachable);
        if (!peerAddr.isEmpty()) {
            m_resolvedAddressCache.insert(server, peerAddr);
        }
        if (changed) {
            scheduleRefresh();
        }
    };

    connect(socket, &QTcpSocket::connected, this,
            [socket, finishProbe] { finishProbe(true, socket->peerAddress().toString()); });
    connect(socket, &QTcpSocket::errorOccurred, this,
            [finishProbe](QAbstractSocket::SocketError) { finishProbe(false, QString()); });
    connect(timer, &QTimer::timeout, this, [finishProbe] { finishProbe(false, QString()); });

    timer->start();
    socket->connectToHost(share.server, share.serverPort());
}

void MountMonitor::refresh() {
    const QVector<Share> managedShares = loadManagedShares(m_config.sharesDir);
    const QVector<FstabCifsEntry> fstabEntries = FstabParser::parseFile(m_config.fstabPath);
    const QVector<MountInfoEntry> mountInfos = MountInfoReader::readSystem(m_config.mountInfoPath);

    QHash<QString, MountInfoEntry> liveCifsByMountPoint;
    QSet<QString> autofsMountPoints;
    for (const MountInfoEntry& mi : mountInfos) {
        const QString normPath = SettingsStore::normalizeMountBase(mi.mountPoint);
        if (mi.isNetworkMount()) {
            liveCifsByMountPoint.insert(normPath, mi);
        } else if (mi.isAutofs()) {
            autofsMountPoints.insert(normPath);
        }
    }

    QVector<ShareEntry> entries;
    QSet<QString> managedMountPoints;

    // 1. Managed shares (/etc/plasmaqol/shares.d/*.json)
    for (const Share& share : managedShares) {
        ShareEntry entry;
        entry.share = share;
        entry.managed = true;
        const QString server = serverKey(share);

        const QString normPath = SettingsStore::normalizeMountBase(share.mountPoint);
        managedMountPoints.insert(normPath);

        const bool isLiveCifs = liveCifsByMountPoint.contains(normPath);
        const bool isAutofsArmed = autofsMountPoints.contains(normPath);
        entry.inMountInfo = isLiveCifs;

        const SystemdUnitState mountState = queryUnitState(share.mountUnitName());
        const SystemdUnitState automountState =
            (share.mode == MountMode::Automount) ? queryUnitState(share.automountUnitName()) : SystemdUnitState{};

        if (isLiveCifs || mountState.activeState == QLatin1StringView("active")) {
            entry.status = ShareStatus::Mounted;
            entry.lastSuccess = mountState.activeEnterTime;
            entry.lastAttempt = mountState.stateChangeTime;
            if (isLiveCifs) {
                const MountInfoEntry& mi = liveCifsByMountPoint.value(normPath);
                entry.negotiatedDialect = extractDialectFromOptions(mi.superOptions);
                // Safe & non-blocking: use cached statvfs() sample immediately and refresh off-thread.
                if (const auto it = m_usageCache.constFind(share.mountPoint); it != m_usageCache.cend()) {
                    entry.hasUsage = true;
                    entry.bytesTotal = it->total;
                    entry.bytesUsed = it->used;
                }
                requestDiskUsageAsync(share.mountPoint);
            }
        } else if (mountState.activeState == QLatin1StringView("activating")) {
            entry.status = ShareStatus::Connecting;
            entry.lastAttempt = mountState.stateChangeTime;
        } else if (mountState.activeState == QLatin1StringView("failed") ||
                   (!mountState.result.isEmpty() && mountState.result != QLatin1StringView("success"))) {
            entry.lastAttempt = mountState.stateChangeTime;
            entry.rawError = mountState.result;
            if (!m_reachabilityCache.value(server, true)) {
                entry.status = ShareStatus::Unreachable;
                entry.errorSummary =
                    i18n("Server is offline or port %1 is unreachable", QString::number(share.serverPort()));
            } else {
                entry.status = ShareStatus::Failed;
                entry.errorSummary = i18n("Mount unit failed (%1)",
                                          mountState.result.isEmpty() ? QStringLiteral("failed") : mountState.result);
            }
            probeServer(share);
        } else if (automountState.activeState == QLatin1StringView("active") || isAutofsArmed) {
            entry.status = ShareStatus::Ready;
            entry.statusDetail = i18n("Mounts when you open it — NAS can sleep");
        } else {
            entry.status = ShareStatus::Unmounted;
            entry.statusDetail = i18n("Not mounted");
        }

        if (isLiveCifs) {
            // It answers, whatever the last test said
            m_reachabilityCache.insert(server, true);
        }
        if (m_reachabilityCache.contains(server)) {
            entry.reachable = m_reachabilityCache.value(server);
        }
        entry.resolvedAddress = m_resolvedAddressCache.value(server);

        entries.push_back(entry);
    }

    // 2. External shares from /etc/fstab (excluding paths already managed by PlasmaQoL)
    QSet<QString> fstabMountPoints;
    for (const FstabCifsEntry& fstab : fstabEntries) {
        const QString normPath = SettingsStore::normalizeMountBase(fstab.mountPoint);
        if (managedMountPoints.contains(normPath)) {
            continue;
        }
        fstabMountPoints.insert(normPath);

        ShareEntry entry;
        entry.share = fstab.toShareModel();
        entry.share.id = QStringLiteral("fstab-line-%1").arg(fstab.lineNumber);
        entry.managed = false;
        entry.fstabLineNumber = fstab.lineNumber;
        entry.fstabRawLine = fstab.rawLine;
        entry.fstabOptions = fstab.options;
        entry.externalAutomount = fstab.hasAutomount;
        entry.externalInlineCreds = fstab.hasInlineCredentials;

        const bool isLiveCifs = liveCifsByMountPoint.contains(normPath);
        const bool isAutofsArmed = autofsMountPoints.contains(normPath);
        entry.inMountInfo = isLiveCifs;

        if (isLiveCifs) {
            entry.status = ShareStatus::Mounted;
            entry.negotiatedDialect = extractDialectFromOptions(liveCifsByMountPoint.value(normPath).superOptions);
            if (const auto it = m_usageCache.constFind(fstab.mountPoint); it != m_usageCache.cend()) {
                entry.hasUsage = true;
                entry.bytesTotal = it->total;
                entry.bytesUsed = it->used;
            }
            requestDiskUsageAsync(fstab.mountPoint);
        } else if (fstab.hasAutomount && isAutofsArmed) {
            entry.status = ShareStatus::Ready;
            entry.statusDetail = i18n("Automount armed via /etc/fstab");
        } else {
            entry.status = ShareStatus::Unmounted;
            entry.statusDetail = i18n("Configured in /etc/fstab");
        }

        entries.push_back(entry);
    }

    // 3. Live mounted CIFS/SMB3 shares from /proc/self/mountinfo not in shares.d or /etc/fstab
    for (auto it = liveCifsByMountPoint.cbegin(); it != liveCifsByMountPoint.cend(); ++it) {
        const QString& normPath = it.key();
        if (managedMountPoints.contains(normPath) || fstabMountPoints.contains(normPath)) {
            continue;
        }

        const MountInfoEntry& mi = it.value();
        ShareEntry entry;
        entry.managed = false;
        entry.inMountInfo = true;
        entry.status = ShareStatus::Mounted;

        QString spec = mi.source;
        spec.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (spec.startsWith(QLatin1StringView("//"))) {
            const QString stripped = spec.mid(2);
            const qsizetype slashIdx = stripped.indexOf(QLatin1Char('/'));
            if (slashIdx > 0) {
                entry.share.server = stripped.left(slashIdx);
                entry.share.shareName = stripped.mid(slashIdx + 1);
            } else {
                entry.share.server = stripped;
                entry.share.shareName = QStringLiteral("share");
            }
        } else {
            entry.share.server = spec;
            entry.share.shareName = QStringLiteral("share");
        }

        entry.share.id = QStringLiteral("live-%1").arg(mi.mountId);
        entry.share.mountPoint = mi.mountPoint;
        const QString leaf = mi.mountPoint.section(QLatin1Char('/'), -1);
        entry.share.displayName = leaf.isEmpty() ? entry.share.shareName : leaf;
        entry.share.mode = MountMode::Manual;
        entry.negotiatedDialect = extractDialectFromOptions(mi.superOptions);

        if (const auto uIt = m_usageCache.constFind(mi.mountPoint); uIt != m_usageCache.cend()) {
            entry.hasUsage = true;
            entry.bytesTotal = uIt->total;
            entry.bytesUsed = uIt->used;
        }
        requestDiskUsageAsync(mi.mountPoint);

        entries.push_back(entry);
    }

    m_entries = entries;

    const bool hasPolkitRule = QFileInfo::exists(m_config.passwordlessMarkerPath);
    if (m_passwordlessRulePresent != hasPolkitRule) {
        m_passwordlessRulePresent = hasPolkitRule;
        Q_EMIT passwordlessRuleChanged(m_passwordlessRulePresent);
    }

    Q_EMIT entriesUpdated(m_entries);
}

} // namespace PlasmaQoL
