// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace PlasmaQoL::KWinSession {

/// Forget every saved KWin shortcut whose action id starts with `prefix`.
/// KGlobalAccel keeps the first key an action was ever given, so without this a script that re-registers an
/// action with a new key keeps the old one, and removed actions stay listed forever.
void forgetShortcuts(const QString& prefix);

/// The keys of one of KWin's global shortcuts in portable form ("Meta+W"), or nothing if they can't be read.
std::optional<QStringList> shortcutKeys(const QString& action);
/// Give one of KWin's global shortcuts these keys; none clears it.
bool setShortcutKeys(const QString& action, const QStringList& keys);

/// Make KWin read its settings and window rules again. Rules that force something also apply to open windows.
bool reconfigure();

/// Load an installed effect now. Returns false if KWin could not load it.
bool loadEffect(const QString& pluginId);
void unloadEffect(const QString& pluginId);
/// Make a loaded effect read its settings again.
void reconfigureEffect(const QString& pluginId);

/// Run a KWin JavaScript snippet once in the live session. Returns false if KWin could not take it.
bool runOnce(const QString& name, const QByteArray& script);

/// Replace the running copy of an installed script (.js or .qml) with the one in `file` and drop the shortcuts that
/// start with `actionPrefix`. An empty `file` only unloads it.
void reloadScript(const QString& pluginId, const QString& file, const QString& actionPrefix);

} // namespace PlasmaQoL::KWinSession
