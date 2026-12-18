// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>

namespace PlasmaQoL {

class AutostartManager {
  public:
    static QString autostartDesktopFilePath();
    static bool syncStartAtLogin(bool enabled, const QString& execPath = QStringLiteral("plasmaqol"));
};

} // namespace PlasmaQoL
