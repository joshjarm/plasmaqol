// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <utility>

#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>

namespace PlasmaQoL {

/// Notices when another program changes one of a few settings files.
///
/// Most programs replace their file instead of writing into it, so the folder has to be watched too. That folder is
/// usually ~/.config, where every application saves its settings: changes to other files are ignored.
class SettingsWatcher : public QObject {
    Q_OBJECT

  public:
    explicit SettingsWatcher(QObject* parent = nullptr);

    void setPaths(const QStringList& paths);

    /// Call this before reading the files, so that only later changes are reported.
    void markRead();

  Q_SIGNALS:
    void changed();

  private:
    using Stamp = std::pair<qint64, qint64>; // Time of the last change, size

    void watch();
    void check();
    QList<Stamp> stamps() const;

    QStringList m_paths;
    QList<Stamp> m_known;
    QFileSystemWatcher m_watcher;
    QTimer m_timer;
};

} // namespace PlasmaQoL
