// SPDX-License-Identifier: GPL-3.0-or-later

#include "ErrorDecoder.h"

#include <QRegularExpression>

#include <KLocalizedString>

namespace PlasmaQoL {

QVariantMap DecodedError::toVariantMap() const {
    QVariantList fixList;
    for (const DiagnosticFix& f : fixes) {
        fixList.append(QVariantMap{
            {QStringLiteral("actionId"), f.actionId},
            {QStringLiteral("label"), f.label},
            {QStringLiteral("primary"), f.primary},
        });
    }
    return {
        {QStringLiteral("recognized"), recognized},     {QStringLiteral("title"), title},
        {QStringLiteral("explanation"), explanation},   {QStringLiteral("technicalSummary"), technicalSummary},
        {QStringLiteral("shortSummary"), shortSummary}, {QStringLiteral("fixes"), fixList},
    };
}

static DecodedError decodeLog(const QString& logText, const Share& share, std::optional<bool> reachable) {
    static const QRegularExpression kMountErrRe(QStringLiteral("mount error\\((\\d+)\\):\\s*([^\\n]+)"));
    static const QRegularExpression kNtStatusRe(QStringLiteral("(STATUS_[A-Z0-9_]+)"));

    int errNum = -1;
    QString errText;
    if (const auto m = kMountErrRe.match(logText); m.hasMatch()) {
        errNum = m.captured(1).toInt();
        errText = m.captured(2).trimmed();
    }

    QString ntStatus;
    if (const auto m = kNtStatusRe.match(logText); m.hasMatch()) {
        ntStatus = m.captured(1);
    }

    const QString userLabel = share.auth.kind == ShareAuth::Kind::Password && !share.auth.username.isEmpty()
                                  ? share.auth.username
                                  : i18n("guest");

    auto buildTech = [&](const QString& fallback) -> QString {
        QStringList parts;
        if (errNum >= 0) {
            parts.append(QStringLiteral("mount error(%1): %2").arg(errNum).arg(errText));
        } else if (!fallback.isEmpty()) {
            parts.append(fallback);
        }
        if (!ntStatus.isEmpty()) {
            parts.append(ntStatus);
        }
        return parts.join(QStringLiteral(" · "));
    };

    // 1. Permission denied (error 13 / STATUS_LOGON_FAILURE / STATUS_ACCESS_DENIED)
    if (errNum == 13 || ntStatus == QLatin1StringView("STATUS_LOGON_FAILURE") ||
        ntStatus == QLatin1StringView("STATUS_ACCESS_DENIED") ||
        logText.contains(QLatin1StringView("Permission denied"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        if (ntStatus == QLatin1StringView("STATUS_ACCESS_DENIED")) {
            out.title = i18n("Account is not allowed to open this share");
            out.shortSummary = i18n("Access denied on share");
            out.explanation =
                i18n("%1 accepted your sign-in for %2, but denied permission to open \"%3\". "
                     "Check the share's user permissions on the server, or sign in with a different account.",
                     share.server, userLabel, share.shareName);
        } else {
            out.title = i18n("Wrong password or no access");
            out.shortSummary = i18n("Wrong password or no access");
            out.explanation = i18n("%1 is online and answered, but rejected the sign-in for %2. "
                                   "The password may have changed (Windows Microsoft-account passwords count), "
                                   "or this account isn't allowed to open %3.",
                                   share.server, userLabel, share.shareName);
        }
        out.technicalSummary = buildTech(QStringLiteral("mount error(13): Permission denied"));
        out.fixes = {
            {.actionId = QStringLiteral("update_password"), .label = i18n("Update password"), .primary = true},
            {.actionId = QStringLiteral("test_connection"), .label = i18n("Test connection"), .primary = false},
            {.actionId = QStringLiteral("try_guest"), .label = i18n("Try as guest"), .primary = false},
        };
        return out;
    }

    // 2. Share name not found (error 2 / STATUS_BAD_NETWORK_NAME)
    if (errNum == 2 || ntStatus == QLatin1StringView("STATUS_BAD_NETWORK_NAME") ||
        logText.contains(QLatin1StringView("No such file or directory"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        out.title = i18n("Share name not found on server");
        out.shortSummary = i18n("Share \"%1\" not found", share.shareName);
        out.explanation = i18n("%1 answered, but does not export a share named \"%2\". "
                               "It may have been renamed, removed, or typed slightly differently.",
                               share.server, share.shareName);
        out.technicalSummary = buildTech(QStringLiteral("mount error(2): No such file or directory"));
        out.fixes = {
            {.actionId = QStringLiteral("edit_options"), .label = i18n("Edit share settings"), .primary = true},
            {.actionId = QStringLiteral("test_connection"), .label = i18n("Test connection"), .primary = false},
        };
        return out;
    }

    // 3. Host is down (error 112) — very often SMB1/dialect mismatch OR genuinely offline
    if (errNum == 112 || logText.contains(QLatin1StringView("Host is down"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        if (reachable.has_value() && !*reachable) {
            out.title = i18n("Server appears offline");
            out.shortSummary = i18n("Server offline");
            out.explanation = i18n("%1 did not answer on port %2. The server may be powered off, asleep, "
                                   "or on a different network.",
                                   share.server, QString::number(share.serverPort()));
            out.fixes = {
                {.actionId = QStringLiteral("retry"), .label = i18n("Retry mount"), .primary = true},
                {.actionId = QStringLiteral("edit_options"), .label = i18n("Edit options"), .primary = false},
            };
        } else {
            out.title = i18n("SMB version mismatch or server down");
            out.shortSummary = i18n("SMB version mismatch");
            out.explanation =
                i18n("mount.cifs reported \"Host is down\". On older NAS boxes or routers this usually "
                     "means the server only speaks an older SMB version (2.1 or 1.0), or the server is offline.");
            out.fixes = {
                {.actionId = QStringLiteral("try_smb30"), .label = i18n("Try SMB 3.0"), .primary = true},
                {.actionId = QStringLiteral("try_smb21"), .label = i18n("Try SMB 2.1"), .primary = false},
                {.actionId = QStringLiteral("retry"), .label = i18n("Retry"), .primary = false},
            };
        }
        out.technicalSummary = buildTech(QStringLiteral("mount error(112): Host is down"));
        return out;
    }

    // 4. Operation not supported (error 95) — dialect or encryption/security mismatch
    if (errNum == 95 || logText.contains(QLatin1StringView("Operation not supported"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        out.title = i18n("SMB dialect or encryption not supported");
        out.shortSummary = i18n("Dialect / encryption mismatch");
        out.explanation =
            i18n("%1 and this PC could not agree on an SMB dialect or security mode. "
                 "If traffic encryption (seal) is enabled, try turning it off or selecting SMB 3.0 / 2.1.",
                 share.server);
        out.technicalSummary = buildTech(QStringLiteral("mount error(95): Operation not supported"));
        out.fixes = {
            {.actionId = QStringLiteral("try_smb30"), .label = i18n("Try SMB 3.0"), .primary = true},
            {.actionId = QStringLiteral("try_smb21"), .label = i18n("Try SMB 2.1"), .primary = false},
            {.actionId = QStringLiteral("disable_seal"), .label = i18n("Disable encryption"), .primary = false},
        };
        return out;
    }

    // 5. Timeout / network unreachable / connection refused (115, 110, 111, 113)
    if (errNum == 115 || errNum == 110 || errNum == 111 || errNum == 113 ||
        logText.contains(QLatin1StringView("Operation now in progress"), Qt::CaseInsensitive) ||
        logText.contains(QLatin1StringView("Connection timed out"), Qt::CaseInsensitive) ||
        logText.contains(QLatin1StringView("Connection refused"), Qt::CaseInsensitive) ||
        logText.contains(QLatin1StringView("No route to host"), Qt::CaseInsensitive) ||
        (reachable.has_value() && !*reachable)) {
        DecodedError out;
        out.recognized = true;
        out.title = (errNum == 111) ? i18n("Server refused the connection") : i18n("Could not reach server");
        out.shortSummary = (errNum == 111) ? i18n("Port %1 refused", QString::number(share.serverPort()))
                                           : i18n("Server unreachable / timed out");
        out.explanation =
            (errNum == 111)
                ? i18n("%1 is reachable on the network, but refused port %2. Check that file sharing is "
                       "running and allowed through its firewall.",
                       share.server, QString::number(share.serverPort()))
                : i18n("%1 did not respond in time. The server may be asleep, offline, on another Wi-Fi/VLAN, or "
                       "blocked "
                       "by a firewall.",
                       share.server);
        out.technicalSummary =
            buildTech(QStringLiteral("Network timeout / port %1 unreachable").arg(share.serverPort()));
        out.fixes = {
            {.actionId = QStringLiteral("retry"), .label = i18n("Retry mount"), .primary = true},
            {.actionId = QStringLiteral("edit_options"), .label = i18n("Edit options"), .primary = false},
        };
        return out;
    }

    // 6. Could not resolve hostname (error 6 / could not resolve address)
    if (errNum == 6 || logText.contains(QLatin1StringView("could not resolve address"), Qt::CaseInsensitive) ||
        logText.contains(QLatin1StringView("No such device or address"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        out.title = i18n("Server name could not be found");
        out.shortSummary = i18n("Could not resolve %1", share.server);
        out.explanation =
            i18n("DNS and mDNS (.local) could not find an IP address for \"%1\". "
                 "Try using the server's static IP address instead, or check that Avahi / local DNS is working.",
                 share.server);
        out.technicalSummary = buildTech(QStringLiteral("mount error(6): could not resolve address"));
        out.fixes = {
            {.actionId = QStringLiteral("edit_options"), .label = i18n("Use IP address instead"), .primary = true},
            {.actionId = QStringLiteral("retry"), .label = i18n("Retry"), .primary = false},
        };
        return out;
    }

    // 7. Invalid argument (error 22)
    if (errNum == 22 || logText.contains(QLatin1StringView("Invalid argument"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        out.title = i18n("One of the mount options was rejected");
        out.shortSummary = i18n("Invalid mount option (error 22)");
        out.explanation = i18n("The Linux CIFS kernel module rejected a mount option on %1. Check the kernel log below "
                               "for \"Unknown parameter\" or reset advanced options to defaults.",
                               share.displayName);
        out.technicalSummary = buildTech(QStringLiteral("mount error(22): Invalid argument"));
        out.fixes = {
            {.actionId = QStringLiteral("reset_advanced"), .label = i18n("Reset advanced options"), .primary = true},
            {.actionId = QStringLiteral("edit_options"), .label = i18n("Edit options"), .primary = false},
        };
        return out;
    }

    // 8. Resource busy (error 16)
    if (errNum == 16 || logText.contains(QLatin1StringView("Device or resource busy"), Qt::CaseInsensitive)) {
        DecodedError out;
        out.recognized = true;
        out.title = i18n("Folder is currently in use");
        out.shortSummary = i18n("Mount point busy");
        out.explanation = i18n("Another app, terminal, or Dolphin tab currently has files open inside %1. "
                               "Close those windows and try again.",
                               share.mountPoint);
        out.technicalSummary = buildTech(QStringLiteral("mount error(16): Device or resource busy"));
        out.fixes = {
            {.actionId = QStringLiteral("retry"), .label = i18n("Retry"), .primary = true},
        };
        return out;
    }

    // Fallback for unrecognized failures
    DecodedError out;
    out.recognized = false;
    out.title = i18n("Mount failed");
    out.shortSummary = i18n("Mount failed — check logs");
    out.explanation = i18n("systemd could not mount %1. Check the journal output below for details or test your "
                           "connection.",
                           share.uncPath());
    out.technicalSummary = buildTech(QStringLiteral("systemd mount unit failed"));
    out.fixes = {
        {.actionId = QStringLiteral("test_connection"), .label = i18n("Test connection"), .primary = true},
        {.actionId = QStringLiteral("retry"), .label = i18n("Retry mount"), .primary = false},
        {.actionId = QStringLiteral("edit_options"), .label = i18n("Edit options"), .primary = false},
    };
    return out;
}

DecodedError ErrorDecoder::decode(const QString& logText, const Share& share, std::optional<bool> reachable) {
    DecodedError out = decodeLog(logText, share, reachable);
    if (share.protocol != ShareProtocol::Cifs) {
        // Guest sign-in, dialects and the connection test only exist for SMB
        out.fixes.removeIf([](const DiagnosticFix& fix) {
            return fix.actionId != QLatin1StringView("retry") && fix.actionId != QLatin1StringView("edit_options");
        });
        if (out.fixes.isEmpty()) {
            out.fixes = {{.actionId = QStringLiteral("edit_options"), .label = i18n("Edit options"), .primary = true}};
        }
    }
    return out;
}

} // namespace PlasmaQoL
