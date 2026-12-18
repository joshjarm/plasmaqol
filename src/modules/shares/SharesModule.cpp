// SPDX-License-Identifier: GPL-3.0-or-later

#include "SharesModule.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QUrl>

#include <KIO/OpenUrlJob>
#include <KLocalizedString>

#include "ModuleRegistry.h"
#include "SettingsStore.h"

namespace PlasmaQoL {

SharesModule::SharesModule(ModuleRegistry* registry, SettingsStore* settings, const MountMonitorConfig& monitorConfig,
                           QObject* parent)
    : QObject(parent), m_registry(registry), m_settings(settings), m_monitor(monitorConfig, this),
      m_managedModel(true, this), m_externalModel(false, this) {
    connect(&m_monitor, &MountMonitor::entriesUpdated, this, &SharesModule::onEntriesUpdated);
    connect(&m_monitor, &MountMonitor::passwordlessRuleChanged, this, [this](bool present) {
        if (m_passwordlessEnabled != present) {
            m_passwordlessEnabled = present;
            Q_EMIT passwordlessEnabledChanged();
        }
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
    if (m_selectedShareId.isEmpty()) {
        return;
    }
    for (const ShareEntry& entry : m_allEntries) {
        if (entry.share.id == m_selectedShareId) {
            openInDolphin(entry.share.mountPoint);
            return;
        }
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
    for (const ShareEntry& entry : m_allEntries) {
        if (entry.share.id == shareId) {
            return !entry.fstabRawLine.isEmpty() ? entry.fstabRawLine.trimmed() : entry.share.toFstabLine();
        }
    }
    return {};
}

void SharesModule::onEntriesUpdated(const QVector<ShareEntry>& entries) {
    m_allEntries = entries;
    m_lastChecked = QDateTime::currentDateTime();

    int managed = 0;
    int external = 0;
    int mounted = 0;
    int problems = 0;

    for (const ShareEntry& entry : m_allEntries) {
        if (entry.managed) {
            ++managed;
        } else {
            ++external;
        }
        if (entry.status == ShareStatus::Mounted) {
            ++mounted;
        } else if (entry.status == ShareStatus::Failed || entry.status == ShareStatus::Unreachable) {
            ++problems;
        }
    }

    m_managedCount = managed;
    m_externalCount = external;
    m_mountedCount = mounted;
    m_problemCount = problems;

    rebuildFilteredModels();
    syncRegistryBadge();

    Q_EMIT countsChanged();
    Q_EMIT lastCheckedChanged();
}

void SharesModule::onFilterChanged() {
    rebuildFilteredModels();
}

void SharesModule::rebuildFilteredModels() {
    const QString filter = (m_settings != nullptr) ? m_settings->activeFilter() : QStringLiteral("all");
    m_managedModel.setEntries(m_allEntries, filter);
    m_externalModel.setEntries(m_allEntries, filter);

    // Clear selection if the previously selected share is no longer visible.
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
