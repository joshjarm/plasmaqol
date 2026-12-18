// SPDX-License-Identifier: GPL-3.0-or-later

#include "SharesModule.h"

#include <KLocalizedString>

#include "ModuleRegistry.h"

namespace PlasmaQoL {

SharesModule::SharesModule(ModuleRegistry* registry, QObject* parent)
    : QObject(parent), m_registry(registry), m_lastChecked(QDateTime::currentDateTime()) {
    syncRegistryBadge();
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

void SharesModule::refresh() {
    // M0 skeleton: M1 will populate live state from systemd D-Bus, /etc/fstab, and /proc/self/mountinfo.
    m_lastChecked = QDateTime::currentDateTime();
    syncRegistryBadge();
    Q_EMIT lastCheckedChanged();
}

void SharesModule::syncRegistryBadge() {
    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("shares"), totalCount());
    }
}

} // namespace PlasmaQoL
