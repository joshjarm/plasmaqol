// SPDX-License-Identifier: GPL-3.0-or-later

#include "SharesListModel.h"

#include <algorithm>

#include <KLocalizedString>

#include "MountMonitor.h"

namespace PlasmaQoL {

SharesListModel::SharesListModel(bool managedOnly, QObject* parent)
    : QAbstractListModel(parent), m_managedOnly(managedOnly) {}

int SharesListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_items.size());
}

int SharesListModel::count() const {
    return static_cast<int>(m_items.size());
}

QVariant SharesListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const ShareEntry& entry = m_items.at(index.row());
    switch (role) {
    case ShareIdRole:
        return entry.share.id;
    case DisplayNameRole:
        return entry.share.displayName;
    case ServerRole:
        return entry.share.server;
    case ShareNameRole:
        return entry.share.shareName;
    case UncPathRole:
        return entry.share.uncPath();
    case MountPointRole:
        return entry.share.mountPoint;
    case ManagedRole:
        return entry.managed;
    case StatusRole:
        return Share::statusToString(entry.status);
    case StatusLabelRole:
        return Share::statusDisplayLabel(entry.status);
    case IsMountedRole:
        return entry.status == ShareStatus::Mounted;
    case IsProblemRole:
        return entry.status == ShareStatus::Failed || entry.status == ShareStatus::Unreachable;
    case ModeRole:
        return Share::modeToString(entry.share.mode);
    case ModeLabelRole:
        if (!entry.managed) {
            if (entry.fstabLineNumber > 0) {
                return entry.externalAutomount ? QStringLiteral("fstab · x-systemd.automount")
                                               : QStringLiteral("fstab");
            }
            return i18n("Live mount");
        }
        return Share::modeDisplayLabel(entry.share.mode);
    case HasUsageRole:
        return entry.hasUsage;
    case UsageRatioRole:
        if (!entry.hasUsage || entry.bytesTotal == 0) {
            return 0.0;
        }
        return std::clamp(static_cast<double>(entry.bytesUsed) / static_cast<double>(entry.bytesTotal), 0.0, 1.0);
    case UsageTextRole:
        if (!entry.hasUsage) {
            return QString();
        }
        return i18n("%1 of %2 used", MountMonitor::formatByteSize(entry.bytesUsed),
                    MountMonitor::formatByteSize(entry.bytesTotal));
    case StatusDetailRole:
        return entry.statusDetail;
    case ErrorSummaryRole:
        return entry.errorSummary;
    case FstabLineNumberRole:
        return entry.fstabLineNumber;
    case ExternalSourceTagRole:
        if (entry.fstabLineNumber > 0) {
            return i18n("/etc/fstab line %1", entry.fstabLineNumber);
        }
        return i18n("mounted outside PlasmaQoL");
    case FstabLineRole:
        return !entry.fstabRawLine.isEmpty() ? entry.fstabRawLine.trimmed() : entry.share.toFstabLine();
    case MountUnitNameRole:
        return entry.share.mountUnitName();
    case AutomountUnitNameRole:
        return entry.share.automountUnitName();
    case NegotiatedDialectRole:
        return entry.negotiatedDialect;
    case ExternalInlineCredsRole:
        return entry.externalInlineCreds;
    case WolMacRole:
        return entry.share.wolMac;
    case HasWolRole:
        return !entry.share.wolMac.isEmpty();
    case AllowedNetworksRole:
        return entry.share.allowedNetworks;
    case NetworkAllowedRole:
        return entry.networkAllowed;
    case NetworkStatusNoteRole:
        return entry.networkStatusNote;
    case ReadOnlyRole:
        return entry.share.options.readOnly;
    default:
        return {};
    }
}

QHash<int, QByteArray> SharesListModel::roleNames() const {
    return {
        {ShareIdRole, QByteArrayLiteral("shareId")},
        {DisplayNameRole, QByteArrayLiteral("displayName")},
        {ServerRole, QByteArrayLiteral("server")},
        {ShareNameRole, QByteArrayLiteral("shareName")},
        {UncPathRole, QByteArrayLiteral("uncPath")},
        {MountPointRole, QByteArrayLiteral("mountPoint")},
        {ManagedRole, QByteArrayLiteral("managed")},
        {StatusRole, QByteArrayLiteral("status")},
        {StatusLabelRole, QByteArrayLiteral("statusLabel")},
        {IsMountedRole, QByteArrayLiteral("isMounted")},
        {IsProblemRole, QByteArrayLiteral("isProblem")},
        {ModeRole, QByteArrayLiteral("mode")},
        {ModeLabelRole, QByteArrayLiteral("modeLabel")},
        {HasUsageRole, QByteArrayLiteral("hasUsage")},
        {UsageRatioRole, QByteArrayLiteral("usageRatio")},
        {UsageTextRole, QByteArrayLiteral("usageText")},
        {StatusDetailRole, QByteArrayLiteral("statusDetail")},
        {ErrorSummaryRole, QByteArrayLiteral("errorSummary")},
        {FstabLineNumberRole, QByteArrayLiteral("fstabLineNumber")},
        {ExternalSourceTagRole, QByteArrayLiteral("externalSourceTag")},
        {FstabLineRole, QByteArrayLiteral("fstabLine")},
        {MountUnitNameRole, QByteArrayLiteral("mountUnitName")},
        {AutomountUnitNameRole, QByteArrayLiteral("automountUnitName")},
        {NegotiatedDialectRole, QByteArrayLiteral("negotiatedDialect")},
        {ExternalInlineCredsRole, QByteArrayLiteral("externalInlineCreds")},
        {WolMacRole, QByteArrayLiteral("wolMac")},
        {HasWolRole, QByteArrayLiteral("hasWol")},
        {AllowedNetworksRole, QByteArrayLiteral("allowedNetworks")},
        {NetworkAllowedRole, QByteArrayLiteral("networkAllowed")},
        {NetworkStatusNoteRole, QByteArrayLiteral("networkStatusNote")},
        {ReadOnlyRole, QByteArrayLiteral("readOnly")},
    };
}

bool SharesListModel::matchesFilter(const ShareEntry& entry, const QString& filter) {
    if (filter == QLatin1StringView("mounted")) {
        return entry.status == ShareStatus::Mounted;
    }
    if (filter == QLatin1StringView("problems")) {
        return entry.status == ShareStatus::Failed || entry.status == ShareStatus::Unreachable;
    }
    return true;
}

void SharesListModel::setEntries(const QVector<ShareEntry>& allEntries, const QString& filter) {
    QVector<ShareEntry> filtered;
    for (const ShareEntry& entry : allEntries) {
        if (entry.managed == m_managedOnly && matchesFilter(entry, filter)) {
            filtered.push_back(entry);
        }
    }

    const int oldCount = static_cast<int>(m_items.size());
    beginResetModel();
    m_items = std::move(filtered);
    endResetModel();

    if (oldCount != static_cast<int>(m_items.size())) {
        Q_EMIT countChanged();
    }
}

const ShareEntry* SharesListModel::entryById(const QString& shareId) const {
    for (const ShareEntry& entry : m_items) {
        if (entry.share.id == shareId) {
            return &entry;
        }
    }
    return nullptr;
}

QVariantMap SharesListModel::itemAt(int row) const {
    if (row < 0 || row >= m_items.size()) {
        return {};
    }
    const QModelIndex idx = index(row);
    QVariantMap map;
    const QHash<int, QByteArray> names = roleNames();
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        map.insert(QString::fromUtf8(it.value()), data(idx, it.key()));
    }
    return map;
}

} // namespace PlasmaQoL
