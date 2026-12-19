// SPDX-License-Identifier: GPL-3.0-or-later

#include "SmbClientProbe.h"

#include <memory>

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryFile>

#include <KLocalizedString>

namespace PlasmaQoL {

namespace {
constexpr int kSmbTimeoutSec = 10;

QString mapProtocolToken(const QString& token) {
    const QString upper = token.toUpper();
    if (upper.contains(QLatin1StringView("SMB3_11")) || upper.contains(QLatin1StringView("3.1.1"))) {
        return QStringLiteral("SMB 3.1.1");
    }
    if (upper.contains(QLatin1StringView("SMB3_02")) || upper.contains(QLatin1StringView("3.0.2"))) {
        return QStringLiteral("SMB 3.0.2");
    }
    if (upper.contains(QLatin1StringView("SMB3_00")) || upper.contains(QLatin1StringView("3.0"))) {
        return QStringLiteral("SMB 3.0");
    }
    if (upper.contains(QLatin1StringView("SMB2_10")) || upper.contains(QLatin1StringView("2.1"))) {
        return QStringLiteral("SMB 2.1");
    }
    if (upper.contains(QLatin1StringView("SMB2_02")) || upper.contains(QLatin1StringView("2.0"))) {
        return QStringLiteral("SMB 2.0");
    }
    if (upper.contains(QLatin1StringView("NT1")) || upper.contains(QLatin1StringView("1.0"))) {
        return QStringLiteral("SMB 1.0");
    }
    return {};
}
} // namespace

SmbClientProbe::SmbClientProbe(QObject* parent) : QObject(parent) {}

void SmbClientProbe::setBusy(bool busy) {
    if (m_busy == busy) {
        return;
    }
    m_busy = busy;
    Q_EMIT busyChanged();
}

QString SmbClientProbe::humanizeNtStatus(const QString& ntStatus, const QString& fallbackErr) {
    if (ntStatus == QLatin1StringView("NT_STATUS_LOGON_FAILURE")) {
        return i18n("Wrong username or password (server rejected sign-in).");
    }
    if (ntStatus == QLatin1StringView("NT_STATUS_ACCESS_DENIED")) {
        return i18n("This account signed in, but is not allowed to list shares on the server.");
    }
    if (ntStatus == QLatin1StringView("NT_STATUS_CONNECTION_REFUSED")) {
        return i18n("Server refused the connection on port 445 (is SMB file sharing enabled?).");
    }
    if (ntStatus == QLatin1StringView("NT_STATUS_HOST_UNREACHABLE") ||
        ntStatus == QLatin1StringView("NT_STATUS_IO_TIMEOUT") ||
        ntStatus == QLatin1StringView("NT_STATUS_NETWORK_UNREACHABLE")) {
        return i18n("Could not reach the server on the network (offline, asleep, or blocked by firewall).");
    }
    if (ntStatus == QLatin1StringView("NT_STATUS_UNSUCCESSFUL") ||
        ntStatus == QLatin1StringView("NT_STATUS_BAD_NETWORK_NAME")) {
        return i18n("Could not resolve server address or share name.");
    }
    if (ntStatus == QLatin1StringView("NT_STATUS_ACCOUNT_LOCKED_OUT")) {
        return i18n("This account is temporarily locked out on the server.");
    }
    if (ntStatus == QLatin1StringView("NT_STATUS_PASSWORD_EXPIRED")) {
        return i18n("The password for this account has expired on the server.");
    }
    if (!ntStatus.isEmpty()) {
        return i18n("Connection failed (%1).", ntStatus);
    }
    return fallbackErr.isEmpty() ? i18n("Could not connect to SMB server.") : fallbackErr;
}

SmbProbeResult SmbClientProbe::parseSmbClientOutput(const QString& stdOut, const QString& stdErr, int exitCode) {
    SmbProbeResult res;
    const QString combined = stdOut + QLatin1Char('\n') + stdErr;

    // 1. Parse grepable share lines: Disk|<name>|<comment>
    const QStringList lines = stdOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        if (!line.startsWith(QLatin1StringView("Disk|"))) {
            continue;
        }
        const QStringList cols = line.split(QLatin1Char('|'));
        if (cols.size() < 2) {
            continue;
        }
        const QString name = cols.at(1).trimmed();
        if (name.isEmpty()) {
            continue;
        }
        DiscoveredShareItem item;
        item.name = name;
        item.comment = (cols.size() >= 3) ? cols.at(2).trimmed() : QString();
        item.isHidden = name.endsWith(QLatin1Char('$'));
        res.shares.push_back(item);
    }

    // 2. Extract negotiated SMB dialect from smbclient -d 3 stderr
    static const QRegularExpression kDialectRe(
        QStringLiteral("(?:negotiated dialect\\[|protocol\\[|SMB)([A-Z0-9_.]+)"));
    static const QRegularExpression kDialectExplicitRe(QStringLiteral("(SMB3_11|SMB3_02|SMB3_00|SMB2_10|SMB2_02|NT1)"));
    if (const auto m = kDialectExplicitRe.match(combined); m.hasMatch()) {
        res.dialect = mapProtocolToken(m.captured(1));
    } else if (const auto m2 = kDialectRe.match(combined); m2.hasMatch()) {
        res.dialect = mapProtocolToken(m2.captured(1));
    }

    // 3. Extract signing status if reported
    if (combined.contains(QLatin1StringView("signing required"), Qt::CaseInsensitive) ||
        combined.contains(QLatin1StringView("SMB signing is active"), Qt::CaseInsensitive) ||
        combined.contains(QLatin1StringView("signing_required=1"), Qt::CaseInsensitive) ||
        combined.contains(QLatin1StringView("session_setup_spnego: signing"), Qt::CaseInsensitive)) {
        res.signingKnown = true;
        res.signingOn = true;
    } else if (combined.contains(QLatin1StringView("signing optional"), Qt::CaseInsensitive) ||
               combined.contains(QLatin1StringView("signing disabled"), Qt::CaseInsensitive)) {
        res.signingKnown = true;
        res.signingOn = false;
    }

    // 4. Extract the final NT_STATUS error on failure (ignore earlier non-fatal Kerberos skips)
    if (exitCode != 0) {
        static const QRegularExpression kNtStatusRe(QStringLiteral("(NT_STATUS_[A-Z0-9_]+)"));
        auto it = kNtStatusRe.globalMatch(combined);
        while (it.hasNext()) {
            res.ntStatusCode = it.next().captured(1);
        }
    }

    if (exitCode == 0) {
        res.ok = true;
        if (res.dialect.isEmpty()) {
            res.dialect = QStringLiteral("SMB 3");
        }
        return res;
    }

    res.ok = false;
    res.errorMessage = humanizeNtStatus(res.ntStatusCode, stdErr.trimmed().section(QLatin1Char('\n'), -1));
    return res;
}

void SmbClientProbe::probeAsync(const QString& server, bool guest, const QString& username, const QString& password,
                                const QString& domain) {
    const QString bin = QStandardPaths::findExecutable(QStringLiteral("smbclient"));
    if (bin.isEmpty()) {
        Q_EMIT probeFinished(SmbProbeResult{
            .ok = false,
            .dialect = {},
            .signingOn = false,
            .signingKnown = false,
            .shares = {},
            .errorMessage = i18n("smbclient is not installed on this system."),
            .ntStatusCode = {},
        });
        return;
    }

    const QString cleanServer = server.trimmed();
    if (cleanServer.isEmpty()) {
        Q_EMIT probeFinished(SmbProbeResult{
            .ok = false,
            .dialect = {},
            .signingOn = false,
            .signingKnown = false,
            .shares = {},
            .errorMessage = i18n("Server address is empty."),
            .ntStatusCode = {},
        });
        return;
    }

    QStringList args = {
        QStringLiteral("-L"),
        QStringLiteral("//%1").arg(cleanServer),
        QStringLiteral("-g"),
        QStringLiteral("-d"),
        QStringLiteral("4"),
        QStringLiteral("-t"),
        QString::number(kSmbTimeoutSec),
    };

    // Store credentials in an owner-only (0600) temp file, never in CLI arguments.
    auto tempAuth = std::make_shared<QTemporaryFile>();
    if (guest) {
        args.append(QStringLiteral("-N"));
    } else {
        const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
        const QString baseDir = runtimeDir.isEmpty() ? QDir::tempPath() : runtimeDir;
        tempAuth->setFileTemplate(QDir(baseDir).filePath(QStringLiteral("plasmaqol-smb-XXXXXX.cred")));
        if (!tempAuth->open()) {
            Q_EMIT probeFinished(SmbProbeResult{
                .ok = false,
                .dialect = {},
                .signingOn = false,
                .signingKnown = false,
                .shares = {},
                .errorMessage = i18n("Could not create temporary credentials file for connection test."),
                .ntStatusCode = {},
            });
            return;
        }
        const auto stripNewlines = [](QString s) {
            s.remove(QLatin1Char('\r'));
            s.remove(QLatin1Char('\n'));
            return s;
        };
        const QString safeUser = stripNewlines(username);
        const QString safePass = stripNewlines(password);
        const QString safeDomain = stripNewlines(domain.trimmed());
        tempAuth->setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        QString content = QStringLiteral("username = %1\npassword = %2\n").arg(safeUser, safePass);
        if (!safeDomain.isEmpty()) {
            content.append(QStringLiteral("domain = %1\n").arg(safeDomain));
        }
        QByteArray contentBytes = content.toUtf8();
        tempAuth->write(contentBytes);
        tempAuth->flush();
        contentBytes.fill('\0');
        content.fill(QLatin1Char('\0'));
        args.append({QStringLiteral("-A"), tempAuth->fileName()});
    }

    setBusy(true);
    auto* proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, tempAuth](int exitCode, QProcess::ExitStatus status) {
                const QString out = QString::fromUtf8(proc->readAllStandardOutput());
                const QString err = QString::fromUtf8(proc->readAllStandardError());
                proc->deleteLater();
                tempAuth->remove();
                setBusy(false);

                const int effectiveCode = (status == QProcess::NormalExit) ? exitCode : -1;
                Q_EMIT probeFinished(parseSmbClientOutput(out, err, effectiveCode));
            });

    connect(proc, &QProcess::errorOccurred, this, [this, proc, tempAuth](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            const QString msg = proc->errorString();
            proc->deleteLater();
            tempAuth->remove();
            setBusy(false);
            Q_EMIT probeFinished(SmbProbeResult{
                .ok = false,
                .dialect = {},
                .signingOn = false,
                .signingKnown = false,
                .shares = {},
                .errorMessage = i18n("Failed to run smbclient: %1", msg),
                .ntStatusCode = {},
            });
        }
    });

    proc->start(bin, args);
}

} // namespace PlasmaQoL
