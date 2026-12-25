// SPDX-License-Identifier: GPL-3.0-or-later

#include "SettingsWatcher.h"

#include <chrono>

#include <QDateTime>
#include <QFileInfo>

namespace PlasmaQoL {

using namespace std::chrono_literals;

SettingsWatcher::SettingsWatcher(QObject* parent) : QObject(parent) {
    m_timer.setSingleShot(true);
    m_timer.setInterval(200ms); // One save can cause several events
    connect(&m_timer, &QTimer::timeout, this, &SettingsWatcher::check);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, &m_timer, qOverload<>(&QTimer::start));
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_timer, qOverload<>(&QTimer::start));
}

void SettingsWatcher::setPaths(const QStringList& paths) {
    m_paths = paths;
    watch();
    markRead();
}

void SettingsWatcher::markRead() {
    m_known = stamps();
}

void SettingsWatcher::watch() {
    for (const QString& path : std::as_const(m_paths)) {
        // A replaced file is no longer watched, and a new one was not there before.
        for (const QString& entry : {path, QFileInfo(path).absolutePath()}) {
            if (QFileInfo::exists(entry) && !m_watcher.files().contains(entry) &&
                !m_watcher.directories().contains(entry)) {
                m_watcher.addPath(entry);
            }
        }
    }
}

void SettingsWatcher::check() {
    watch();
    if (stamps() != m_known) {
        markRead();
        Q_EMIT changed();
    }
}

QList<SettingsWatcher::Stamp> SettingsWatcher::stamps() const {
    QList<Stamp> result;
    result.reserve(m_paths.size());
    for (const QString& path : m_paths) {
        const QFileInfo info(path);
        result.append({info.lastModified().toMSecsSinceEpoch(), info.size()});
    }
    return result;
}

} // namespace PlasmaQoL
