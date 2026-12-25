// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

class KConfig;

namespace PlasmaQoL {

/// The path of a file picked in a dialog, which arrives as a file:// URL. Plain paths stay as they are.
QString localPath(const QString& pathOrUrl);

/// Replace a file with `content`, creating its folder if needed. The old content survives if writing fails.
bool writeWholeFile(const QString& path, const QByteArray& content, QString* errorOut);

/// Copy a folder, such as one of the program's own resources, to `target`. Files that are the same already stay as they
/// are, and files that exist only in `target` are kept.
bool installFolder(const QString& source, const QString& target, QString* errorOut);

/// Write the changed entries of a settings file to disk. KConfig creates the folder if needed.
bool saveSettings(KConfig& config, QString* errorOut);

} // namespace PlasmaQoL
