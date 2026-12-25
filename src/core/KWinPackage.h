// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

namespace PlasmaQoL {

/// A KWin script that PlasmaQoL generates for the user.
struct KWinPackage {
    QString id;
    QString name;
    QString description;
    QString mainFile; // Below "contents", such as "code/main.js"

    /// Write the package to its folder in `baseDir`. Files are replaced as a whole or not at all.
    bool install(const QString& baseDir, const QByteArray& code, QString* errorOut) const;
    /// Choose whether KWin loads the package at login. Does nothing without a `kwinRcPath`.
    bool setEnabled(const QString& kwinRcPath, bool enabled, QString* errorOut) const;
};

} // namespace PlasmaQoL
