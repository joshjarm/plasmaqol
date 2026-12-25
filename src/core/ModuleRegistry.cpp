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
    case IconNameRole:
        return mod.iconName;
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
        {IconNameRole, QByteArrayLiteral("iconName")},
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
        .iconName = QStringLiteral("network-server-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("desktop-grid"),
        .name = i18n("Desktop Overview"),
        .iconName = QStringLiteral("view-grid-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("activities"),
        .name = i18n("Activities"),
        .iconName = QStringLiteral("preferences-desktop-activities"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("alt-tab"),
        .name = i18n("Alt+Tab"),
        .iconName = QStringLiteral("preferences-system-tabbox"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("quick-tiling"),
        .name = i18n("Quick Tiling & Snap Zones"),
        .iconName = QStringLiteral("view-split-left-right"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("easy-resize"),
        .name = i18n("Easy Window Resize"),
        .iconName = QStringLiteral("transform-scale"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("start-menu"),
        .name = i18n("Start Menu"),
        .iconName = QStringLiteral("view-list-details-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("shortcuts"),
        .name = i18n("Shortcuts"),
        .iconName = QStringLiteral("input-keyboard-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("title-bars"),
        .name = i18n("Title Bars"),
        .iconName = QStringLiteral("window-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("terminal-keys"),
        .name = i18n("Terminal & Keys"),
        .iconName = QStringLiteral("utilities-terminal-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("widgets"),
        .name = i18n("Widgets"),
        .iconName = QStringLiteral("plasma-symbolic"),
        .badgeCount = 0,
    });

    registerModule(ModuleInfo{
        .id = QStringLiteral("remote-desktop"),
        .name = i18n("Remote Desktop"),
        .iconName = QStringLiteral("krfb-symbolic"),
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
        {QStringLiteral("iconName"), mod.iconName},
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
