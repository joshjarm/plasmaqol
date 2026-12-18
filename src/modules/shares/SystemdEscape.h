// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace PlasmaQoL {

// Escapes a filesystem path into a systemd unit name prefix matching `systemd-escape -p`.
// Example: "/var/mnt/my-media" -> "var-mnt-my\\x2dmedia"
QString systemdEscapePath(const QString& path);

// Returns the full unit filename for a mount point, e.g. "var-mnt-media.mount".
QString systemdUnitName(const QString& mountPoint, const QString& suffix);

// Escapes literal '%' as '%%' for systemd unit directives subject to specifier expansion.
QString systemdEscapeSpecifiers(const QString& value);

} // namespace PlasmaQoL
