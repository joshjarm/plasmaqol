// SPDX-License-Identifier: GPL-3.0-or-later

#include "ReadinessDoctor.h"

#include <algorithm>

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>

#include <KLocalizedString>

#include "PrivilegedBroker.h"

namespace PlasmaQoL {

namespace {

bool binaryAvailable(const QString& name, const QStringList& extraPaths = {}) {
    if (!QStandardPaths::findExecutable(name).isEmpty()) {
        return true;
    }
    return std::ranges::any_of(extraPaths, [](const QString& p) { return QFileInfo(p).isExecutable(); });
}

} // namespace

ReadinessDoctor::ReadinessDoctor(QObject* parent)
    : QObject(parent), m_isAtomicOs(QFileInfo::exists(QStringLiteral("/run/ostree-booted"))) {
    runChecks();
}

void ReadinessDoctor::runChecks() {
    QVariantList list;
    int ok = 0;
    int warn = 0;
    int err = 0;

    auto addCheck = [&](const QString& id, const QString& title, const QString& status, const QString& detail) {
        if (status == QLatin1StringView("ok")) {
            ++ok;
        } else if (status == QLatin1StringView("warn")) {
            ++warn;
        } else {
            ++err;
        }
        list.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("title"), title},
            {QStringLiteral("status"), status},
            {QStringLiteral("detail"), detail},
        });
    };

    // 1. Privileged helper binary & protocol v2 check
    const QString helperPath = PrivilegedBroker::resolveDefaultHelperPath();
    if (QFileInfo(helperPath).isExecutable()) {
        QProcess proc;
        proc.start(helperPath, {});
        bool v2Ok = false;
        if (proc.waitForStarted(2000)) {
            proc.write(QByteArrayLiteral(R"({"version":2,"ops":[{"op":"ping"}]})"));
            proc.closeWriteChannel();
            if (proc.waitForFinished(3000) && proc.exitCode() == 0) {
                const QJsonDocument doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
                v2Ok = doc.isObject() && doc.object().value(QStringLiteral("ok")).toBool(false);
            }
        }
        if (v2Ok) {
            addCheck(QStringLiteral("helper"), i18n("Privileged Helper (v2)"), QStringLiteral("ok"),
                     i18n("Installed and responding at %1", helperPath));
        } else {
            addCheck(
                QStringLiteral("helper"), i18n("Privileged Helper (v2)"), QStringLiteral("warn"),
                i18n("Installed at %1, but protocol v2 ping did not match — re-run packaging/install.sh to update.",
                     helperPath));
        }
    } else {
        addCheck(QStringLiteral("helper"), i18n("Privileged Helper (v2)"), QStringLiteral("error"),
                 i18n("Not installed at %1. Run packaging/install.sh to enable Network Shares.", helperPath));
    }

    // 2. cifs-utils (mount.cifs)
    const bool hasCifs = binaryAvailable(QStringLiteral("mount.cifs"),
                                         {QStringLiteral("/usr/sbin/mount.cifs"), QStringLiteral("/sbin/mount.cifs")});
    addCheck(QStringLiteral("cifs"), i18n("SMB / CIFS Mount Support (cifs-utils)"),
             hasCifs ? QStringLiteral("ok") : QStringLiteral("error"),
             hasCifs ? i18n("mount.cifs is available.")
                     : i18n("mount.cifs not found. Install cifs-utils to mount SMB shares."));

    // 3. smbclient
    const bool hasSmbClient = binaryAvailable(QStringLiteral("smbclient"));
    addCheck(QStringLiteral("smbclient"), i18n("SMB Share Discovery & Testing (smbclient)"),
             hasSmbClient ? QStringLiteral("ok") : QStringLiteral("warn"),
             hasSmbClient
                 ? i18n("smbclient is available for live share browsing and connection tests.")
                 : i18n("smbclient not found — manual share entry still works, but live browsing is unavailable."));

    // 4. systemd-creds (AES-256-GCM credential encryption)
    const bool hasSystemdCreds = binaryAvailable(QStringLiteral("systemd-creds"));
    const bool hasTpm =
        QFileInfo::exists(QStringLiteral("/dev/tpmrm0")) || QFileInfo::exists(QStringLiteral("/dev/tpm0"));
    if (hasSystemdCreds) {
        addCheck(QStringLiteral("creds"), i18n("Encrypted Credentials (systemd-creds)"), QStringLiteral("ok"),
                 hasTpm ? i18n("systemd-creds + TPM2 hardware device detected.")
                        : i18n("systemd-creds available (host-key AES-256-GCM encryption)."));
    } else {
        addCheck(QStringLiteral("creds"), i18n("Encrypted Credentials (systemd-creds)"), QStringLiteral("warn"),
                 i18n("systemd-creds not found — shares will use root-only 0600 .cred files."));
    }

    // 5. Optional NFSv4 & SSHFS tools
    const bool hasNfs = binaryAvailable(QStringLiteral("mount.nfs4"),
                                        {QStringLiteral("/usr/sbin/mount.nfs4"), QStringLiteral("/sbin/mount.nfs4")});
    const bool hasSshfs = binaryAvailable(QStringLiteral("sshfs"));
    addCheck(QStringLiteral("multiprotocol"), i18n("Optional NFSv4 & SSHFS Support"),
             (hasNfs || hasSshfs) ? QStringLiteral("ok") : QStringLiteral("warn"),
             i18n("NFSv4: %1 · SSHFS: %2", hasNfs ? i18n("ready") : i18n("not installed"),
                  hasSshfs ? i18n("ready") : i18n("not installed")));

    // 6. Konsole & Plasma Widget tooling
    const bool hasKonsole = binaryAvailable(QStringLiteral("konsole"));
    const bool hasKPackage = binaryAvailable(QStringLiteral("kpackagetool6"));
    addCheck(QStringLiteral("plasma-tools"), i18n("Konsole & Plasma Widget Tooling"),
             (hasKonsole && hasKPackage) ? QStringLiteral("ok") : QStringLiteral("warn"),
             i18n("Konsole: %1 · kpackagetool6: %2", hasKonsole ? i18n("ready") : i18n("missing"),
                  hasKPackage ? i18n("ready") : i18n("missing")));

    m_checks = list;
    m_okCount = ok;
    m_warningCount = warn;
    m_errorCount = err;
    Q_EMIT checksChanged();
}

} // namespace PlasmaQoL
