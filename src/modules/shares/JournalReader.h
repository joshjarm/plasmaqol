// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QObject>
#include <QString>
#include <QStringList>

namespace PlasmaQoL {

class JournalReader {
  public:
    // Reads recent systemd journal lines for the share's units and merges correlated
    // kernel CIFS log lines (such as STATUS_LOGON_FAILURE) within +/-3s of mount attempts.
    static QString readShareLogs(const QString& mountUnitName, const QString& automountUnitName,
                                 const QString& serverHost = QString(), int maxLines = 80);

    // Non-blocking variant that runs journalctl off the GUI thread and invokes callback on context's thread.
    static void readShareLogsAsync(const QString& mountUnitName, const QString& automountUnitName,
                                   const QString& serverHost, int maxLines, QObject* context,
                                   std::function<void(QString)> callback);

    // Pure merge helper exposed for unit tests
    static QString mergeUnitAndKernelLogs(const QString& unitLog, const QString& kernelCifsLog,
                                          const QString& serverHost = QString());
};

} // namespace PlasmaQoL
