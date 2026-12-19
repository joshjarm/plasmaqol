// SPDX-License-Identifier: GPL-3.0-or-later

#include "SharesModule.h"

#include <algorithm>
#include <unistd.h>

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <KIO/OpenUrlJob>
#include <KLocalizedString>

#include "ErrorDecoder.h"
#include "JournalReader.h"
#include "ModuleRegistry.h"
#include "SettingsStore.h"
#include "ShareProfileIO.h"
#include "UnitGenerator.h"

namespace PlasmaQoL {

namespace {
QString normalizeLocalFilePath(const QString& pathOrUrl) {
    QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith(QLatin1StringView("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

QString sanitizeFolderLeaf(const QString& rawName) {
    QString leaf = rawName.trimmed();
    leaf.replace(QLatin1Char('/'), QLatin1Char('_'));
    leaf.replace(QLatin1Char('\\'), QLatin1Char('_'));
    leaf.remove(QRegularExpression(QStringLiteral("^\\.+")));
    if (leaf.isEmpty()) {
        leaf = QStringLiteral("share");
    }
    return leaf;
}
} // namespace

SharesModule::SharesModule(ModuleRegistry* registry, SettingsStore* settings, MountMonitorConfig monitorConfig,
                           QObject* parent)
    : QObject(parent), m_registry(registry), m_settings(settings), m_monitor(std::move(monitorConfig), this),
      m_discovery(this), m_networkWatcher(m_monitor.config().useSystemdDbus, this), m_probe(this), m_wol(this),
      m_notifier(this), m_broker(QString::fromLatin1(PrivilegedBroker::kDefaultHelperPath), true, this), m_places(this),
      m_managedModel(true, this), m_externalModel(false, this) {
    connect(&m_monitor, &MountMonitor::entriesUpdated, this, &SharesModule::onEntriesUpdated);
    connect(&m_networkWatcher, &NetworkWatcher::networksChanged, this, &SharesModule::onNetworksChanged);
    connect(&m_wol, &WakeOnLan::wakeFinished, this, &SharesModule::onWakeFinished);
    connect(&m_monitor, &MountMonitor::passwordlessRuleChanged, this, [this](bool present) {
        if (m_passwordlessEnabled != present) {
            m_passwordlessEnabled = present;
            Q_EMIT passwordlessEnabledChanged();
        }
    });
    connect(&m_broker, &PrivilegedBroker::transactionFinished, this, &SharesModule::onBrokerFinished);
    connect(&m_notifier, &Notifier::fixActionTriggered, this, [this](const QString& shareId) {
        setActiveDetailsShareId(shareId);
        Q_EMIT openShareDetailsRequested(shareId);
    });
    connect(&m_notifier, &Notifier::openShareTriggered, this, [this](const QString& shareId) {
        if (const ShareEntry* entry = findEntryById(shareId)) {
            openInDolphin(entry->share.mountPoint);
        }
    });
    connect(&m_probe, &SmbClientProbe::busyChanged, this, &SharesModule::probeBusyChanged);
    connect(&m_probe, &SmbClientProbe::probeFinished, this, [this](const SmbProbeResult& res) {
        QVariantList shareList;
        int visibleCount = 0;
        for (const DiscoveredShareItem& item : res.shares) {
            if (!item.isHidden) {
                ++visibleCount;
            }
            shareList.append(QVariantMap{
                {QStringLiteral("name"), item.name},
                {QStringLiteral("comment"), item.comment},
                {QStringLiteral("isHidden"), item.isHidden},
            });
        }
        Q_EMIT connectionTestFinished(QVariantMap{
            {QStringLiteral("ok"), res.ok},
            {QStringLiteral("dialect"), res.dialect},
            {QStringLiteral("signingOn"), res.signingOn},
            {QStringLiteral("signingKnown"), res.signingKnown},
            {QStringLiteral("visibleShareCount"), visibleCount},
            {QStringLiteral("shares"), shareList},
            {QStringLiteral("errorMessage"), res.errorMessage},
            {QStringLiteral("ntStatusCode"), res.ntStatusCode},
        });
    });

    if (m_settings != nullptr) {
        connect(m_settings, &SettingsStore::activeFilterChanged, this, &SharesModule::onFilterChanged);
    }

    refresh();
}

int SharesModule::totalCount() const {
    return m_managedCount + m_externalCount;
}

int SharesModule::mountedCount() const {
    return m_mountedCount;
}

int SharesModule::problemCount() const {
    return m_problemCount;
}

int SharesModule::managedCount() const {
    return m_managedCount;
}

int SharesModule::externalCount() const {
    return m_externalCount;
}

bool SharesModule::passwordlessEnabled() const {
    return m_passwordlessEnabled;
}

int SharesModule::currentUid() const {
    return static_cast<int>(::getuid());
}

int SharesModule::currentGid() const {
    return static_cast<int>(::getgid());
}

bool SharesModule::systemdCredsAvailable() const {
    return !QStandardPaths::findExecutable(QStringLiteral("systemd-creds")).isEmpty();
}

bool SharesModule::tpm2Available() const {
    return QFileInfo::exists(QStringLiteral("/dev/tpmrm0")) || QFileInfo::exists(QStringLiteral("/dev/tpm0"));
}

QVariantList SharesModule::networkProfiles() const {
    return m_networkWatcher.profilesVariantList();
}

QString SharesModule::activeNetworkSummary() const {
    return m_networkWatcher.activeSummary();
}

QString SharesModule::lastCheckedLabel() const {
    if (!m_lastChecked.isValid()) {
        return i18n("Not checked yet");
    }
    const qint64 secs = m_lastChecked.secsTo(QDateTime::currentDateTime());
    if (secs < 60) {
        return i18n("Last checked just now");
    }
    return i18n("Last checked at %1", m_lastChecked.toString(QStringLiteral("HH:mm")));
}

void SharesModule::setSelectedShareId(const QString& shareId) {
    if (m_selectedShareId == shareId) {
        return;
    }
    m_selectedShareId = shareId;
    Q_EMIT selectedShareIdChanged();
}

void SharesModule::setActiveDetailsShareId(const QString& shareId) {
    if (m_activeDetailsShareId == shareId) {
        return;
    }
    m_activeDetailsShareId = shareId;
    Q_EMIT activeDetailsShareIdChanged();
}

void SharesModule::setBusy(bool busy) {
    if (m_busy == busy) {
        return;
    }
    m_busy = busy;
    Q_EMIT busyChanged();
}

void SharesModule::refresh() {
    m_monitor.refresh();
}

void SharesModule::openInDolphin(const QString& mountPoint) {
    if (mountPoint.isEmpty()) {
        return;
    }
    auto* job = new KIO::OpenUrlJob(QUrl::fromLocalFile(mountPoint), QStringLiteral("inode/directory"), this);
    connect(job, &KJob::result, this, [this, mountPoint](KJob* finishedJob) {
        if (finishedJob->error() != 0) {
            Q_EMIT statusBannerRequested(i18n("Could not open %1: %2", mountPoint, finishedJob->errorString()), true);
        }
    });
    job->start();
}

void SharesModule::openSelectedShare() {
    if (const ShareEntry* entry = findEntryById(m_selectedShareId)) {
        openInDolphin(entry->share.mountPoint);
    }
}

bool SharesModule::copyToClipboard(const QString& text) {
    if (QClipboard* clipboard = QGuiApplication::clipboard(); clipboard != nullptr) {
        clipboard->setText(text);
        Q_EMIT statusBannerRequested(i18n("Copied to clipboard."), false);
        return true;
    }
    return false;
}

QString SharesModule::fstabLineForShare(const QString& shareId) const {
    if (const ShareEntry* entry = findEntryById(shareId)) {
        return !entry->fstabRawLine.isEmpty() ? entry->fstabRawLine.trimmed() : entry->share.toFstabLine();
    }
    return {};
}

QVariantMap SharesModule::parseServerInput(const QString& rawInput) const {
    QString trimmed = rawInput.trimmed();
    QString server;
    QString shareName;
    QString username;

    if (trimmed.startsWith(QLatin1StringView("smb://"), Qt::CaseInsensitive)) {
        const QUrl url(trimmed);
        server = url.host();
        username = url.userName();
        QString path = url.path();
        while (path.startsWith(QLatin1Char('/'))) {
            path.remove(0, 1);
        }
        if (!path.isEmpty()) {
            shareName = path.section(QLatin1Char('/'), 0, 0);
        }
    } else {
        trimmed.replace(QLatin1Char('\\'), QLatin1Char('/'));
        while (trimmed.startsWith(QLatin1Char('/'))) {
            trimmed.remove(0, 1);
        }
        const qsizetype slash = trimmed.indexOf(QLatin1Char('/'));
        if (slash > 0) {
            server = trimmed.left(slash);
            shareName = trimmed.mid(slash + 1).section(QLatin1Char('/'), 0, 0);
        } else {
            server = std::move(trimmed);
        }
    }

    return {
        {QStringLiteral("server"), server.trimmed()},
        {QStringLiteral("shareName"), shareName.trimmed()},
        {QStringLiteral("username"), username.trimmed()},
        {QStringLiteral("hasShare"), !shareName.trimmed().isEmpty()},
    };
}

QString SharesModule::suggestMountPoint(const QString& shareName) const {
    const QString base = (m_settings != nullptr) ? m_settings->defaultMountBase() : QStringLiteral("/var/mnt");
    return QDir(base).filePath(sanitizeFolderLeaf(shareName));
}

QString SharesModule::checkMountPointWarning(const QString& mountPoint, const QString& ignoreShareId) const {
    const QString normalized = SettingsStore::normalizeMountBase(mountPoint);
    for (const ShareEntry& entry : m_allEntries) {
        if (!ignoreShareId.isEmpty() && entry.share.id == ignoreShareId) {
            continue;
        }
        if (SettingsStore::normalizeMountBase(entry.share.mountPoint) == normalized) {
            return i18n("Mount point is already used by \"%1\". Pick a different folder.", entry.share.displayName);
        }
    }

    const QFileInfo info(normalized);
    if (info.exists()) {
        if (!info.isDir()) {
            return i18n("A regular file already exists at %1.", normalized);
        }
        const QDir dir(normalized);
        if (!dir.entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty()) {
            return i18n("Folder %1 is not empty. Mounting here will hide its existing files while mounted.",
                        normalized);
        }
    }
    return {};
}

Share SharesModule::shareFromVariantMap(const QVariantMap& map) const {
    Share s;
    s.id = map.value(QStringLiteral("id")).toString().trimmed();
    if (s.id.isEmpty()) {
        s.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    s.server = map.value(QStringLiteral("server")).toString().trimmed();
    s.shareName = map.value(QStringLiteral("shareName")).toString().trimmed();
    s.protocol = Share::protocolFromString(map.value(QStringLiteral("protocol"), QStringLiteral("cifs")).toString());
    s.displayName = map.value(QStringLiteral("displayName")).toString().trimmed();
    if (s.displayName.isEmpty()) {
        s.displayName = s.shareName;
    }
    s.mountPoint = SettingsStore::normalizeMountBase(map.value(QStringLiteral("mountPoint")).toString());

    const QString authKind = map.value(QStringLiteral("authKind"), QStringLiteral("guest")).toString();
    s.auth.kind = (authKind == QLatin1StringView("password")) ? ShareAuth::Kind::Password : ShareAuth::Kind::Guest;
    s.auth.username = map.value(QStringLiteral("username")).toString().trimmed();
    s.auth.domain = map.value(QStringLiteral("domain")).toString().trimmed();
    s.auth.encryptCredentials = map.value(QStringLiteral("encryptCredentials"), false).toBool();
    if (s.auth.kind == ShareAuth::Kind::Password) {
        s.auth.credentialFile = s.auth.encryptCredentials
                                    ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(s.id)
                                    : QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(s.id);
    }

    s.mode = Share::modeFromString(map.value(QStringLiteral("mode"), QStringLiteral("automount")).toString());
    const int idleSec = map.value(QStringLiteral("idleTimeoutSec"), 600).toInt();
    if (s.mode == MountMode::Automount && idleSec > 0) {
        s.idleTimeoutSec = idleSec;
    } else {
        s.idleTimeoutSec = std::nullopt;
    }

    s.options.vers = map.value(QStringLiteral("vers"), QStringLiteral("auto")).toString();
    s.options.seal = map.value(QStringLiteral("seal"), false).toBool();
    s.options.cache = map.value(QStringLiteral("cache"), QStringLiteral("strict")).toString();
    s.options.readOnly = map.value(QStringLiteral("readOnly"), false).toBool();
    s.options.nobrl = map.value(QStringLiteral("nobrl"), false).toBool();
    s.options.noserverino = map.value(QStringLiteral("noserverino"), false).toBool();
    s.options.mfsymlinks = map.value(QStringLiteral("mfsymlinks"), false).toBool();
    s.options.fileMode = map.value(QStringLiteral("fileMode")).toString().trimmed();
    s.options.dirMode = map.value(QStringLiteral("dirMode")).toString().trimmed();
    s.options.uid = map.value(QStringLiteral("uid"), currentUid()).toInt();
    s.options.gid = map.value(QStringLiteral("gid"), currentGid()).toInt();
    s.options.mountTimeoutSec = map.value(QStringLiteral("mountTimeoutSec"), 30).toInt();

    const QString extraRaw = map.value(QStringLiteral("extraOptions")).toString();
    for (const QString& part : extraRaw.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            s.options.extra.append(trimmed);
        }
    }

    s.addToPlaces = map.value(QStringLiteral("addToPlaces"), true).toBool();
    s.wolMac = map.value(QStringLiteral("wolMac")).toString().trimmed();
    s.wolWaitSec = std::clamp(map.value(QStringLiteral("wolWaitSec"), 30).toInt(), 5, 120);
    const QVariant allowedVar = map.value(QStringLiteral("allowedNetworks"));
    if (allowedVar.canConvert<QStringList>()) {
        for (const QString& item : allowedVar.toStringList()) {
            const QString trimmed = item.trimmed();
            if (!trimmed.isEmpty()) {
                s.allowedNetworks.append(trimmed);
            }
        }
    } else if (allowedVar.canConvert<QVariantList>()) {
        for (const QVariant& item : allowedVar.toList()) {
            const QString trimmed = item.toString().trimmed();
            if (!trimmed.isEmpty()) {
                s.allowedNetworks.append(trimmed);
            }
        }
    }
    s.allowedNetworks.removeDuplicates();
    return s;
}

QVariantMap SharesModule::validateDraftShare(const QVariantMap& draft) const {
    const Share share = shareFromVariantMap(draft);
    const ShareValidationResult res = UnitGenerator::validateShare(share);
    return {
        {QStringLiteral("valid"), res.valid},
        {QStringLiteral("errors"), res.errors},
    };
}

QVariantList SharesModule::buildReviewPreview(const QVariantList& drafts, bool updateCredentials) const {
    QVector<Share> shares;
    shares.reserve(drafts.size());
    for (const QVariant& item : drafts) {
        shares.push_back(shareFromVariantMap(item.toMap()));
    }

    const QVector<GeneratedFilePreview> previews = UnitGenerator::buildReviewPreview(shares, updateCredentials);
    QVariantList out;
    for (const GeneratedFilePreview& fp : previews) {
        out.append(QVariantMap{
            {QStringLiteral("displayPath"), fp.displayPath},
            {QStringLiteral("fullPath"), fp.fullPath},
            {QStringLiteral("content"), fp.content},
            {QStringLiteral("isSecret"), fp.isSecret},
        });
    }
    return out;
}

QString SharesModule::fstabLinesForDrafts(const QVariantList& drafts) const {
    QStringList lines;
    for (const QVariant& item : drafts) {
        lines.append(shareFromVariantMap(item.toMap()).toFstabLine());
    }
    return lines.join(QLatin1Char('\n'));
}

QString SharesModule::allFilesTextForDrafts(const QVariantList& drafts, bool updateCredentials) const {
    QVector<Share> shares;
    shares.reserve(drafts.size());
    for (const QVariant& item : drafts) {
        shares.push_back(shareFromVariantMap(item.toMap()));
    }

    QStringList blocks;
    const QVector<GeneratedFilePreview> previews = UnitGenerator::buildReviewPreview(shares, updateCredentials);
    for (const GeneratedFilePreview& fp : previews) {
        blocks.append(QStringLiteral("=== %1 ===\n%2").arg(fp.fullPath, fp.content));
    }
    return blocks.join(QStringLiteral("\n\n"));
}

void SharesModule::startDiscovery() {
    m_discovery.startDiscovery();
}

void SharesModule::stopDiscovery() {
    m_discovery.stopDiscovery();
}

void SharesModule::testConnection(const QString& server, bool guest, const QString& username, const QString& password,
                                  const QString& domain) {
    m_probe.probeAsync(server, guest, username, password, domain);
}

void SharesModule::applyDraftShares(const QVariantList& drafts, const QString& password, bool updateCredentials,
                                    const QString& editingShareId) {
    if (m_busy || drafts.isEmpty()) {
        return;
    }

    QVector<Share> replaced;
    const ShareEntry* existingEntry = nullptr;
    if (!editingShareId.isEmpty()) {
        if (const ShareEntry* existing = findEntryById(editingShareId); existing != nullptr && existing->managed) {
            existingEntry = existing;
            replaced.push_back(existing->share);
        }
    }

    QVector<Share> shares;
    shares.reserve(drafts.size());
    for (const QVariant& item : drafts) {
        Share s = shareFromVariantMap(item.toMap());
        if (existingEntry != nullptr && !updateCredentials && s.auth.kind == ShareAuth::Kind::Password) {
            if (s.auth.encryptCredentials != existingEntry->share.auth.encryptCredentials) {
                Q_EMIT applyFinished(
                    false, i18n("Re-enter the share password when changing the credential encryption setting."));
                return;
            }
            if (!existingEntry->share.auth.credentialFile.isEmpty()) {
                s.auth.credentialFile = existingEntry->share.auth.credentialFile;
            }
        }
        const ShareValidationResult vr = UnitGenerator::validateShare(s);
        if (!vr.valid) {
            Q_EMIT applyFinished(false, vr.errors.join(QStringLiteral(" ")));
            return;
        }
        shares.push_back(std::move(s));
    }

    Transaction tx = UnitGenerator::buildCreateOrUpdateTransaction(
        shares, password, updateCredentials, replaced,
        editingShareId.isEmpty() ? i18n("Add %1 network share(s)", shares.size())
                                 : i18n("Update share %1", shares.first().displayName));

    // Keep passwordless polkit rule allowlist synchronized when enabled.
    if (m_passwordlessEnabled) {
        QStringList units = allManagedUnitNames();
        for (const Share& oldShare : replaced) {
            units.removeAll(oldShare.mountUnitName());
            units.removeAll(oldShare.automountUnitName());
        }
        for (const Share& s : shares) {
            units.append(s.mountUnitName());
            if (s.mode == MountMode::Automount) {
                units.append(s.automountUnitName());
            }
        }
        units.removeDuplicates();
        units.sort();
        tx.addWritePolkitRule(units);
    }

    m_pendingKind = PendingActionKind::AddOrEdit;
    m_pendingShares = shares;
    m_pendingRemovedShares = replaced;
    setBusy(true);
    m_broker.executeAsync(tx);
}

void SharesModule::removeShare(const QString& shareId, bool removeEmptyDir) {
    if (m_busy) {
        return;
    }
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr || !entry->managed) {
        return;
    }

    Transaction tx = UnitGenerator::buildRemoveTransaction(entry->share, removeEmptyDir);

    if (m_passwordlessEnabled) {
        QStringList units = allManagedUnitNames();
        units.removeAll(entry->share.mountUnitName());
        units.removeAll(entry->share.automountUnitName());
        units.removeDuplicates();
        units.sort();
        tx.addWritePolkitRule(units);
    }

    m_pendingKind = PendingActionKind::Remove;
    m_pendingShares.clear();
    m_pendingRemovedShares = {entry->share};
    setBusy(true);
    m_broker.executeAsync(tx);
}

void SharesModule::callSystemdUnitAction(const QString& unitName, const QString& method, const QString& displayName,
                                         bool interactive, bool emitBanner) {
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected()) {
        if (emitBanner) {
            Q_EMIT statusBannerRequested(i18n("Cannot connect to system D-Bus to control systemd."), true);
        }
        return;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.systemd1"),
                                                      QStringLiteral("/org/freedesktop/systemd1"),
                                                      QStringLiteral("org.freedesktop.systemd1.Manager"), method);
    msg.setInteractiveAuthorizationAllowed(interactive);
    msg << unitName << QStringLiteral("replace");

    const bool isStop = (method == QLatin1StringView("StopUnit"));
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, isStop, displayName, emitBanner] {
        const QDBusMessage reply = watcher->reply();
        watcher->deleteLater();
        if (emitBanner) {
            if (reply.type() == QDBusMessage::ErrorMessage) {
                const QString err = reply.errorMessage();
                if (reply.errorName().contains(QLatin1StringView("AccessDenied")) ||
                    reply.errorName().contains(QLatin1StringView("InteractiveAuthorization"))) {
                    Q_EMIT statusBannerRequested(i18n("Authorization cancelled or denied for %1.", displayName), false);
                } else {
                    Q_EMIT statusBannerRequested(
                        i18n("Could not %1 %2: %3", isStop ? i18n("unmount") : i18n("mount"), displayName, err), true);
                }
            } else {
                Q_EMIT statusBannerRequested(
                    isStop ? i18n("Unmounted %1.", displayName) : i18n("Mounting %1…", displayName), false);
            }
        }
        refresh();
    });
}

void SharesModule::toggleMount(const QString& shareId, bool currentlyMounted, bool ignoreNetworkPolicy) {
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr || !entry->managed) {
        return;
    }

    if (!currentlyMounted) {
        if (!entry->networkAllowed && !ignoreNetworkPolicy) {
            Q_EMIT statusBannerRequested(
                i18n("Paused: %1 only mounts on %2 (currently on %3).", entry->share.displayName,
                     m_networkWatcher.formatAllowedNames(entry->share.allowedNetworks), activeNetworkSummary()),
                false);
            return;
        }
        const bool looksOffline =
            (entry->status == ShareStatus::Unreachable) || (entry->reachable.has_value() && !*entry->reachable);
        if (!entry->share.wolMac.isEmpty() && looksOffline) {
            wakeShare(shareId, true);
            return;
        }
    }

    const QString method = currentlyMounted ? QStringLiteral("StopUnit") : QStringLiteral("StartUnit");
    callSystemdUnitAction(entry->share.mountUnitName(), method, entry->share.displayName, true, true);
}

void SharesModule::mountAll() {
    for (const ShareEntry& entry : m_allEntries) {
        if (entry.managed && entry.networkAllowed && entry.status != ShareStatus::Mounted &&
            entry.status != ShareStatus::Connecting) {
            toggleMount(entry.share.id, false);
        }
    }
}

void SharesModule::wakeShare(const QString& shareId, bool mountAfterWake) {
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr || !entry->managed) {
        return;
    }
    if (entry->share.wolMac.isEmpty()) {
        Q_EMIT statusBannerRequested(
            i18n("No Wake-on-LAN MAC address configured for %1. Add it under Options.", entry->share.displayName),
            true);
        return;
    }

    if (mountAfterWake) {
        m_pendingMountAfterWake.insert(shareId);
        Q_EMIT statusBannerRequested(i18n("Sending Wake-on-LAN to %1 (%2) and waiting up to %3s to mount…",
                                          entry->share.server, entry->share.wolMac, entry->share.wolWaitSec),
                                     false);
        m_wol.wakeAndWaitAsync(shareId, entry->share.server, entry->share.wolMac, entry->share.wolWaitSec);
    } else {
        const WolSendResult res = WakeOnLan::sendMagicPacket(entry->share.wolMac);
        if (res.ok) {
            Q_EMIT statusBannerRequested(
                i18n("Sent Wake-on-LAN magic packet to %1 (%2).", entry->share.server, res.normalizedMac), false);
        } else {
            Q_EMIT statusBannerRequested(res.errorMessage, true);
        }
    }
}

void SharesModule::onWakeFinished(const QString& shareId, bool online, const QString& message) {
    const bool shouldMount = m_pendingMountAfterWake.remove(shareId);
    if (!online) {
        Q_EMIT statusBannerRequested(message, true);
        refresh();
        return;
    }
    if (shouldMount) {
        if (const ShareEntry* entry = findEntryById(shareId)) {
            Q_EMIT statusBannerRequested(
                i18n("%1 is awake — mounting %2…", entry->share.server, entry->share.displayName), false);
            callSystemdUnitAction(entry->share.mountUnitName(), QStringLiteral("StartUnit"), entry->share.displayName,
                                  true, true);
            return;
        }
    }
    Q_EMIT statusBannerRequested(message, false);
    refresh();
}

void SharesModule::refreshNetworks() {
    m_networkWatcher.refresh();
}

QVariantMap SharesModule::exportManagedSharesToFile(const QString& filePathOrUrl) const {
    const QString path = normalizeLocalFilePath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file path selected.")}};
    }

    QVector<Share> managed;
    for (const ShareEntry& entry : m_allEntries) {
        if (entry.managed) {
            managed.push_back(entry.share);
        }
    }
    if (managed.isEmpty()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("There are no managed shares to export.")}};
    }

    QString err;
    if (!ShareProfileIO::writeExportFile(path, managed, &err)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("count"), static_cast<int>(managed.size())},
        {QStringLiteral("path"), path},
    };
}

QVariantMap SharesModule::previewImportProfile(const QString& filePathOrUrl) const {
    const QString path = normalizeLocalFilePath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No profile file selected.")}};
    }

    const ShareImportParseResult parsed = ShareProfileIO::readImportFile(path, currentUid(), currentGid());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    QVariantList items;
    for (const Share& s : parsed.shares) {
        const bool alreadyAdded = isShareAlreadyAdded(s.server, s.shareName);
        const QString mpWarn = checkMountPointWarning(s.mountPoint);
        items.append(QVariantMap{
            {QStringLiteral("selected"), !alreadyAdded},
            {QStringLiteral("alreadyAdded"), alreadyAdded},
            {QStringLiteral("warning"), mpWarn},
            {QStringLiteral("id"), s.id},
            {QStringLiteral("displayName"), s.displayName},
            {QStringLiteral("server"), s.server},
            {QStringLiteral("shareName"), s.shareName},
            {QStringLiteral("uncPath"), s.uncPath()},
            {QStringLiteral("mountPoint"), s.mountPoint},
            {QStringLiteral("authKind"),
             s.auth.kind == ShareAuth::Kind::Password ? QStringLiteral("password") : QStringLiteral("guest")},
            {QStringLiteral("username"), s.auth.username},
            {QStringLiteral("domain"), s.auth.domain},
            {QStringLiteral("encryptCredentials"), s.auth.encryptCredentials && systemdCredsAvailable()},
            {QStringLiteral("password"), QString()},
            {QStringLiteral("mode"), Share::modeToString(s.mode)},
            {QStringLiteral("modeLabel"), Share::modeDisplayLabel(s.mode)},
            {QStringLiteral("idleTimeoutSec"), s.idleTimeoutSec.value_or(0)},
            {QStringLiteral("vers"), s.options.vers},
            {QStringLiteral("seal"), s.options.seal},
            {QStringLiteral("cache"), s.options.cache},
            {QStringLiteral("readOnly"), s.options.readOnly},
            {QStringLiteral("nobrl"), s.options.nobrl},
            {QStringLiteral("noserverino"), s.options.noserverino},
            {QStringLiteral("mfsymlinks"), s.options.mfsymlinks},
            {QStringLiteral("fileMode"), s.options.fileMode},
            {QStringLiteral("dirMode"), s.options.dirMode},
            {QStringLiteral("uid"), s.options.uid},
            {QStringLiteral("gid"), s.options.gid},
            {QStringLiteral("mountTimeoutSec"), s.options.mountTimeoutSec},
            {QStringLiteral("extraOptions"), s.options.extra.join(QLatin1Char(','))},
            {QStringLiteral("addToPlaces"), s.addToPlaces},
            {QStringLiteral("wolMac"), s.wolMac},
            {QStringLiteral("wolWaitSec"), s.wolWaitSec},
            {QStringLiteral("allowedNetworks"), s.allowedNetworks},
        });
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), path},
        {QStringLiteral("items"), items},
    };
}

void SharesModule::applyImportedShares(const QVariantList& importItems) {
    if (m_busy || importItems.isEmpty()) {
        return;
    }

    Transaction tx(i18np("Import 1 network share profile", "Import %1 network share profiles", importItems.size()));
    QVector<Share> imported;

    for (const QVariant& itemVar : importItems) {
        const QVariantMap map = itemVar.toMap();
        Share share = shareFromVariantMap(map);
        const ShareValidationResult v = UnitGenerator::validateShare(share);
        if (!v.valid) {
            Q_EMIT statusBannerRequested(v.errors.join(QStringLiteral("\n")), true);
            return;
        }
        if (share.auth.kind == ShareAuth::Kind::Password) {
            const QString pass = map.value(QStringLiteral("password")).toString();
            if (pass.isEmpty()) {
                Q_EMIT statusBannerRequested(
                    i18n("Enter a password for \"%1\" (%2) before importing.", share.displayName, share.auth.username),
                    true);
                return;
            }
            share.auth.credentialFile = share.auth.encryptCredentials
                                            ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(share.id)
                                            : QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(share.id);
            tx.addWriteCredentials(share.id, share.auth.username, pass, share.auth.domain,
                                   share.auth.encryptCredentials);
        } else {
            share.auth.credentialFile.clear();
        }

        const QJsonObject shareJson = share.toJson();
        tx.addEnsureMountDir(share.mountPoint, share.options.uid, share.options.gid);
        tx.addWriteShareMeta(share.id, shareJson);
        tx.addWriteShareUnits(shareJson);
        imported.push_back(share);
    }

    tx.addDaemonReload();
    for (const Share& s : imported) {
        if (s.mode == MountMode::Automount) {
            tx.addEnableUnit(s.automountUnitName());
            if (m_networkWatcher.isShareAllowedNow(s.allowedNetworks)) {
                tx.addStartUnit(s.automountUnitName());
            }
        } else if (s.mode == MountMode::Boot) {
            tx.addEnableUnit(s.mountUnitName());
            if (m_networkWatcher.isShareAllowedNow(s.allowedNetworks)) {
                tx.addStartUnit(s.mountUnitName());
            }
        }
    }

    if (m_passwordlessEnabled) {
        QStringList units = allManagedUnitNames();
        for (const Share& s : imported) {
            units.append(s.mountUnitName());
            if (s.mode == MountMode::Automount) {
                units.append(s.automountUnitName());
            }
        }
        units.removeDuplicates();
        units.sort();
        tx.addWritePolkitRule(units);
    }

    m_pendingKind = PendingActionKind::AddOrEdit;
    m_pendingShares = imported;
    m_pendingRemovedShares.clear();
    setBusy(true);
    m_broker.executeAsync(tx);
}

QVariantList SharesModule::managedSummaryList() const {
    QVariantList out;
    for (const ShareEntry& entry : m_allEntries) {
        if (!entry.managed) {
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("shareId"), entry.share.id},
            {QStringLiteral("displayName"), entry.share.displayName},
            {QStringLiteral("mountPoint"), entry.share.mountPoint},
            {QStringLiteral("status"), Share::statusToString(entry.status)},
            {QStringLiteral("statusLabel"), Share::statusDisplayLabel(entry.status)},
            {QStringLiteral("isMounted"), entry.status == ShareStatus::Mounted},
            {QStringLiteral("isProblem"),
             entry.status == ShareStatus::Failed || entry.status == ShareStatus::Unreachable},
        });
    }
    return out;
}

QVariantMap SharesModule::shareDetails(const QString& shareId) const {
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr) {
        return {};
    }
    const Share& s = entry->share;

    QString reachableLabel = i18n("Not tested");
    if (entry->status == ShareStatus::Mounted) {
        reachableLabel = i18n("Yes · mounted");
    } else if (entry->reachable.has_value()) {
        reachableLabel = *entry->reachable ? i18n("Yes · port 445 open") : i18n("No · port 445 unreachable");
    }

    QString usageText;
    if (entry->hasUsage) {
        usageText = i18n("%1 of %2 used", MountMonitor::formatByteSize(entry->bytesUsed),
                         MountMonitor::formatByteSize(entry->bytesTotal));
    }

    QString credStorageLabel = i18n("Root-only file (0600)");
    if (s.auth.kind == ShareAuth::Kind::Guest) {
        credStorageLabel = i18n("Guest (no credentials)");
    } else if (s.auth.encryptCredentials) {
        credStorageLabel = i18n("Encrypted (AES-256-GCM)");
    }

    return {
        {QStringLiteral("id"), s.id},
        {QStringLiteral("protocol"), Share::protocolToString(s.protocol)},
        {QStringLiteral("displayName"), s.displayName},
        {QStringLiteral("server"), s.server},
        {QStringLiteral("resolvedAddress"), entry->resolvedAddress},
        {QStringLiteral("shareName"), s.shareName},
        {QStringLiteral("uncPath"), s.uncPath()},
        {QStringLiteral("mountPoint"), s.mountPoint},
        {QStringLiteral("status"), Share::statusToString(entry->status)},
        {QStringLiteral("statusLabel"), Share::statusDisplayLabel(entry->status)},
        {QStringLiteral("isMounted"), entry->status == ShareStatus::Mounted},
        {QStringLiteral("isProblem"),
         entry->status == ShareStatus::Failed || entry->status == ShareStatus::Unreachable},
        {QStringLiteral("reachable"), entry->reachable.has_value() ? QVariant(*entry->reachable) : QVariant()},
        {QStringLiteral("reachableLabel"), reachableLabel},
        {QStringLiteral("modeLabel"), Share::modeDisplayLabel(s.mode)},
        {QStringLiteral("authKind"),
         s.auth.kind == ShareAuth::Kind::Password ? QStringLiteral("password") : QStringLiteral("guest")},
        {QStringLiteral("encryptCredentials"), s.auth.encryptCredentials},
        {QStringLiteral("credentialStorageLabel"), credStorageLabel},
        {QStringLiteral("username"), s.auth.username},
        {QStringLiteral("domain"), s.auth.domain},
        {QStringLiteral("vers"), s.options.vers == QLatin1StringView("auto") ? i18n("Auto") : s.options.vers},
        {QStringLiteral("negotiatedDialect"), entry->negotiatedDialect},
        {QStringLiteral("mountUnitName"), s.mountUnitName()},
        {QStringLiteral("automountUnitName"), s.automountUnitName()},
        {QStringLiteral("mountOptions"), s.toMountOptionsString(true)},
        {QStringLiteral("fstabLine"), s.toFstabLine()},
        {QStringLiteral("usageText"), usageText},
        {QStringLiteral("lastSuccessLabel"),
         entry->lastSuccess.isValid() ? entry->lastSuccess.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : i18n("—")},
        {QStringLiteral("lastAttemptLabel"),
         entry->lastAttempt.isValid() ? entry->lastAttempt.toString(QStringLiteral("yyyy-MM-dd HH:mm")) : i18n("—")},
        {QStringLiteral("wolMac"), s.wolMac},
        {QStringLiteral("wolWaitSec"), s.wolWaitSec},
        {QStringLiteral("allowedNetworks"), s.allowedNetworks},
        {QStringLiteral("allowedNetworksLabel"), m_networkWatcher.formatAllowedNames(s.allowedNetworks)},
        {QStringLiteral("networkAllowed"), entry->networkAllowed},
    };
}

QString SharesModule::loadShareLogs(const QString& shareId) const {
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr) {
        return {};
    }
    const QString autoUnit = (entry->share.mode == MountMode::Automount) ? entry->share.automountUnitName() : QString();
    return JournalReader::readShareLogs(entry->share.mountUnitName(), autoUnit, entry->share.server);
}

QVariantMap SharesModule::diagnoseShare(const QString& shareId, const QString& logs) const {
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr) {
        return {};
    }
    const QString combined = logs.isEmpty() ? entry->rawError : logs;
    return ErrorDecoder::decode(combined, entry->share, entry->reachable).toVariantMap();
}

void SharesModule::updateSharePassword(const QString& shareId, const QString& newPassword) {
    if (m_busy || newPassword.isEmpty()) {
        return;
    }
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr || !entry->managed) {
        return;
    }
    const Share& s = entry->share;
    Transaction tx(i18n("Update password for %1", s.displayName));
    tx.addWriteCredentials(s.id, s.auth.username, newPassword, s.auth.domain, s.auth.encryptCredentials);
    tx.addStartUnit(s.mountUnitName());

    m_pendingKind = PendingActionKind::AddOrEdit;
    m_pendingShares = {s};
    m_pendingRemovedShares.clear();
    setBusy(true);
    m_broker.executeAsync(tx);
}

void SharesModule::applyQuickFix(const QString& shareId, const QString& actionId) {
    if (m_busy) {
        return;
    }
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr || !entry->managed) {
        return;
    }

    Share updated = entry->share;
    bool updateCreds = false;
    QString desc;

    if (actionId == QLatin1StringView("try_guest")) {
        updated.auth.kind = ShareAuth::Kind::Guest;
        updated.auth.username.clear();
        updated.auth.domain.clear();
        updated.auth.credentialFile.clear();
        updateCreds = true;
        desc = i18n("Switch %1 to guest sign-in", updated.displayName);
    } else if (actionId == QLatin1StringView("try_smb30")) {
        updated.options.vers = QStringLiteral("3.0");
        desc = i18n("Set %1 to SMB 3.0", updated.displayName);
    } else if (actionId == QLatin1StringView("try_smb21")) {
        updated.options.vers = QStringLiteral("2.1");
        desc = i18n("Set %1 to SMB 2.1", updated.displayName);
    } else if (actionId == QLatin1StringView("disable_seal")) {
        updated.options.seal = false;
        desc = i18n("Disable SMB encryption on %1", updated.displayName);
    } else if (actionId == QLatin1StringView("reset_advanced")) {
        updated.options.vers = QStringLiteral("auto");
        updated.options.seal = false;
        updated.options.cache = QStringLiteral("strict");
        updated.options.nobrl = false;
        updated.options.noserverino = false;
        updated.options.mfsymlinks = false;
        updated.options.fileMode.clear();
        updated.options.dirMode.clear();
        updated.options.extra.clear();
        desc = i18n("Reset advanced mount options for %1", updated.displayName);
    } else {
        return;
    }

    Transaction tx =
        UnitGenerator::buildCreateOrUpdateTransaction({updated}, QString(), updateCreds, {entry->share}, desc);
    m_pendingKind = PendingActionKind::AddOrEdit;
    m_pendingShares = {updated};
    m_pendingRemovedShares = {entry->share};
    setBusy(true);
    m_broker.executeAsync(tx);
}

QVariantMap SharesModule::takeOverPreview(const QString& externalShareId) const {
    const ShareEntry* entry = findEntryById(externalShareId);
    if (entry == nullptr || entry->managed) {
        return {};
    }

    Share adopted = entry->share;
    adopted.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (entry->externalInlineCreds) {
        adopted.auth.kind = ShareAuth::Kind::Password;
        adopted.auth.encryptCredentials = systemdCredsAvailable();
        adopted.auth.credentialFile = adopted.auth.encryptCredentials
                                          ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(adopted.id)
                                          : QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(adopted.id);
    }

    const QString dateStr = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-dd"));
    const QString rawLine = entry->fstabRawLine.trimmed();
    const QString fstabDiff = QStringLiteral("- %1\n+ # moved to PlasmaQoL %2\n+ # %1").arg(rawLine, dateStr);

    QString unitsPreview = UnitGenerator::generateMountUnit(adopted);
    if (adopted.mode == MountMode::Automount) {
        unitsPreview += QStringLiteral("\n") + UnitGenerator::generateAutomountUnit(adopted);
    }

    return {
        {QStringLiteral("shareId"), externalShareId},
        {QStringLiteral("displayName"), adopted.displayName},
        {QStringLiteral("uncPath"), adopted.uncPath()},
        {QStringLiteral("mountPoint"), adopted.mountPoint},
        {QStringLiteral("fstabLineNumber"), entry->fstabLineNumber},
        {QStringLiteral("hasFstabLine"), entry->fstabLineNumber > 0},
        {QStringLiteral("hasInlineCreds"), entry->externalInlineCreds},
        {QStringLiteral("username"), adopted.auth.username},
        {QStringLiteral("fstabDiff"), fstabDiff},
        {QStringLiteral("unitsPreview"), unitsPreview},
    };
}

void SharesModule::takeOverExternalShare(const QString& externalShareId, const QString& newPassword) {
    if (m_busy) {
        return;
    }
    const ShareEntry* entry = findEntryById(externalShareId);
    if (entry == nullptr || entry->managed) {
        return;
    }

    Share adopted = entry->share;
    adopted.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    adopted.mountPoint = SettingsStore::normalizeMountBase(adopted.mountPoint);

    const bool writeNewCreds = !newPassword.isEmpty() && !adopted.auth.username.isEmpty();
    if (writeNewCreds) {
        adopted.auth.kind = ShareAuth::Kind::Password;
        adopted.auth.encryptCredentials = systemdCredsAvailable();
        adopted.auth.credentialFile = adopted.auth.encryptCredentials
                                          ? QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(adopted.id)
                                          : QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(adopted.id);
    } else if (entry->externalInlineCreds && adopted.auth.credentialFile.isEmpty()) {
        Q_EMIT applyFinished(false, i18n("Enter the password to migrate inline /etc/fstab credentials into a protected "
                                         "root-only credentials file."));
        return;
    }

    Transaction tx(i18n("Take over /etc/fstab share %1", adopted.displayName));

    // Unmount existing live CIFS mount (if active) before installing managed units.
    if (entry->inMountInfo) {
        tx.addUnmountIfMounted(entry->share.mountPoint);
    }
    if (entry->fstabLineNumber > 0) {
        tx.addCommentFstabLine(entry->fstabLineNumber, entry->fstabRawLine,
                               QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-dd")));
    }
    if (writeNewCreds) {
        tx.addWriteCredentials(adopted.id, adopted.auth.username, newPassword, adopted.auth.domain,
                               adopted.auth.encryptCredentials);
    }

    const QJsonObject adoptedJson = adopted.toJson();
    tx.addEnsureMountDir(adopted.mountPoint, adopted.options.uid, adopted.options.gid);
    tx.addWriteShareMeta(adopted.id, adoptedJson);
    tx.addWriteShareUnits(adoptedJson);
    tx.addDaemonReload();

    if (adopted.mode == MountMode::Automount) {
        tx.addEnableUnit(adopted.automountUnitName());
        tx.addStartUnit(adopted.automountUnitName());
    } else if (adopted.mode == MountMode::Boot) {
        tx.addEnableUnit(adopted.mountUnitName());
        tx.addStartUnit(adopted.mountUnitName());
    }

    if (m_passwordlessEnabled) {
        QStringList units = allManagedUnitNames();
        units.append(adopted.mountUnitName());
        if (adopted.mode == MountMode::Automount) {
            units.append(adopted.automountUnitName());
        }
        units.removeDuplicates();
        units.sort();
        tx.addWritePolkitRule(units);
    }

    m_pendingKind = PendingActionKind::AddOrEdit;
    m_pendingShares = {adopted};
    m_pendingRemovedShares.clear();
    setBusy(true);
    m_broker.executeAsync(tx);
}

QVariantList SharesModule::listBackups() const {
    QVariantList out;
    const QDir backupsDir(QStringLiteral("/etc/plasmaqol/backups"));
    if (!backupsDir.exists()) {
        return out;
    }

    const QStringList dirs = backupsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QString& dirName : dirs) {
        QFile f(backupsDir.filePath(dirName + QStringLiteral("/manifest.json")));
        if (!f.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) {
            continue;
        }
        const QJsonObject obj = doc.object();
        const QJsonArray files = obj.value(QStringLiteral("files")).toArray();
        const QString tsUtc = obj.value(QStringLiteral("timestampUtc")).toString();
        const QDateTime parsedTs = QDateTime::fromString(tsUtc, Qt::ISODate);
        const QString displayTime =
            parsedTs.isValid() ? parsedTs.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")) : dirName;
        out.append(QVariantMap{
            {QStringLiteral("id"), obj.value(QStringLiteral("id")).toString(dirName)},
            {QStringLiteral("timestampUtc"), tsUtc},
            {QStringLiteral("displayTime"), displayTime},
            {QStringLiteral("description"),
             obj.value(QStringLiteral("description")).toString(i18n("System configuration change"))},
            {QStringLiteral("fileCount"), static_cast<int>(files.size())},
        });
    }
    return out;
}

void SharesModule::restoreBackup(const QString& backupId) {
    if (m_busy || backupId.trimmed().isEmpty()) {
        return;
    }
    Transaction tx(i18n("Restore backup %1", backupId));
    tx.addRestoreBackup(backupId);
    tx.addDaemonReload();

    m_pendingKind = PendingActionKind::RestoreBackup;
    m_pendingShares.clear();
    m_pendingRemovedShares.clear();
    setBusy(true);
    m_broker.executeAsync(tx);
}

void SharesModule::setPasswordlessMountEnabled(bool enabled) {
    if (m_busy || enabled == m_passwordlessEnabled) {
        return;
    }

    Transaction tx(enabled ? i18n("Enable passwordless mount/unmount for managed shares")
                           : i18n("Disable passwordless mount/unmount"));
    if (enabled) {
        tx.addWritePolkitRule(allManagedUnitNames());
    } else {
        tx.addRemovePolkitRule();
    }

    m_pendingKind = PendingActionKind::PolkitToggle;
    m_pendingShares.clear();
    m_pendingRemovedShares.clear();
    setBusy(true);
    m_broker.executeAsync(tx);
}

QString SharesModule::previewPolkitRule() const {
    const QStringList units = allManagedUnitNames();
    QStringList quoted;
    for (const QString& u : units) {
        quoted.append(QStringLiteral("        \"%1\"").arg(u));
    }
    return QStringLiteral("// /etc/polkit-1/rules.d/50-plasmaqol.rules\n"
                          "polkit.addRule(function(action, subject) {\n"
                          "    if (action.id !== \"org.freedesktop.systemd1.manage-units\") return;\n"
                          "    if (!subject.local || !subject.active || !subject.isInGroup(\"wheel\")) return;\n"
                          "    var verb = action.lookup(\"verb\");\n"
                          "    if (verb !== \"start\" && verb !== \"stop\" && verb !== \"restart\") return;\n"
                          "    var allowedUnits = [\n%1\n    ];\n"
                          "    if (allowedUnits.indexOf(action.lookup(\"unit\")) !== -1) return polkit.Result.YES;\n"
                          "});")
        .arg(quoted.join(QStringLiteral(",\n")));
}

QVariantMap SharesModule::shareForEdit(const QString& shareId) const {
    const ShareEntry* entry = findEntryById(shareId);
    if (entry == nullptr) {
        return {};
    }
    const Share& s = entry->share;
    return {
        {QStringLiteral("id"), s.id},
        {QStringLiteral("protocol"), Share::protocolToString(s.protocol)},
        {QStringLiteral("displayName"), s.displayName},
        {QStringLiteral("server"), s.server},
        {QStringLiteral("shareName"), s.shareName},
        {QStringLiteral("mountPoint"), s.mountPoint},
        {QStringLiteral("authKind"),
         s.auth.kind == ShareAuth::Kind::Password ? QStringLiteral("password") : QStringLiteral("guest")},
        {QStringLiteral("encryptCredentials"), s.auth.encryptCredentials},
        {QStringLiteral("username"), s.auth.username},
        {QStringLiteral("domain"), s.auth.domain},
        {QStringLiteral("mode"), Share::modeToString(s.mode)},
        {QStringLiteral("idleTimeoutSec"), s.idleTimeoutSec.value_or(0)},
        {QStringLiteral("vers"), s.options.vers},
        {QStringLiteral("seal"), s.options.seal},
        {QStringLiteral("cache"), s.options.cache},
        {QStringLiteral("readOnly"), s.options.readOnly},
        {QStringLiteral("nobrl"), s.options.nobrl},
        {QStringLiteral("noserverino"), s.options.noserverino},
        {QStringLiteral("mfsymlinks"), s.options.mfsymlinks},
        {QStringLiteral("fileMode"), s.options.fileMode},
        {QStringLiteral("dirMode"), s.options.dirMode},
        {QStringLiteral("uid"), s.options.uid},
        {QStringLiteral("gid"), s.options.gid},
        {QStringLiteral("mountTimeoutSec"), s.options.mountTimeoutSec},
        {QStringLiteral("extraOptions"), s.options.extra.join(QLatin1Char(','))},
        {QStringLiteral("addToPlaces"), s.addToPlaces},
        {QStringLiteral("wolMac"), s.wolMac},
        {QStringLiteral("wolWaitSec"), s.wolWaitSec},
        {QStringLiteral("allowedNetworks"), s.allowedNetworks},
    };
}

bool SharesModule::isShareAlreadyAdded(const QString& server, const QString& shareName) const {
    return std::ranges::any_of(m_allEntries, [&](const ShareEntry& entry) {
        return entry.managed && entry.share.server.compare(server, Qt::CaseInsensitive) == 0 &&
               entry.share.shareName.compare(shareName, Qt::CaseInsensitive) == 0;
    });
}

QString SharesModule::existingShareLabel(const QString& server, const QString& shareName) const {
    for (const ShareEntry& entry : m_allEntries) {
        if (entry.managed && entry.share.server.compare(server, Qt::CaseInsensitive) == 0 &&
            entry.share.shareName.compare(shareName, Qt::CaseInsensitive) == 0) {
            return i18n("Already added as \"%1\" → %2", entry.share.displayName, entry.share.mountPoint);
        }
    }
    return {};
}

void SharesModule::onBrokerFinished(const BrokerResult& result) {
    const PendingActionKind kind = m_pendingKind;
    const QVector<Share> addedShares = m_pendingShares;
    const QVector<Share> removedShares = m_pendingRemovedShares;
    m_pendingKind = PendingActionKind::None;
    m_pendingShares.clear();
    m_pendingRemovedShares.clear();
    setBusy(false);

    if (result.ok) {
        if (kind == PendingActionKind::AddOrEdit) {
            for (const Share& oldShare : removedShares) {
                m_places.removePlace(oldShare.mountPoint);
            }
            for (const Share& s : addedShares) {
                if (s.addToPlaces) {
                    m_places.addPlace(s.displayName, s.mountPoint);
                } else {
                    m_places.removePlace(s.mountPoint);
                }
            }
            Q_EMIT statusBannerRequested(i18n("Applied changes successfully."), false);
        } else if (kind == PendingActionKind::Remove) {
            for (const Share& oldShare : removedShares) {
                m_places.removePlace(oldShare.mountPoint);
            }
            Q_EMIT statusBannerRequested(i18n("Removed share cleanly."), false);
        } else if (kind == PendingActionKind::PolkitToggle) {
            Q_EMIT statusBannerRequested(i18n("Updated passwordless mount policy."), false);
        } else if (kind == PendingActionKind::RestoreBackup) {
            Q_EMIT statusBannerRequested(i18n("Backup restored cleanly."), false);
        }
        Q_EMIT backupsChanged();
        refresh();
    } else if (!result.cancelled) {
        Q_EMIT statusBannerRequested(result.errorMessage, true);
    } else {
        Q_EMIT statusBannerRequested(result.errorMessage, false);
    }

    if (kind == PendingActionKind::AddOrEdit) {
        Q_EMIT applyFinished(result.ok, result.errorMessage);
    }
}

const ShareEntry* SharesModule::findEntryById(const QString& shareId) const {
    if (shareId.isEmpty()) {
        return nullptr;
    }
    for (const ShareEntry& entry : m_allEntries) {
        if (entry.share.id == shareId) {
            return &entry;
        }
    }
    return nullptr;
}

QStringList SharesModule::allManagedUnitNames() const {
    QStringList units;
    for (const ShareEntry& entry : m_allEntries) {
        if (!entry.managed) {
            continue;
        }
        units.append(entry.share.mountUnitName());
        if (entry.share.mode == MountMode::Automount) {
            units.append(entry.share.automountUnitName());
        }
    }
    units.removeDuplicates();
    units.sort();
    return units;
}

void SharesModule::onEntriesUpdated(const QVector<ShareEntry>& entries) {
    m_allEntries = entries;
    m_lastChecked = QDateTime::currentDateTime();

    int managed = 0;
    int external = 0;
    int mounted = 0;
    int problems = 0;

    for (ShareEntry& entry : m_allEntries) {
        if (entry.managed) {
            ++managed;
            if (!entry.share.allowedNetworks.isEmpty()) {
                const bool allowed = m_networkWatcher.isShareAllowedNow(entry.share.allowedNetworks);
                const QString allowedLabel = m_networkWatcher.formatAllowedNames(entry.share.allowedNetworks);
                entry.networkAllowed = allowed;
                if (allowed) {
                    entry.networkStatusNote = i18n("Allowed on %1", allowedLabel);
                } else {
                    entry.networkStatusNote = i18n("Waiting for %1", allowedLabel);
                    if (entry.status != ShareStatus::Mounted) {
                        entry.status = ShareStatus::Paused;
                        entry.statusDetail = entry.networkStatusNote;
                    }
                }
            }
            if (entry.status == ShareStatus::Failed && m_monitor.config().useSystemdDbus) {
                if (const auto cachedIt = m_decodedErrorCache.constFind(entry.share.id);
                    cachedIt != m_decodedErrorCache.cend() && !cachedIt.value().isEmpty()) {
                    entry.errorSummary = cachedIt.value();
                } else if (!m_pendingLogDecodes.contains(entry.share.id)) {
                    m_pendingLogDecodes.insert(entry.share.id);
                    const Share shareCopy = entry.share;
                    const std::optional<bool> reachableCopy = entry.reachable;
                    JournalReader::readShareLogsAsync(
                        shareCopy.mountUnitName(),
                        shareCopy.mode == MountMode::Automount ? shareCopy.automountUnitName() : QString(),
                        shareCopy.server, 40, this, [this, shareCopy, reachableCopy](const QString& logs) {
                            m_pendingLogDecodes.remove(shareCopy.id);
                            const DecodedError decoded = ErrorDecoder::decode(logs, shareCopy, reachableCopy);
                            if (decoded.recognized && !decoded.title.isEmpty()) {
                                m_decodedErrorCache.insert(shareCopy.id, decoded.title);
                                for (ShareEntry& e : m_allEntries) {
                                    if (e.share.id == shareCopy.id) {
                                        e.errorSummary = decoded.title;
                                        break;
                                    }
                                }
                                rebuildFilteredModels();
                            }
                        });
                }
            } else {
                m_decodedErrorCache.remove(entry.share.id);
            }
            if (m_initialStatusRecorded && m_lastKnownStatus.contains(entry.share.id)) {
                const ShareStatus prev = m_lastKnownStatus.value(entry.share.id);
                const bool wasProblem = (prev == ShareStatus::Failed || prev == ShareStatus::Unreachable);
                const bool nowProblem =
                    (entry.status == ShareStatus::Failed || entry.status == ShareStatus::Unreachable);
                if (prev == ShareStatus::Mounted && nowProblem) {
                    m_notifier.notifyShareDropped(entry.share.id, entry.share.displayName, entry.errorSummary);
                } else if (!wasProblem && nowProblem) {
                    m_notifier.notifyMountFailed(entry.share.id, entry.share.displayName, entry.errorSummary);
                } else if (wasProblem && entry.status == ShareStatus::Mounted) {
                    m_notifier.notifyShareRecovered(entry.share.id, entry.share.displayName);
                }
            }
            m_lastKnownStatus.insert(entry.share.id, entry.status);
        } else {
            ++external;
        }
        if (entry.status == ShareStatus::Mounted) {
            ++mounted;
        } else if (entry.status == ShareStatus::Failed || entry.status == ShareStatus::Unreachable) {
            ++problems;
        }
    }
    m_initialStatusRecorded = true;

    m_managedCount = managed;
    m_externalCount = external;
    m_mountedCount = mounted;
    m_problemCount = problems;

    rebuildFilteredModels();
    syncRegistryBadge();

    Q_EMIT countsChanged();
    Q_EMIT lastCheckedChanged();
}

void SharesModule::onNetworksChanged() {
    Q_EMIT networksChanged();

    if (m_passwordlessEnabled) {
        for (const ShareEntry& entry : m_allEntries) {
            if (!entry.managed || entry.share.allowedNetworks.isEmpty()) {
                continue;
            }
            const bool allowed = m_networkWatcher.isShareAllowedNow(entry.share.allowedNetworks);
            if (!allowed && (entry.status == ShareStatus::Mounted || entry.status == ShareStatus::Ready)) {
                m_pausedByNetworkRule.insert(entry.share.id);
                if (entry.share.mode == MountMode::Automount) {
                    callSystemdUnitAction(entry.share.automountUnitName(), QStringLiteral("StopUnit"),
                                          entry.share.displayName, false, false);
                }
                callSystemdUnitAction(entry.share.mountUnitName(), QStringLiteral("StopUnit"), entry.share.displayName,
                                      false, false);
            } else if (allowed && m_pausedByNetworkRule.remove(entry.share.id)) {
                if (entry.share.mode == MountMode::Automount) {
                    callSystemdUnitAction(entry.share.automountUnitName(), QStringLiteral("StartUnit"),
                                          entry.share.displayName, false, false);
                } else if (entry.share.mode == MountMode::Boot) {
                    callSystemdUnitAction(entry.share.mountUnitName(), QStringLiteral("StartUnit"),
                                          entry.share.displayName, false, false);
                }
            }
        }
    }

    refresh();
}

void SharesModule::onFilterChanged() {
    rebuildFilteredModels();
}

void SharesModule::rebuildFilteredModels() {
    const QString filter = (m_settings != nullptr) ? m_settings->activeFilter() : QStringLiteral("all");
    m_managedModel.setEntries(m_allEntries, filter);
    m_externalModel.setEntries(m_allEntries, filter);

    if (!m_selectedShareId.isEmpty() && m_managedModel.entryById(m_selectedShareId) == nullptr &&
        m_externalModel.entryById(m_selectedShareId) == nullptr) {
        setSelectedShareId(QString());
    }
}

void SharesModule::syncRegistryBadge() {
    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("shares"), totalCount());
    }
}

} // namespace PlasmaQoL
