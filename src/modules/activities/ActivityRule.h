// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "DesktopEntryItem.h"

namespace PlasmaQoL {

/// The activities one app's windows are kept in.
struct ActivityRule {
    QString appId; ///< Launcher file without ".desktop", or the window class of an app without a launcher
    QString name;
    QString windowPattern; ///< Regular expression for the app's window classes
    QStringList activities;

    bool operator==(const ActivityRule&) const = default;
};

/// Stores the assignments as KWin window rules, so they keep working without PlasmaQoL running.
class ActivityRuleIO {
  public:
    static QVector<ActivityRule> readRules(const QString& kwinRulesPath);
    /// Makes these the only activity rules PlasmaQoL has in the file. Every other rule stays as it is.
    static bool writeRules(const QString& kwinRulesPath, const QVector<ActivityRule>& rules,
                           QString* errorOut = nullptr);

    /// The program an Exec= line starts, or nothing for one that runs all kinds of apps, such as a shell.
    static QString programOf(const QString& execLine);
    /// The classes the windows of a launcher's app may have. `ownProgram` says that no other launcher starts its
    /// program.
    static QStringList windowClasses(const DesktopAppEntry& app, bool ownProgram);

    static QString patternFor(const QStringList& windowClasses);
    /// Makes a pattern match one more window class.
    static QString withWindowClass(const QString& pattern, const QString& windowClass);
    static bool matches(const QString& pattern, const QString& windowClass);
};

} // namespace PlasmaQoL
