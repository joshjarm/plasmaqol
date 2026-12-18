// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

namespace PlasmaQoL {

class JournalReader {
  public:
    // Reads recent systemd journal lines for the share's units and merges correlated
    // kernel CIFS log lines (such as STATUS_LOGON_FAILURE) within +/-3s of mount attempts.
    static QString readShareLogs(const QString& mountUnitName, const QString& automountUnitName,
                                 const QString& serverHost = QString(), int maxLines = 80);

    // Pure merge helper exposed for unit tests
    static QString mergeUnitAndKernelLogs(const QString& unitLog, const QString& kernelCifsLog,
                                          const QString& serverHost = QString());
};

} // namespace PlasmaQoL
