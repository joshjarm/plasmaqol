// SPDX-License-Identifier: GPL-3.0-or-later

#include "SettingsStore.h"

#include <algorithm>

#include <QDir>

#include <KConfigGroup>

#include "FileUtils.h"

namespace PlasmaQoL {

namespace {
constexpr int kMinWindowWidth = 700;
constexpr int kMaxWindowWidth = 4096;
constexpr int kDefaultWindowWidth = 1200;

constexpr int kMinWindowHeight = 500;
constexpr int kMaxWindowHeight = 2160;
constexpr int kDefaultWindowHeight = 760;

bool isValidFilter(const QString& filter) {
    return filter == QLatin1StringView("all") || filter == QLatin1StringView("mounted") ||
           filter == QLatin1StringView("problems");
}
} // namespace

SettingsStore::SettingsStore(const QString& configFilePath, QObject* parent)
    : QObject(parent),
      m_config(configFilePath.isEmpty() ? KSharedConfig::openConfig(QStringLiteral("plasmaqolrc"))
                                        : KSharedConfig::openConfig(configFilePath, KConfig::SimpleConfig)) {
    load();
}

int SettingsStore::windowWidth() const {
    return m_windowWidth;
}

void SettingsStore::setWindowWidth(int width) {
    const int clamped = std::clamp(width, kMinWindowWidth, kMaxWindowWidth);
    if (m_windowWidth == clamped) {
        return;
    }
    m_windowWidth = clamped;
    save();
    Q_EMIT windowWidthChanged();
}

int SettingsStore::windowHeight() const {
    return m_windowHeight;
}

void SettingsStore::setWindowHeight(int height) {
    const int clamped = std::clamp(height, kMinWindowHeight, kMaxWindowHeight);
    if (m_windowHeight == clamped) {
        return;
    }
    m_windowHeight = clamped;
    save();
    Q_EMIT windowHeightChanged();
}

QString SettingsStore::defaultMountBase() const {
    return m_defaultMountBase;
}

void SettingsStore::setDefaultMountBase(const QString& path) {
    const QString normalized = normalizeMountBase(path);
    if (m_defaultMountBase == normalized) {
        if (path != normalized) {
            Q_EMIT defaultMountBaseChanged(); // So that the text field shows what is really in use
        }
        return;
    }
    m_defaultMountBase = normalized;
    save();
    Q_EMIT defaultMountBaseChanged();
}

bool SettingsStore::trayEnabled() const {
    return m_trayEnabled;
}

void SettingsStore::setTrayEnabled(bool enabled) {
    if (m_trayEnabled == enabled) {
        return;
    }
    m_trayEnabled = enabled;
    save();
    Q_EMIT trayEnabledChanged();
}

bool SettingsStore::startAtLogin() const {
    return m_startAtLogin;
}

void SettingsStore::setStartAtLogin(bool enabled) {
    if (m_startAtLogin == enabled) {
        return;
    }
    m_startAtLogin = enabled;
    save();
    Q_EMIT startAtLoginChanged();
}

QString SettingsStore::activeFilter() const {
    return m_activeFilter;
}

void SettingsStore::setActiveFilter(const QString& filter) {
    const QString sanitized = isValidFilter(filter) ? filter : QStringLiteral("all");
    if (m_activeFilter == sanitized) {
        return;
    }
    m_activeFilter = sanitized;
    save();
    Q_EMIT activeFilterChanged();
}

void SettingsStore::resetToDefaults() {
    setWindowWidth(kDefaultWindowWidth);
    setWindowHeight(kDefaultWindowHeight);
    setDefaultMountBase(QStringLiteral("/var/mnt"));
    setTrayEnabled(true);
    setStartAtLogin(false);
    setActiveFilter(QStringLiteral("all"));
}

QString SettingsStore::normalizeMountBase(const QString& rawPath) {
    QString cleaned = QDir::cleanPath(rawPath.trimmed());
    if (cleaned.isEmpty() || !cleaned.startsWith(QLatin1Char('/'))) {
        return QStringLiteral("/var/mnt");
    }

    // On Bazzite / Fedora Atomic, /mnt is a symlink to /var/mnt; systemd mount units require the real path.
    if (cleaned == QLatin1StringView("/mnt")) {
        return QStringLiteral("/var/mnt");
    }
    if (cleaned.startsWith(QLatin1StringView("/mnt/"))) {
        cleaned.replace(0, 4, QStringLiteral("/var/mnt"));
    }

    while (cleaned.size() > 1 && cleaned.endsWith(QLatin1Char('/'))) {
        cleaned.chop(1);
    }
    return cleaned;
}

void SettingsStore::load() {
    const KConfigGroup windowGroup = m_config->group(QStringLiteral("Window"));
    m_windowWidth = std::clamp(windowGroup.readEntry(QStringLiteral("Width"), kDefaultWindowWidth), kMinWindowWidth,
                               kMaxWindowWidth);
    m_windowHeight = std::clamp(windowGroup.readEntry(QStringLiteral("Height"), kDefaultWindowHeight), kMinWindowHeight,
                                kMaxWindowHeight);

    const KConfigGroup generalGroup = m_config->group(QStringLiteral("General"));
    m_trayEnabled = generalGroup.readEntry(QStringLiteral("TrayEnabled"), true);
    m_startAtLogin = generalGroup.readEntry(QStringLiteral("StartAtLogin"), false);

    const KConfigGroup sharesGroup = m_config->group(QStringLiteral("NetworkShares"));
    m_defaultMountBase =
        normalizeMountBase(sharesGroup.readEntry(QStringLiteral("DefaultMountBase"), QStringLiteral("/var/mnt")));
    const QString storedFilter = sharesGroup.readEntry(QStringLiteral("ActiveFilter"), QStringLiteral("all"));
    m_activeFilter = isValidFilter(storedFilter) ? storedFilter : QStringLiteral("all");
}

void SettingsStore::save() {
    KConfigGroup windowGroup = m_config->group(QStringLiteral("Window"));
    windowGroup.writeEntry(QStringLiteral("Width"), m_windowWidth);
    windowGroup.writeEntry(QStringLiteral("Height"), m_windowHeight);

    KConfigGroup generalGroup = m_config->group(QStringLiteral("General"));
    generalGroup.writeEntry(QStringLiteral("TrayEnabled"), m_trayEnabled);
    generalGroup.writeEntry(QStringLiteral("StartAtLogin"), m_startAtLogin);

    KConfigGroup sharesGroup = m_config->group(QStringLiteral("NetworkShares"));
    sharesGroup.writeEntry(QStringLiteral("DefaultMountBase"), m_defaultMountBase);
    sharesGroup.writeEntry(QStringLiteral("ActiveFilter"), m_activeFilter);

    saveSettings(*m_config, nullptr);
}

} // namespace PlasmaQoL
