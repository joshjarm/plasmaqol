// SPDX-License-Identifier: GPL-3.0-or-later

#include "HelperEngine.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QVector>

namespace PlasmaQoL::Helper {

namespace {

constexpr auto kPlasmaQoLMarker = "X-PlasmaQoL-Id=";

struct RollbackEntry {
    QString systemPath; // e.g. "/etc/systemd/system/var-mnt-media.mount"
    QString fullPath;   // prefixed with m_rootDir
    bool existedBefore = false;
    QString backupCopyPath; // non-empty if existedBefore
    mode_t originalMode = 0644;
    bool wasDirectory = false;
};

bool containsControlOrNewline(const QString& value) {
    return std::ranges::any_of(value, [](const QChar ch) { return ch.unicode() < 0x20 || ch.unicode() == 0x7F; });
}

bool encryptCredentialsWithSystemdCreds(const QByteArray& plaintext, bool realRoot, QByteArray& encryptedOut,
                                        QString& errorOut) {
    if (!realRoot) {
#ifdef PLASMAQOL_ENABLE_FAKE_ROOT
        // Deterministic test-only envelope when executing against a fake root directory.
        // Never used in real root execution or hardened release builds.
        encryptedOut = QByteArrayLiteral("PLASMAQOL-FAKE-SYSTEMD-CREDS-AES256GCM\n") + plaintext.toBase64();
        return true;
#else
        errorOut = QStringLiteral("Fake-root credential encryption is disabled in hardened builds");
        return false;
#endif
    }

    const QString bin = QStandardPaths::findExecutable(QStringLiteral("systemd-creds"));
    if (bin.isEmpty()) {
        errorOut = QStringLiteral("systemd-creds is not available on this system; disable credential encryption or "
                                  "install systemd >= 250");
        return false;
    }

    // systemd-creds encrypt uses AES-256-GCM authenticated encryption bound to TPM2 + host key (--with-key=auto),
    // embedding the credential name ("smb") in the authenticated header. Plaintext is piped strictly over stdin.
    QProcess proc;
    proc.start(bin, {
                        QStringLiteral("encrypt"),
                        QStringLiteral("--name=smb"),
                        QStringLiteral("--with-key=auto"),
                        QStringLiteral("-"),
                        QStringLiteral("-"),
                    });
    if (!proc.waitForStarted(5000)) {
        errorOut = QStringLiteral("Failed to start systemd-creds: %1").arg(proc.errorString());
        return false;
    }

    proc.write(plaintext);
    proc.closeWriteChannel();

    if (!proc.waitForFinished(15000)) {
        proc.kill();
        errorOut = QStringLiteral("Timed out while running systemd-creds encrypt");
        return false;
    }

    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        errorOut = QStringLiteral("systemd-creds encrypt failed: %1")
                       .arg(err.isEmpty() ? QStringLiteral("unknown error") : err);
        return false;
    }

    encryptedOut = proc.readAllStandardOutput();
    if (encryptedOut.isEmpty()) {
        errorOut = QStringLiteral("systemd-creds encrypt produced empty output");
        return false;
    }
    return true;
}

bool ensureDirWithMode(const QString& path, mode_t mode, QString& errorOut) {
    QDir dir;
    if (!dir.mkpath(path)) {
        errorOut = QStringLiteral("Failed to create directory: %1").arg(path);
        return false;
    }
    const QByteArray encoded = QFile::encodeName(path);
    if (::chmod(encoded.constData(), mode) != 0) {
        errorOut = QStringLiteral("Failed to set permissions on %1: %2")
                       .arg(path, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }
    return true;
}

// SELinux-safe atomic write: creates temp file inside target directory so it inherits
// the parent directory's SELinux context (e.g. systemd_unit_file_t, etc_t), fsyncs, and renames.
bool atomicWriteFile(const QString& fullPath, const QByteArray& content, mode_t mode, QString& errorOut) {
    const QFileInfo info(fullPath);
    const QString parentDir = info.absolutePath();
    if (!QDir().mkpath(parentDir)) {
        errorOut = QStringLiteral("Failed to create parent directory: %1").arg(parentDir);
        return false;
    }

    QByteArray tmpl = QFile::encodeName(parentDir + QStringLiteral("/.plasmaqol.tmp.XXXXXX"));
    const int fd = ::mkstemp(tmpl.data());
    if (fd < 0) {
        errorOut =
            QStringLiteral("mkstemp failed in %1: %2").arg(parentDir, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }

    qsizetype written = 0;
    while (written < content.size()) {
        const ssize_t n =
            ::write(fd, content.constData() + written, static_cast<std::size_t>(content.size() - written));
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            const int savedErr = errno;
            ::close(fd);
            ::unlink(tmpl.constData());
            errorOut = QStringLiteral("Write failed for %1: %2")
                           .arg(fullPath, QString::fromLocal8Bit(std::strerror(savedErr)));
            return false;
        }
        written += n;
    }

    if (::fchmod(fd, mode) != 0) {
        const int savedErr = errno;
        ::close(fd);
        ::unlink(tmpl.constData());
        errorOut =
            QStringLiteral("fchmod failed for %1: %2").arg(fullPath, QString::fromLocal8Bit(std::strerror(savedErr)));
        return false;
    }

    if (::fsync(fd) != 0) {
        const int savedErr = errno;
        ::close(fd);
        ::unlink(tmpl.constData());
        errorOut =
            QStringLiteral("fsync failed for %1: %2").arg(fullPath, QString::fromLocal8Bit(std::strerror(savedErr)));
        return false;
    }

    ::close(fd);

    const QByteArray destBytes = QFile::encodeName(fullPath);
    if (::rename(tmpl.constData(), destBytes.constData()) != 0) {
        const int savedErr = errno;
        ::unlink(tmpl.constData());
        errorOut =
            QStringLiteral("rename failed for %1: %2").arg(fullPath, QString::fromLocal8Bit(std::strerror(savedErr)));
        return false;
    }
    return true;
}

bool readFileContents(const QString& fullPath, QByteArray& out) {
    QFile f(fullPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    out = f.readAll();
    return true;
}

mode_t readFileMode(const QString& fullPath, mode_t fallback) {
    struct stat st{};
    const QByteArray encoded = QFile::encodeName(fullPath);
    if (::lstat(encoded.constData(), &st) == 0) {
        return st.st_mode & 07777U;
    }
    return fallback;
}

bool runSystemctl(const QStringList& args, QString& errorOut) {
    const QString bin = QStandardPaths::findExecutable(QStringLiteral("systemctl"));
    if (bin.isEmpty()) {
        errorOut = QStringLiteral("systemctl binary not found");
        return false;
    }
    QProcess proc;
    proc.start(bin, args);
    if (!proc.waitForFinished(30000)) {
        proc.kill();
        errorOut = QStringLiteral("systemctl %1 timed out").arg(args.join(QLatin1Char(' ')));
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        errorOut = QStringLiteral("systemctl %1 failed (exit %2): %3")
                       .arg(args.join(QLatin1Char(' ')))
                       .arg(proc.exitCode())
                       .arg(err);
        return false;
    }
    return true;
}

} // namespace

HelperEngine::HelperEngine(const QString& rootDir)
    : m_rootDir(QDir::cleanPath(rootDir.isEmpty() ? QStringLiteral("/") : rootDir)) {}

QString HelperEngine::resolveRootFromEnvironment() {
#ifdef PLASMAQOL_ENABLE_FAKE_ROOT
    const QString envRoot = qEnvironmentVariable("PLASMAQOL_ROOT").trimmed();
    if (!envRoot.isEmpty()) {
        return QDir::cleanPath(envRoot);
    }
#endif
    return QStringLiteral("/");
}

bool HelperEngine::fakeRootSupportEnabled() {
#ifdef PLASMAQOL_ENABLE_FAKE_ROOT
    return true;
#else
    return false;
#endif
}

bool HelperEngine::isValidShareId(const QString& shareId) {
    static const QRegularExpression kPattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$"));
    return kPattern.match(shareId).hasMatch();
}

bool HelperEngine::isValidUnitName(const QString& unitName) {
    if (unitName.isEmpty() || unitName.contains(QLatin1Char('/')) || unitName.contains(QLatin1StringView(".."))) {
        return false;
    }
    static const QRegularExpression kPattern(QStringLiteral("^[A-Za-z0-9_.:\\\\-]+\\.(mount|automount)$"));
    return kPattern.match(unitName).hasMatch();
}

bool HelperEngine::isValidMountPoint(const QString& mountPoint) {
    if (mountPoint.isEmpty() || !mountPoint.startsWith(QLatin1Char('/')) || containsControlOrNewline(mountPoint)) {
        return false;
    }
    if (mountPoint.contains(QLatin1StringView(".."))) {
        return false;
    }
    const QString cleaned = QDir::cleanPath(mountPoint);
    if (cleaned != mountPoint) {
        return false;
    }

    static const QSet<QString> kForbidden = {
        QStringLiteral("/"),     QStringLiteral("/bin"),     QStringLiteral("/boot"), QStringLiteral("/dev"),
        QStringLiteral("/etc"),  QStringLiteral("/home"),    QStringLiteral("/lib"),  QStringLiteral("/lib64"),
        QStringLiteral("/mnt"),  QStringLiteral("/proc"),    QStringLiteral("/root"), QStringLiteral("/run"),
        QStringLiteral("/sbin"), QStringLiteral("/sys"),     QStringLiteral("/tmp"),  QStringLiteral("/usr"),
        QStringLiteral("/var"),  QStringLiteral("/var/mnt"),
    };
    if (kForbidden.contains(cleaned)) {
        return false;
    }
    if (cleaned.startsWith(QLatin1StringView("/etc/")) || cleaned.startsWith(QLatin1StringView("/usr/")) ||
        cleaned.startsWith(QLatin1StringView("/proc/")) || cleaned.startsWith(QLatin1StringView("/sys/")) ||
        cleaned.startsWith(QLatin1StringView("/dev/")) || cleaned.startsWith(QLatin1StringView("/boot/"))) {
        return false;
    }
    return true;
}

bool HelperEngine::isValidBackupId(const QString& backupId) {
    static const QRegularExpression kPattern(QStringLiteral("^[0-9]{8}T[0-9]{6}Z(-[0-9a-zA-Z]{1,12})?$"));
    return kPattern.match(backupId).hasMatch();
}

QString HelperEngine::generatePolkitRuleContent(const QStringList& validatedUnits) {
    QStringList quotedUnits;
    quotedUnits.reserve(validatedUnits.size());
    for (const QString& unit : validatedUnits) {
        QString escaped = unit;
        escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        quotedUnits.append(QStringLiteral("        \"%1\"").arg(escaped));
    }

    return QStringLiteral("// Managed by PlasmaQoL. Do not edit by hand — regenerated automatically.\n"
                          "// Allows active local wheel sessions to start/stop ONLY PlasmaQoL-managed mount units.\n"
                          "polkit.addRule(function(action, subject) {\n"
                          "    if (action.id !== \"org.freedesktop.systemd1.manage-units\") {\n"
                          "        return;\n"
                          "    }\n"
                          "    if (!subject.local || !subject.active || !subject.isInGroup(\"wheel\")) {\n"
                          "        return;\n"
                          "    }\n"
                          "    var verb = action.lookup(\"verb\");\n"
                          "    if (verb !== \"start\" && verb !== \"stop\" && verb !== \"restart\") {\n"
                          "        return;\n"
                          "    }\n"
                          "    var allowedUnits = [\n"
                          "%1\n"
                          "    ];\n"
                          "    var unit = action.lookup(\"unit\");\n"
                          "    if (allowedUnits.indexOf(unit) !== -1) {\n"
                          "        return polkit.Result.YES;\n"
                          "    }\n"
                          "});\n")
        .arg(quotedUnits.join(QStringLiteral(",\n")));
}

QJsonObject HelperEngine::makeError(const QString& message) {
    return {
        {QStringLiteral("ok"), false},
        {QStringLiteral("version"), kProtocolVersion},
        {QStringLiteral("error"), message},
    };
}

QString HelperEngine::joinRoot(const QString& absoluteSystemPath) const {
    if (isRealRoot()) {
        return absoluteSystemPath;
    }
    QString rel = absoluteSystemPath;
    while (rel.startsWith(QLatin1Char('/'))) {
        rel.remove(0, 1);
    }
    return QDir(m_rootDir).filePath(rel);
}

bool HelperEngine::isRealRoot() const {
    return m_rootDir == QLatin1StringView("/");
}

ExecutionResult HelperEngine::executeTransaction(const QByteArray& rawJson) const {
    const QFileInfo rootInfo(m_rootDir);
    if (!rootInfo.isAbsolute() || !rootInfo.exists() || !rootInfo.isDir()) {
        return {
            .ok = false,
            .payload = makeError(QStringLiteral("Invalid root directory: %1").arg(m_rootDir)),
        };
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return {
            .ok = false,
            .payload = makeError(QStringLiteral("Invalid transaction JSON: %1").arg(parseError.errorString())),
        };
    }

    const QJsonObject rootObj = doc.object();
    const QJsonValue versionVal = rootObj.value(QStringLiteral("version"));
    if (!versionVal.isDouble() || versionVal.toInt(-1) != kProtocolVersion) {
        return {.ok = false, .payload = makeError(QStringLiteral("Unsupported transaction protocol version"))};
    }

    const QString txDescription = rootObj.value(QStringLiteral("description")).toString();
    const QJsonValue opsVal = rootObj.value(QStringLiteral("ops"));
    if (!opsVal.isArray()) {
        return {.ok = false, .payload = makeError(QStringLiteral("Transaction must include an 'ops' array"))};
    }

    const QJsonArray ops = opsVal.toArray();
    if (ops.isEmpty()) {
        return {.ok = false, .payload = makeError(QStringLiteral("Transaction 'ops' array must not be empty"))};
    }

    // Phase 1: Independently validate EVERY operation before mutating any state.
    bool mutatesFiles = false;
    for (int i = 0; i < ops.size(); ++i) {
        if (!ops.at(i).isObject()) {
            return {.ok = false, .payload = makeError(QStringLiteral("Operation %1 is not a JSON object").arg(i))};
        }
        const QJsonObject opObj = ops.at(i).toObject();
        const QString opName = opObj.value(QStringLiteral("op")).toString();

        if (opName == QLatin1StringView("ping")) {
            continue;
        }
        if (opName == QLatin1StringView("write_share_meta")) {
            mutatesFiles = true;
            if (!isValidShareId(opObj.value(QStringLiteral("shareId")).toString()) ||
                !opObj.value(QStringLiteral("data")).isObject()) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid write_share_meta parameters"))};
            }
            const QJsonObject dataObj = opObj.value(QStringLiteral("data")).toObject();
            if (dataObj.contains(QStringLiteral("password")) ||
                dataObj.value(QStringLiteral("auth")).toObject().contains(QStringLiteral("password"))) {
                return {.ok = false,
                        .payload = makeError(QStringLiteral("Secrets must not be stored in shares.d JSON"))};
            }
        } else if (opName == QLatin1StringView("remove_share_meta") ||
                   opName == QLatin1StringView("remove_credentials")) {
            mutatesFiles = true;
            if (!isValidShareId(opObj.value(QStringLiteral("shareId")).toString())) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid shareId in %1").arg(opName))};
            }
        } else if (opName == QLatin1StringView("write_credentials")) {
            mutatesFiles = true;
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            const QString username = opObj.value(QStringLiteral("username")).toString();
            const QString password = opObj.value(QStringLiteral("password")).toString();
            const QString domain = opObj.value(QStringLiteral("domain")).toString();
            if (!isValidShareId(shareId) || username.isEmpty() || containsControlOrNewline(username) ||
                containsControlOrNewline(password) || containsControlOrNewline(domain)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid credentials payload"))};
            }
        } else if (opName == QLatin1StringView("write_unit")) {
            mutatesFiles = true;
            const QString unit = opObj.value(QStringLiteral("unit")).toString();
            const QString content = opObj.value(QStringLiteral("content")).toString();
            if (!isValidUnitName(unit) || !content.contains(QLatin1StringView("[Unit]")) ||
                !content.contains(QLatin1StringView(kPlasmaQoLMarker))) {
                return {.ok = false,
                        .payload =
                            makeError(QStringLiteral("Invalid unit name or missing PlasmaQoL ownership marker"))};
            }
            const QString unitFullPath = joinRoot(QStringLiteral("/etc/systemd/system/%1").arg(unit));
            if (QFileInfo::exists(unitFullPath)) {
                QByteArray existing;
                if (!readFileContents(unitFullPath, existing) || !existing.contains(kPlasmaQoLMarker)) {
                    return {.ok = false,
                            .payload =
                                makeError(QStringLiteral("Refusing to overwrite non-PlasmaQoL unit: %1").arg(unit))};
                }
            }
        } else if (opName == QLatin1StringView("remove_unit")) {
            mutatesFiles = true;
            const QString unit = opObj.value(QStringLiteral("unit")).toString();
            if (!isValidUnitName(unit)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid unit name in remove_unit"))};
            }
            const QString unitFullPath = joinRoot(QStringLiteral("/etc/systemd/system/%1").arg(unit));
            if (QFileInfo::exists(unitFullPath)) {
                QByteArray existing;
                if (!readFileContents(unitFullPath, existing) || !existing.contains(kPlasmaQoLMarker)) {
                    return {.ok = false,
                            .payload =
                                makeError(QStringLiteral("Refusing to remove non-PlasmaQoL unit: %1").arg(unit))};
                }
            }
        } else if (opName == QLatin1StringView("ensure_mount_dir") ||
                   opName == QLatin1StringView("remove_mount_dir_if_empty")) {
            const QString path = opObj.value(QStringLiteral("path")).toString();
            if (!isValidMountPoint(path)) {
                return {.ok = false,
                        .payload = makeError(QStringLiteral("Invalid or forbidden mount point: %1").arg(path))};
            }
        } else if (opName == QLatin1StringView("daemon_reload")) {
            continue;
        } else if (opName == QLatin1StringView("enable") || opName == QLatin1StringView("disable") ||
                   opName == QLatin1StringView("start") || opName == QLatin1StringView("stop")) {
            const QString unit = opObj.value(QStringLiteral("unit")).toString();
            if (!isValidUnitName(unit)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid unit name in %1").arg(opName))};
            }
        } else if (opName == QLatin1StringView("comment_fstab_line")) {
            mutatesFiles = true;
            const int lineNo = opObj.value(QStringLiteral("lineNumber")).toInt(0);
            const QString expected = opObj.value(QStringLiteral("expectedLine")).toString().trimmed();
            if (lineNo <= 0 || expected.isEmpty() || containsControlOrNewline(expected)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid comment_fstab_line parameters"))};
            }
        } else if (opName == QLatin1StringView("write_polkit_rule")) {
            mutatesFiles = true;
            if (!opObj.value(QStringLiteral("units")).isArray()) {
                return {.ok = false,
                        .payload = makeError(QStringLiteral("write_polkit_rule requires a 'units' array"))};
            }
            const QJsonArray units = opObj.value(QStringLiteral("units")).toArray();
            for (const auto& u : units) {
                if (!u.isString() || !isValidUnitName(u.toString())) {
                    return {.ok = false, .payload = makeError(QStringLiteral("Invalid unit in write_polkit_rule"))};
                }
            }
        } else if (opName == QLatin1StringView("remove_polkit_rule")) {
            mutatesFiles = true;
        } else if (opName == QLatin1StringView("restore_backup")) {
            mutatesFiles = true;
            const QString backupId = opObj.value(QStringLiteral("backupId")).toString();
            if (!isValidBackupId(backupId)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid backupId: %1").arg(backupId))};
            }
            const QString manifestPath =
                joinRoot(QStringLiteral("/etc/plasmaqol/backups/%1/manifest.json").arg(backupId));
            if (!QFileInfo::exists(manifestPath)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Backup not found: %1").arg(backupId))};
            }
        } else {
            return {.ok = false, .payload = makeError(QStringLiteral("Unsupported operation: %1").arg(opName))};
        }
    }

    // Prepare backup directory for file-mutating transactions
    QString backupId;
    QString backupDir;
    QString backupFilesDir;
    if (mutatesFiles) {
        const QString baseTs = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'"));
        backupId = baseTs;
        const QString backupsRoot = joinRoot(QStringLiteral("/etc/plasmaqol/backups"));
        QString dirErr;
        // Backups metadata dir is 0755 so the unprivileged GUI can list manifests;
        // the `files/` subdir containing actual file copies (including .cred backups) is strictly 0700!
        if (!ensureDirWithMode(backupsRoot, 0755, dirErr)) {
            return {.ok = false, .payload = makeError(dirErr)};
        }
        int suffix = 0;
        while (QFileInfo::exists(QDir(backupsRoot).filePath(backupId))) {
            ++suffix;
            backupId = QStringLiteral("%1-%2").arg(baseTs).arg(suffix);
        }
        backupDir = QDir(backupsRoot).filePath(backupId);
        backupFilesDir = QDir(backupDir).filePath(QStringLiteral("files"));
        if (!ensureDirWithMode(backupDir, 0755, dirErr) || !ensureDirWithMode(backupFilesDir, 0700, dirErr)) {
            return {.ok = false, .payload = makeError(dirErr)};
        }
    }

    QVector<RollbackEntry> rollbackLog;
    QSet<QString> alreadyTracked;

    auto recordBeforeMutation = [&](const QString& systemPath, QString& errOut) -> bool {
        if (alreadyTracked.contains(systemPath)) {
            return true;
        }
        alreadyTracked.insert(systemPath);

        const QString fullPath = joinRoot(systemPath);
        RollbackEntry entry;
        entry.systemPath = systemPath;
        entry.fullPath = fullPath;
        entry.existedBefore = QFileInfo::exists(fullPath);

        if (entry.existedBefore) {
            entry.originalMode = readFileMode(fullPath, 0644);
            QString rel = systemPath;
            while (rel.startsWith(QLatin1Char('/'))) {
                rel.remove(0, 1);
            }
            entry.backupCopyPath = QDir(backupFilesDir).filePath(rel);
            QByteArray existingBytes;
            if (!readFileContents(fullPath, existingBytes)) {
                errOut = QStringLiteral("Failed to back up existing file: %1").arg(systemPath);
                return false;
            }
            if (!atomicWriteFile(entry.backupCopyPath, existingBytes, entry.originalMode, errOut)) {
                return false;
            }
        }
        rollbackLog.push_back(entry);
        return true;
    };

    auto performRollback = [&] {
        for (int i = static_cast<int>(rollbackLog.size()) - 1; i >= 0; --i) {
            const RollbackEntry& entry = rollbackLog.at(i);
            if (entry.wasDirectory) {
                if (!entry.existedBefore) {
                    QDir().rmdir(entry.fullPath);
                }
                continue;
            }
            if (entry.existedBefore) {
                QByteArray original;
                QString ignoredErr;
                if (readFileContents(entry.backupCopyPath, original)) {
                    atomicWriteFile(entry.fullPath, original, entry.originalMode, ignoredErr);
                }
            } else {
                QFile::remove(entry.fullPath);
            }
        }
        if (isRealRoot()) {
            QString ignored;
            runSystemctl({QStringLiteral("daemon-reload")}, ignored);
        }
    };

    // Phase 2: Execute validated operations with automatic rollback on any failure.
    QJsonArray results;
    for (const auto& opVal : ops) {
        const QJsonObject opObj = opVal.toObject();
        const QString opName = opObj.value(QStringLiteral("op")).toString();
        QString opErr;

        if (opName == QLatin1StringView("ping")) {
            results.append(QJsonObject{
                {QStringLiteral("op"), QStringLiteral("ping")},
                {QStringLiteral("status"), QStringLiteral("ok")},
                {QStringLiteral("root"), m_rootDir},
                {QStringLiteral("fakeRootEnabled"), fakeRootSupportEnabled()},
            });
            continue;
        }

        if (opName == QLatin1StringView("write_share_meta")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            const QString sysPath = QStringLiteral("/etc/plasmaqol/shares.d/%1.json").arg(shareId);
            if (!ensureDirWithMode(joinRoot(QStringLiteral("/etc/plasmaqol/shares.d")), 0755, opErr) ||
                !recordBeforeMutation(sysPath, opErr) ||
                !atomicWriteFile(
                    joinRoot(sysPath),
                    QJsonDocument(opObj.value(QStringLiteral("data")).toObject()).toJson(QJsonDocument::Indented), 0644,
                    opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("remove_share_meta")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            const QString sysPath = QStringLiteral("/etc/plasmaqol/shares.d/%1.json").arg(shareId);
            if (!recordBeforeMutation(sysPath, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            const QString fullPath = joinRoot(sysPath);
            if (QFileInfo::exists(fullPath) && !QFile::remove(fullPath)) {
                performRollback();
                return {.ok = false, .payload = makeError(QStringLiteral("Failed to remove %1").arg(sysPath))};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("write_credentials")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            const bool encrypted = opObj.value(QStringLiteral("encrypted")).toBool(false);
            const QString plainSysPath = QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(shareId);
            const QString encSysPath = QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(shareId);
            const QString targetSysPath = encrypted ? encSysPath : plainSysPath;
            const QString staleSysPath = encrypted ? plainSysPath : encSysPath;

            if (!ensureDirWithMode(joinRoot(QStringLiteral("/etc/plasmaqol/credentials")), 0700, opErr) ||
                !recordBeforeMutation(targetSysPath, opErr) || !recordBeforeMutation(staleSysPath, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            QString credText = QStringLiteral("username=%1\npassword=%2\n")
                                   .arg(opObj.value(QStringLiteral("username")).toString(),
                                        opObj.value(QStringLiteral("password")).toString());
            const QString domain = opObj.value(QStringLiteral("domain")).toString();
            if (!domain.isEmpty()) {
                credText.append(QStringLiteral("domain=%1\n").arg(domain));
            }

            QByteArray payload = credText.toUtf8();
            if (encrypted) {
                QByteArray cipherBytes;
                if (!encryptCredentialsWithSystemdCreds(payload, isRealRoot(), cipherBytes, opErr)) {
                    performRollback();
                    return {.ok = false, .payload = makeError(opErr)};
                }
                payload = std::move(cipherBytes);
            }

            if (!atomicWriteFile(joinRoot(targetSysPath), payload, 0600, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            const QString staleFullPath = joinRoot(staleSysPath);
            if (QFileInfo::exists(staleFullPath) && !QFile::remove(staleFullPath)) {
                performRollback();
                return {.ok = false,
                        .payload = makeError(QStringLiteral("Failed to remove stale %1").arg(staleSysPath))};
            }
            results.append(QJsonObject{
                {QStringLiteral("op"), opName},
                {QStringLiteral("status"), QStringLiteral("ok")},
                {QStringLiteral("encrypted"), encrypted},
            });
        } else if (opName == QLatin1StringView("remove_credentials")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            const QStringList paths = {
                QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(shareId),
                QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(shareId),
            };
            for (const QString& sysPath : paths) {
                if (!recordBeforeMutation(sysPath, opErr)) {
                    performRollback();
                    return {.ok = false, .payload = makeError(opErr)};
                }
                const QString fullPath = joinRoot(sysPath);
                if (QFileInfo::exists(fullPath) && !QFile::remove(fullPath)) {
                    performRollback();
                    return {.ok = false, .payload = makeError(QStringLiteral("Failed to remove %1").arg(sysPath))};
                }
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("write_unit")) {
            const QString unit = opObj.value(QStringLiteral("unit")).toString();
            const QString sysPath = QStringLiteral("/etc/systemd/system/%1").arg(unit);
            if (!recordBeforeMutation(sysPath, opErr) ||
                !atomicWriteFile(joinRoot(sysPath), opObj.value(QStringLiteral("content")).toString().toUtf8(), 0644,
                                 opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("remove_unit")) {
            const QString unit = opObj.value(QStringLiteral("unit")).toString();
            const QString sysPath = QStringLiteral("/etc/systemd/system/%1").arg(unit);
            if (!recordBeforeMutation(sysPath, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            const QString fullPath = joinRoot(sysPath);
            if (QFileInfo::exists(fullPath) && !QFile::remove(fullPath)) {
                performRollback();
                return {.ok = false, .payload = makeError(QStringLiteral("Failed to remove %1").arg(sysPath))};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("ensure_mount_dir")) {
            const QString sysPath = opObj.value(QStringLiteral("path")).toString();
            const QString fullPath = joinRoot(sysPath);
            const bool existed = QFileInfo::exists(fullPath);
            if (!existed) {
                if (!QDir().mkpath(fullPath)) {
                    performRollback();
                    return {.ok = false,
                            .payload = makeError(QStringLiteral("Failed to create mount point: %1").arg(sysPath))};
                }
                rollbackLog.push_back(RollbackEntry{
                    .systemPath = sysPath,
                    .fullPath = fullPath,
                    .existedBefore = false,
                    .backupCopyPath = {},
                    .originalMode = 0755,
                    .wasDirectory = true,
                });
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("remove_mount_dir_if_empty")) {
            const QString sysPath = opObj.value(QStringLiteral("path")).toString();
            const QString fullPath = joinRoot(sysPath);
            // Safe by design: ONLY removes directory if completely empty (never rm -rf).
            if (QFileInfo(fullPath).isDir()) {
                QDir().rmdir(fullPath);
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("comment_fstab_line")) {
            const QString sysPath = QStringLiteral("/etc/fstab");
            const QString fullPath = joinRoot(sysPath);
            QByteArray raw;
            if (!readFileContents(fullPath, raw)) {
                performRollback();
                return {.ok = false, .payload = makeError(QStringLiteral("Could not read /etc/fstab"))};
            }
            QStringList lines = QString::fromUtf8(raw).split(QLatin1Char('\n'));
            const int idx = opObj.value(QStringLiteral("lineNumber")).toInt() - 1;
            const QString expected = opObj.value(QStringLiteral("expectedLine")).toString().trimmed();
            if (idx < 0 || idx >= lines.size() || lines.at(idx).trimmed() != expected) {
                performRollback();
                return {.ok = false,
                        .payload = makeError(
                            QStringLiteral("/etc/fstab line %1 no longer matches expected entry").arg(idx + 1))};
            }
            const QString dateStr =
                opObj.value(QStringLiteral("markerDate"))
                    .toString(QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-dd")));
            lines[idx] = QStringLiteral("# moved to PlasmaQoL %1\n# %2").arg(dateStr, lines.at(idx));
            if (!recordBeforeMutation(sysPath, opErr) ||
                !atomicWriteFile(fullPath, lines.join(QLatin1Char('\n')).toUtf8(), 0644, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("write_polkit_rule")) {
            const QString sysPath = QStringLiteral("/etc/polkit-1/rules.d/50-plasmaqol.rules");
            QStringList units;
            for (const auto& u : opObj.value(QStringLiteral("units")).toArray()) {
                units.append(u.toString());
            }
            const QString ruleContent = generatePolkitRuleContent(units);
            if (!recordBeforeMutation(sysPath, opErr) ||
                !atomicWriteFile(joinRoot(sysPath), ruleContent.toUtf8(), 0644, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("remove_polkit_rule")) {
            const QString sysPath = QStringLiteral("/etc/polkit-1/rules.d/50-plasmaqol.rules");
            if (!recordBeforeMutation(sysPath, opErr)) {
                performRollback();
                return {.ok = false, .payload = makeError(opErr)};
            }
            const QString fullPath = joinRoot(sysPath);
            if (QFileInfo::exists(fullPath) && !QFile::remove(fullPath)) {
                performRollback();
                return {.ok = false, .payload = makeError(QStringLiteral("Failed to remove %1").arg(sysPath))};
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("restore_backup")) {
            const QString targetBackupId = opObj.value(QStringLiteral("backupId")).toString();
            const QString targetDir = joinRoot(QStringLiteral("/etc/plasmaqol/backups/%1").arg(targetBackupId));
            QByteArray manifestBytes;
            if (!readFileContents(QDir(targetDir).filePath(QStringLiteral("manifest.json")), manifestBytes)) {
                performRollback();
                return {.ok = false, .payload = makeError(QStringLiteral("Could not read backup manifest"))};
            }
            const QJsonDocument mDoc = QJsonDocument::fromJson(manifestBytes);
            const QJsonArray filesArr = mDoc.object().value(QStringLiteral("files")).toArray();
            for (const auto& fVal : filesArr) {
                const QJsonObject fObj = fVal.toObject();
                const QString sysPath = fObj.value(QStringLiteral("path")).toString();
                const bool existedBefore = fObj.value(QStringLiteral("existedBefore")).toBool(false);
                const auto mode = static_cast<mode_t>(fObj.value(QStringLiteral("mode")).toInt(0644));
                if (!sysPath.startsWith(QLatin1StringView("/etc/")) || sysPath.contains(QLatin1StringView(".."))) {
                    performRollback();
                    return {.ok = false, .payload = makeError(QStringLiteral("Invalid path in backup manifest"))};
                }
                if (!recordBeforeMutation(sysPath, opErr)) {
                    performRollback();
                    return {.ok = false, .payload = makeError(opErr)};
                }
                if (existedBefore) {
                    QString rel = sysPath;
                    while (rel.startsWith(QLatin1Char('/'))) {
                        rel.remove(0, 1);
                    }
                    const QString srcCopy = QDir(targetDir).filePath(QStringLiteral("files/") + rel);
                    QByteArray restoredBytes;
                    if (!readFileContents(srcCopy, restoredBytes) ||
                        !atomicWriteFile(joinRoot(sysPath), restoredBytes, mode, opErr)) {
                        performRollback();
                        return {.ok = false,
                                .payload = makeError(
                                    opErr.isEmpty() ? QStringLiteral("Failed to restore %1").arg(sysPath) : opErr)};
                    }
                } else {
                    QFile::remove(joinRoot(sysPath));
                }
            }
            results.append(
                QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
        } else if (opName == QLatin1StringView("daemon_reload") || opName == QLatin1StringView("enable") ||
                   opName == QLatin1StringView("disable") || opName == QLatin1StringView("start") ||
                   opName == QLatin1StringView("stop")) {
            if (!isRealRoot()) {
                results.append(QJsonObject{{QStringLiteral("op"), opName},
                                           {QStringLiteral("status"), QStringLiteral("simulated")}});
            } else {
                QStringList args;
                if (opName == QLatin1StringView("daemon_reload")) {
                    args = {QStringLiteral("daemon-reload")};
                } else {
                    args = {opName, opObj.value(QStringLiteral("unit")).toString()};
                }
                if (!runSystemctl(args, opErr)) {
                    performRollback();
                    return {.ok = false, .payload = makeError(opErr)};
                }
                results.append(
                    QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
            }
        }
    }

    // Write backup manifest for successful file-mutating transactions
    if (mutatesFiles && !rollbackLog.isEmpty()) {
        QJsonArray filesArr;
        for (const RollbackEntry& entry : rollbackLog) {
            if (entry.wasDirectory) {
                continue;
            }
            filesArr.append(QJsonObject{
                {QStringLiteral("path"), entry.systemPath},
                {QStringLiteral("existedBefore"), entry.existedBefore},
                {QStringLiteral("mode"), static_cast<int>(entry.originalMode)},
            });
        }
        const QJsonObject manifest{
            {QStringLiteral("id"), backupId},
            {QStringLiteral("timestampUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
            {QStringLiteral("description"), txDescription},
            {QStringLiteral("files"), filesArr},
        };
        QString manifestErr;
        atomicWriteFile(QDir(backupDir).filePath(QStringLiteral("manifest.json")),
                        QJsonDocument(manifest).toJson(QJsonDocument::Indented), 0644, manifestErr);
    }

    QJsonObject payload{
        {QStringLiteral("ok"), true},
        {QStringLiteral("version"), kProtocolVersion},
        {QStringLiteral("results"), results},
    };
    if (!backupId.isEmpty()) {
        payload.insert(QStringLiteral("backupId"), backupId);
    }
    return {.ok = true, .payload = payload};
}

} // namespace PlasmaQoL::Helper
