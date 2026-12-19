// SPDX-License-Identifier: GPL-3.0-or-later

#include "PrivilegedBroker.h"

#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>

#include <KLocalizedString>

namespace PlasmaQoL {

QString PrivilegedBroker::resolveDefaultHelperPath() {
    QString localPath = QString::fromLatin1(kDefaultHelperPath);
    if (QFileInfo(localPath).isExecutable()) {
        return localPath;
    }
    QString systemPath = QString::fromLatin1(kSystemHelperPath);
    if (QFileInfo(systemPath).isExecutable()) {
        return systemPath;
    }
    return localPath;
}

PrivilegedBroker::PrivilegedBroker(QString helperPath, bool usePkexec, QObject* parent)
    : QObject(parent), m_helperPath(std::move(helperPath)), m_usePkexec(usePkexec) {}

bool PrivilegedBroker::isHelperInstalled() const {
    const QFileInfo info(m_helperPath);
    return info.exists() && info.isFile() && info.isExecutable();
}

void PrivilegedBroker::executeAsync(const Transaction& transaction) {
    if (!isHelperInstalled()) {
        Q_EMIT transactionFinished(BrokerResult{
            .ok = false,
            .cancelled = false,
            .errorMessage = i18n("Privileged helper not installed at %1. Run packaging/install.sh to install "
                                 "plasmaqol-helper and its polkit policy.",
                                 m_helperPath),
            .backupId = {},
            .rawPayload = {},
        });
        return;
    }

    auto* proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int exitCode, QProcess::ExitStatus exitStatus) {
                const QByteArray stdoutData = proc->readAllStandardOutput();
                const QByteArray stderrData = proc->readAllStandardError();
                proc->deleteLater();

                // pkexec returns 126 when user dismisses the auth dialog, 127 when not authorized.
                if (m_usePkexec && (exitCode == 126 || exitCode == 127) && stdoutData.trimmed().isEmpty()) {
                    Q_EMIT transactionFinished(BrokerResult{
                        .ok = false,
                        .cancelled = (exitCode == 126),
                        .errorMessage = (exitCode == 126) ? i18n("Authentication cancelled — no changes were made.")
                                                          : i18n("Not authorized to apply system changes."),
                        .backupId = {},
                        .rawPayload = {},
                    });
                    return;
                }

                const QJsonDocument doc = QJsonDocument::fromJson(stdoutData);
                if (doc.isObject()) {
                    const QJsonObject obj = doc.object();
                    const bool ok = (exitStatus == QProcess::NormalExit && exitCode == 0 &&
                                     obj.value(QStringLiteral("ok")).toBool(false));
                    Q_EMIT transactionFinished(BrokerResult{
                        .ok = ok,
                        .cancelled = false,
                        .errorMessage = ok ? QString() : obj.value(QStringLiteral("error")).toString(),
                        .backupId = obj.value(QStringLiteral("backupId")).toString(),
                        .rawPayload = obj,
                    });
                    return;
                }

                const QString stderrText = QString::fromUtf8(stderrData).trimmed();
                Q_EMIT transactionFinished(BrokerResult{
                    .ok = false,
                    .cancelled = false,
                    .errorMessage =
                        stderrText.isEmpty() ? i18n("Helper exited unexpectedly (code %1).", exitCode) : stderrText,
                    .backupId = {},
                    .rawPayload = {},
                });
            });

    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            const QString err = proc->errorString();
            proc->deleteLater();
            Q_EMIT transactionFinished(BrokerResult{
                .ok = false,
                .cancelled = false,
                .errorMessage = i18n("Failed to launch privileged helper: %1", err),
                .backupId = {},
                .rawPayload = {},
            });
        }
    });

    QByteArray txBytes = transaction.toJsonBytes();
    connect(proc, &QProcess::started, this, [proc, payload = std::move(txBytes)]() mutable {
        proc->write(payload);
        payload.fill('\0');
        proc->closeWriteChannel();
    });

    if (m_usePkexec) {
        const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
        if (pkexec.isEmpty()) {
            proc->deleteLater();
            Q_EMIT transactionFinished(BrokerResult{
                .ok = false,
                .cancelled = false,
                .errorMessage = i18n("pkexec was not found on this system."),
                .backupId = {},
                .rawPayload = {},
            });
            return;
        }
        proc->start(pkexec, {m_helperPath});
    } else {
        proc->start(m_helperPath, {});
    }
}

} // namespace PlasmaQoL
