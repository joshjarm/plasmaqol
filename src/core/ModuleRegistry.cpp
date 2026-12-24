// SPDX-License-Identifier: GPL-3.0-or-later

#include "ModuleRegistry.h"

#include <algorithm>

#include <KLocalizedString>

namespace PlasmaQoL {

ModuleRegistry::ModuleRegistry(QObject* parent) : QAbstractListModel(parent) {}

int ModuleRegistry::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_modules.size());
}

QVariant ModuleRegistry::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_modules.size()) {
        return {};
    }

    const ModuleInfo& mod = m_modules.at(index.row());
    switch (role) {
    case IdRole:
        return mod.id;
    case NameRole:
        return mod.name;
    case SubtitleRole:
        return mod.subtitle;
    case DescriptionRole:
        return mod.description;
    case IconNameRole:
        return mod.iconName;
    case IsReadyRole:
        return mod.status == ModuleInfo::Status::Ready;
    case StatusLabelRole:
        return mod.status == ModuleInfo::Status::Ready ? i18n("Ready") : i18n("Soon");
    case BadgeCountRole:
        return mod.badgeCount;
    default:
        return {};
    }
}

QHash<int, QByteArray> ModuleRegistry::roleNames() const {
    return {
        {IdRole, QByteArrayLiteral("moduleId")},
        {NameRole, QByteArrayLiteral("name")},
        {SubtitleRole, QByteArrayLiteral("subtitle")},
        {DescriptionRole, QByteArrayLiteral("description")},
        {IconNameRole, QByteArrayLiteral("iconName")},
        {IsReadyRole, QByteArrayLiteral("isReady")},
        {StatusLabelRole, QByteArrayLiteral("statusLabel")},
        {BadgeCountRole, QByteArrayLiteral("badgeCount")},
    };
}

void ModuleRegistry::registerModule(const ModuleInfo& info) {
    const int existing = indexOf(info.id);
    if (existing >= 0) {
        m_modules[existing] = info;
        const QModelIndex idx = index(existing);
        Q_EMIT dataChanged(idx, idx);
        return;
    }

    const int row = static_cast<int>(m_modules.size());
    beginInsertRows(QModelIndex(), row, row);
    m_modules.push_back(info);
    endInsertRows();
}

void ModuleRegistry::registerDefaultModules() {
    registerModule(ModuleInfo{
        .id = QStringLiteral("shares"),
        .name = i18n("Network Shares"),
        .subtitle = i18n("SMB / Windows / NAS folders mounted on this PC"),
        .description = i18n("Add, mount, monitor, and troubleshoot permanent SMB/CIFS shares using systemd units."),
        .iconName = QStringLiteral("network-server-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("desktop-grid"),
        .name = i18n("Desktop Overview"),
        .subtitle = i18n("Design the screen that opens with Meta+W"),
        .description = i18n("Choose where the desktop bar goes, which windows the overview shows and how to find "
                            "one, and manage your virtual desktops."),
        .iconName = QStringLiteral("view-grid-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("alt-tab"),
        .name = i18n("Alt+Tab"),
        .subtitle = i18n("How the window switcher looks and what it shows"),
        .description = i18n("Pick or design a window switcher and choose which windows it lists."),
        .iconName = QStringLiteral("preferences-system-tabbox"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("quick-tiling"),
        .name = i18n("Quick Tiling & Snap Zones"),
        .subtitle = i18n("Create custom snap zones, layouts, and tiling hotkeys"),
        .description = i18n("Design custom Plasma 6 snap-zone layouts, adjust tile padding, and bind quick-tile "
                            "and snap-to-zone hotkeys."),
        .iconName = QStringLiteral("view-split-left-right"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("easy-resize"),
        .name = i18n("Easy Window Resize"),
        .subtitle = i18n("Custom window size presets bound to global hotkeys"),
        .description = i18n("Configure custom pixel or percentage window sizes and alignments and trigger each "
                            "one instantly with a global KWin 6 hotkey."),
        .iconName = QStringLiteral("transform-scale"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("start-menu"),
        .name = i18n("Start Menu"),
        .subtitle = i18n("Organize application launcher entries and categories"),
        .description = i18n("Rename, hide, and regroup Start Menu entries cleanly via per-user .desktop overrides."),
        .iconName = QStringLiteral("view-list-details-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("shortcuts"),
        .name = i18n("Shortcuts"),
        .subtitle = i18n("Search, inspect conflicts, and back up global shortcuts"),
        .description = i18n("Search across Plasma global shortcuts, spot conflicts at a glance, and export or import "
                            "your bindings."),
        .iconName = QStringLiteral("input-keyboard-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("title-bars"),
        .name = i18n("Title Bars"),
        .subtitle = i18n("Simple per-app title bar and decoration rules"),
        .description = i18n("Toggle title bars and window decoration behavior per application without navigating the "
                            "full Window Rules maze."),
        .iconName = QStringLiteral("window-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("terminal-keys"),
        .name = i18n("Terminal & Keys"),
        .subtitle = i18n("Konsole profiles and shell keybind helpers"),
        .description = i18n("Manage Konsole profiles and common shell keybinding quality-of-life tweaks."),
        .iconName = QStringLiteral("utilities-terminal-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("widgets"),
        .name = i18n("Widgets"),
        .subtitle = i18n("Companion Plasma widgets for PlasmaQoL modules"),
        .description = i18n("Install and configure optional Plasma panel and system tray widgets such as a quick "
                            "Network Shares popup."),
        .iconName = QStringLiteral("plasma-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("remote-desktop"),
        .name = i18n("Remote Desktop"),
        .subtitle = i18n("Which monitor people see when they connect to this PC"),
        .description = i18n("Choose the monitor that Plasma's RDP server shows, swap it while someone is connected, or "
                            "give every monitor its own connection."),
        .iconName = QStringLiteral("krfb-symbolic"),
        .status = ModuleInfo::Status::Ready,
        .badgeCount = 0,
    });
}

bool ModuleRegistry::setBadgeCount(const QString& moduleId, int count) {
    const int row = indexOf(moduleId);
    if (row < 0) {
        return false;
    }

    const int sanitized = std::max(0, count);
    if (m_modules[row].badgeCount == sanitized) {
        return true;
    }

    m_modules[row].badgeCount = sanitized;
    const QModelIndex idx = index(row);
    Q_EMIT dataChanged(idx, idx, {BadgeCountRole});
    return true;
}

QVariantMap ModuleRegistry::moduleById(const QString& moduleId) const {
    const int row = indexOf(moduleId);
    if (row < 0) {
        return {};
    }

    const ModuleInfo& mod = m_modules.at(row);
    return {
        {QStringLiteral("moduleId"), mod.id},
        {QStringLiteral("name"), mod.name},
        {QStringLiteral("subtitle"), mod.subtitle},
        {QStringLiteral("description"), mod.description},
        {QStringLiteral("iconName"), mod.iconName},
        {QStringLiteral("isReady"), mod.status == ModuleInfo::Status::Ready},
        {QStringLiteral("badgeCount"), mod.badgeCount},
    };
}

int ModuleRegistry::indexOf(const QString& moduleId) const {
    for (int i = 0; i < m_modules.size(); ++i) {
        if (m_modules.at(i).id == moduleId) {
            return i;
        }
    }
    return -1;
}

} // namespace PlasmaQoL
