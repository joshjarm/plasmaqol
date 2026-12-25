// SPDX-License-Identifier: GPL-3.0-or-later

#include "HelperEngine.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <ranges>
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
#include <QVector>

namespace PlasmaQoL::Helper {

namespace {

constexpr auto kPlasmaQoLMarker = "X-PlasmaQoL-Id=";
// Accounts from a domain (Active Directory, FreeIPA) have IDs far above 65534.
constexpr qint64 kMaxAccountId = std::numeric_limits<int>::max();
constexpr QLatin1StringView kUnitDir("/etc/systemd/system/");
constexpr QLatin1StringView kPolkitRulePath("/etc/polkit-1/rules.d/50-plasmaqol.rules");
// Only root may look into rules.d, so this file tells the application that the rule is there.
constexpr QLatin1StringView kPasswordlessMarkerPath("/etc/plasmaqol/passwordless");
constexpr int kSystemctlTimeoutMs = 30000;
// A share may wait up to 300 seconds for its server, and systemd stops waiting by itself after that.
constexpr int kUnitJobTimeoutMs = 330000;

struct RollbackEntry {
    QString systemPath; // e.g. "/etc/systemd/system/var-mnt-media.mount"
    QString fullPath;   // prefixed with m_rootDir
    bool existedBefore = false;
    QString backupCopyPath; // non-empty if existedBefore
    mode_t originalMode = 0644;
    bool wasDirectory = false;
    int uid = -1; // owner of a removed directory
    int gid = -1;
};

// Units whose state the request changed, so that a failure can put them back.
struct UnitChanges {
    QStringList started;
    QStringList stopped;
    QStringList enabled;
    QStringList disabled;
};

void secureZeroBytes(QByteArray& buf) {
    if (!buf.isEmpty()) {
        ::explicit_bzero(buf.data(), static_cast<std::size_t>(buf.size()));
    }
    buf.clear();
}

void secureZeroString(QString& str) {
    if (!str.isEmpty()) {
        ::explicit_bzero(str.data(), static_cast<std::size_t>(str.size()) * sizeof(QChar));
    }
    str.clear();
}

bool containsControlOrNewline(const QString& value) {
    return std::ranges::any_of(value, [](const QChar ch) { return ch.unicode() < 0x20 || ch.unicode() == 0x7F; });
}

// Fields in /etc/fstab are often separated by tabs.
bool isSingleFstabLine(const QString& line) {
    return !containsControlOrNewline(QString(line).replace(QLatin1Char('\t'), QLatin1Char(' ')));
}

QString findTrustedSystemBinary(const QString& name) {
    QString usrBin = QStringLiteral("/usr/bin/") + name;
    if (QFileInfo(usrBin).isExecutable()) {
        return usrBin;
    }
    QString bin = QStringLiteral("/bin/") + name;
    if (QFileInfo(bin).isExecutable()) {
        return bin;
    }
    return {};
}

bool isUnescapedUnitChar(unsigned char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == ':' ||
           ch == '.';
}

void appendHexEscaped(QString& out, unsigned char byte) {
    static constexpr char kHex[] = "0123456789abcdef";
    const auto val = static_cast<unsigned int>(byte);
    out.append(QStringLiteral("\\x"));
    out.append(QLatin1Char(kHex[(val >> 4U) & 0x0FU]));
    out.append(QLatin1Char(kHex[val & 0x0FU]));
}

QString systemdEscapePathHelper(const QString& path) {
    QString cleaned = QDir::cleanPath(path.trimmed());
    while (cleaned.startsWith(QLatin1Char('/'))) {
        cleaned.remove(0, 1);
    }
    while (cleaned.endsWith(QLatin1Char('/'))) {
        cleaned.chop(1);
    }
    if (cleaned.isEmpty()) {
        return QStringLiteral("-");
    }

    const QByteArray utf8 = cleaned.toUtf8();
    QString result;
    result.reserve(utf8.size() * 2);
    for (qsizetype i = 0; i < utf8.size(); ++i) {
        const auto ch = static_cast<unsigned char>(utf8.at(i));
        if (ch == '/') {
            result.append(QLatin1Char('-'));
        } else if (i == 0 && ch == '.') {
            appendHexEscaped(result, ch);
        } else if (isUnescapedUnitChar(ch)) {
            result.append(QLatin1Char(static_cast<char>(ch)));
        } else {
            appendHexEscaped(result, ch);
        }
    }
    return result;
}

QString systemdEscapeSpecifiersHelper(const QString& value) {
    QString escaped = value;
    escaped.replace(QLatin1Char('%'), QStringLiteral("%%"));
    return escaped;
}

const QSet<QString>& allowedExtraOptionKeys() {
    static const QSet<QString> kAllowed = {
        QStringLiteral("actimeo"),       QStringLiteral("acdirmax"),      QStringLiteral("acregmax"),
        QStringLiteral("bsize"),         QStringLiteral("closetimeo"),    QStringLiteral("cifsacl"),
        QStringLiteral("dynperm"),       QStringLiteral("echo_interval"), QStringLiteral("forcegid"),
        QStringLiteral("forceuid"),      QStringLiteral("fsc"),           QStringLiteral("handlecache"),
        QStringLiteral("hard"),          QStringLiteral("idsfromsid"),    QStringLiteral("mapchars"),
        QStringLiteral("mfsymlinks"),    QStringLiteral("multichannel"),  QStringLiteral("max_channels"),
        QStringLiteral("netbiosname"),   QStringLiteral("noautotune"),    QStringLiteral("nobrl"),
        QStringLiteral("noatime"),       QStringLiteral("nodev"),         QStringLiteral("noexec"),
        QStringLiteral("nosuid"),        QStringLiteral("relatime"),      QStringLiteral("nocase"),
        QStringLiteral("nohandlecache"), QStringLiteral("nolease"),       QStringLiteral("nolock"),
        QStringLiteral("nomapchars"),    QStringLiteral("noperm"),        QStringLiteral("noposix"),
        QStringLiteral("noserverino"),   QStringLiteral("nosharesock"),   QStringLiteral("nostrictsync"),
        QStringLiteral("nouser_xattr"),  QStringLiteral("port"),          QStringLiteral("posix"),
        QStringLiteral("rsize"),         QStringLiteral("sec"),           QStringLiteral("serverino"),
        QStringLiteral("sfu"),           QStringLiteral("sign"),          QStringLiteral("soft"),
        QStringLiteral("strictsync"),    QStringLiteral("unix"),          QStringLiteral("wsize"),
    };
    return kAllowed;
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

    const QString bin = findTrustedSystemBinary(QStringLiteral("systemd-creds"));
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

// Symlink-safe directory creation under rootDir: traverses every path component with
// O_DIRECTORY | O_NOFOLLOW so an unprivileged user cannot redirect root mkdir/chown via symlinks.
bool ensureMountDirNoFollow(const QString& rootDir, const QString& sysPath, int uid, int gid, bool realRoot,
                            QStringList& createdDirsOut, QString& errorOut, mode_t mode = 0755) {
    const QByteArray rootBytes = QFile::encodeName(rootDir);
    int dirFd = ::open(rootBytes.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dirFd < 0) {
        errorOut = QStringLiteral("Failed to open root directory %1: %2")
                       .arg(rootDir, QString::fromLocal8Bit(std::strerror(errno)));
        return false;
    }

    const QStringList parts = sysPath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString currentFull = rootDir;
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const QString& part = parts.at(i);
        const QByteArray partBytes = QFile::encodeName(part);
        currentFull = QDir(currentFull).filePath(part);

        int nextFd = ::openat(dirFd, partBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (nextFd < 0) {
            if (errno == ELOOP || errno == ENOTDIR) {
                ::close(dirFd);
                errorOut =
                    QStringLiteral("Refusing to follow symlink or non-directory in mount point path: %1").arg(sysPath);
                return false;
            }
            if (errno != ENOENT) {
                const int savedErr = errno;
                ::close(dirFd);
                errorOut = QStringLiteral("Failed to inspect %1: %2")
                               .arg(sysPath, QString::fromLocal8Bit(std::strerror(savedErr)));
                return false;
            }
            if (::mkdirat(dirFd, partBytes.constData(), 0755) != 0) {
                const int savedErr = errno;
                ::close(dirFd);
                errorOut = QStringLiteral("Failed to create mount point %1: %2")
                               .arg(sysPath, QString::fromLocal8Bit(std::strerror(savedErr)));
                return false;
            }
            nextFd = ::openat(dirFd, partBytes.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
            if (nextFd < 0) {
                const int savedErr = errno;
                ::close(dirFd);
                errorOut = QStringLiteral("Failed to open newly created mount point %1: %2")
                               .arg(sysPath, QString::fromLocal8Bit(std::strerror(savedErr)));
                return false;
            }
            createdDirsOut.append(currentFull);
            const bool isLast = i == parts.size() - 1;
            if ((isLast && mode != 0755 && ::fchmod(nextFd, mode) != 0) ||
                (realRoot && isLast && uid >= 0 && gid >= 0 &&
                 ::fchown(nextFd, static_cast<uid_t>(uid), static_cast<gid_t>(gid)) != 0)) {
                const int savedErr = errno;
                ::close(nextFd);
                ::close(dirFd);
                errorOut = QStringLiteral("Failed to set ownership or permissions on %1: %2")
                               .arg(sysPath, QString::fromLocal8Bit(std::strerror(savedErr)));
                return false;
            }
        }
        ::close(dirFd);
        dirFd = nextFd;
    }

    ::close(dirFd);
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

// An empty path means that this helper works on a fake root folder, without a systemd of its own.
bool runSystemctl(const QString& bin, const QStringList& args, QString& errorOut, int timeoutMs = kSystemctlTimeoutMs) {
    if (bin.isEmpty()) {
        errorOut = QStringLiteral("systemctl binary not found in /usr/bin or /bin");
        return false;
    }
    QProcess proc;
    proc.start(bin, args);
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        proc.waitForFinished(1000);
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

bool systemctlAgrees(const QString& bin, const QString& question, const QString& unit) {
    QString ignored;
    return runSystemctl(bin, {question, QStringLiteral("--quiet"), unit}, ignored);
}

bool unitFileIsMissing(const QString& bin, const QString& unit) {
    QProcess proc;
    proc.start(bin, {QStringLiteral("show"), QStringLiteral("--property=LoadState"), QStringLiteral("--value"), unit});
    return proc.waitForFinished(kSystemctlTimeoutMs) && proc.readAllStandardOutput().trimmed() == "not-found";
}

// Starts, stops, enables or disables a unit and notes what that changed.
bool changeUnit(const QString& bin, const QString& verb, const QString& unit, UnitChanges& changes, QString& errorOut) {
    const bool isRunState = verb == QLatin1StringView("start") || verb == QLatin1StringView("stop");
    const bool isOn = verb == QLatin1StringView("start") || verb == QLatin1StringView("enable");
    const bool wasOn =
        systemctlAgrees(bin, isRunState ? QStringLiteral("is-active") : QStringLiteral("is-enabled"), unit);
    // Someone may have deleted the unit by hand. It must stay possible to remove its share.
    if (!isOn && !wasOn && unitFileIsMissing(bin, unit)) {
        return true;
    }
    if (isOn != wasOn) {
        QStringList& runState = isOn ? changes.started : changes.stopped;
        QStringList& bootState = isOn ? changes.enabled : changes.disabled;
        (isRunState ? runState : bootState).append(unit);
    }
    return runSystemctl(bin, {verb, unit}, errorOut, isRunState ? kUnitJobTimeoutMs : kSystemctlTimeoutMs);
}

QString unescapeMountInfoField(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    for (qsizetype i = 0; i < raw.size(); ++i) {
        if (raw.at(i) == QLatin1Char('\\') && i + 3 < raw.size()) {
            bool ok = false;
            const int code = raw.mid(i + 1, 3).toInt(&ok, 8);
            if (ok) {
                out.append(QLatin1Char(static_cast<char>(code)));
                i += 3;
                continue;
            }
        }
        out.append(raw.at(i));
    }
    return out;
}

bool isCifsMountedAt(const QString& mountPoint) {
    QFile f(QStringLiteral("/proc/self/mountinfo"));
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QString normalizedTarget = QDir::cleanPath(mountPoint);
    const QString canonicalTarget = QFileInfo(normalizedTarget).canonicalFilePath();
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        const qsizetype sep = line.indexOf(QLatin1StringView(" - "));
        if (sep < 0) {
            continue;
        }
        const QStringList left = line.left(sep).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        const QStringList right = line.mid(sep + 3).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (left.size() < 5 || right.isEmpty()) {
            continue;
        }
        const QString& fsType = right.at(0);
        if (fsType != QLatin1StringView("cifs") && fsType != QLatin1StringView("smb3") &&
            fsType != QLatin1StringView("nfs") && fsType != QLatin1StringView("nfs4") &&
            fsType != QLatin1StringView("fuse.sshfs")) {
            continue;
        }
        const QString mp = QDir::cleanPath(unescapeMountInfoField(left.at(4)));
        if (mp == normalizedTarget || (!canonicalTarget.isEmpty() && mp == canonicalTarget)) {
            return true;
        }
    }
    return false;
}

bool runUmountIfCifsMounted(const QString& mountPoint, QString& errorOut) {
    if (!isCifsMountedAt(mountPoint)) {
        return true;
    }
    const QString bin = findTrustedSystemBinary(QStringLiteral("umount"));
    if (bin.isEmpty()) {
        errorOut = QStringLiteral("umount binary not found in /usr/bin or /bin");
        return false;
    }
    QProcess proc;
    proc.start(bin, {QStringLiteral("--"), mountPoint});
    if (!proc.waitForFinished(15000)) {
        proc.kill();
        errorOut = QStringLiteral("umount %1 timed out").arg(mountPoint);
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        const QString err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
        errorOut = QStringLiteral("umount %1 failed (exit %2): %3").arg(mountPoint).arg(proc.exitCode()).arg(err);
        return false;
    }
    return true;
}

} // namespace

HelperEngine::HelperEngine(const QString& rootDir, const QString& systemctlForTests)
    : m_rootDir(QDir::cleanPath(rootDir.isEmpty() ? QStringLiteral("/") : rootDir)),
      m_systemctl(isRealRoot() ? findTrustedSystemBinary(QStringLiteral("systemctl")) : systemctlForTests) {}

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
    static const QRegularExpression kPattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_-]{0,63}\\z"));
    return kPattern.match(shareId).hasMatch();
}

bool HelperEngine::isValidUnitName(const QString& unitName) {
    if (unitName.isEmpty() || unitName.contains(QLatin1Char('/')) || unitName.contains(QLatin1StringView(".."))) {
        return false;
    }
    static const QRegularExpression kPattern(QStringLiteral("^[A-Za-z0-9_.:\\\\-]+\\.(mount|automount)\\z"));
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

    static const QSet<QString> kForbiddenExact = {
        QStringLiteral("/"),          QStringLiteral("/bin"),       QStringLiteral("/boot"),
        QStringLiteral("/dev"),       QStringLiteral("/etc"),       QStringLiteral("/home"),
        QStringLiteral("/lib"),       QStringLiteral("/lib64"),     QStringLiteral("/mnt"),
        QStringLiteral("/proc"),      QStringLiteral("/root"),      QStringLiteral("/run"),
        QStringLiteral("/sbin"),      QStringLiteral("/sys"),       QStringLiteral("/tmp"),
        QStringLiteral("/usr"),       QStringLiteral("/var"),       QStringLiteral("/var/home"),
        QStringLiteral("/var/mnt"),   QStringLiteral("/var/lib"),   QStringLiteral("/var/log"),
        QStringLiteral("/var/cache"), QStringLiteral("/var/spool"), QStringLiteral("/var/roothome"),
        QStringLiteral("/var/run"),   QStringLiteral("/var/tmp"),   QStringLiteral("/var/lock"),
    };
    if (kForbiddenExact.contains(cleaned)) {
        return false;
    }

    static const QStringList kForbiddenPrefixes = {
        QStringLiteral("/bin/"),      QStringLiteral("/boot/"),      QStringLiteral("/dev/"),
        QStringLiteral("/etc/"),      QStringLiteral("/lib/"),       QStringLiteral("/lib64/"),
        QStringLiteral("/proc/"),     QStringLiteral("/root/"),      QStringLiteral("/run/"),
        QStringLiteral("/sbin/"),     QStringLiteral("/sys/"),       QStringLiteral("/tmp/"),
        QStringLiteral("/usr/"),      QStringLiteral("/var/cache/"), QStringLiteral("/var/lib/"),
        QStringLiteral("/var/lock/"), QStringLiteral("/var/log/"),   QStringLiteral("/var/roothome/"),
        QStringLiteral("/var/run/"),  QStringLiteral("/var/spool/"), QStringLiteral("/var/tmp/"),
    };
    return std::ranges::none_of(kForbiddenPrefixes,
                                [&cleaned](const QString& prefix) { return cleaned.startsWith(prefix); });
}

bool HelperEngine::isValidBackupId(const QString& backupId) {
    static const QRegularExpression kPattern(QStringLiteral("^[0-9]{8}T[0-9]{6}Z(-[0-9a-zA-Z]{1,12})?\\z"));
    return kPattern.match(backupId).hasMatch();
}

bool HelperEngine::isValidMarkerDate(const QString& markerDate) {
    static const QRegularExpression kPattern(QStringLiteral("^[0-9]{4}-[0-9]{2}-[0-9]{2}\\z"));
    return kPattern.match(markerDate).hasMatch();
}

bool HelperEngine::isValidExtraOption(const QString& option) {
    const QString trimmed = option.trimmed();
    if (trimmed.isEmpty() || containsControlOrNewline(trimmed) || trimmed.contains(QLatin1Char(',')) ||
        trimmed.contains(QLatin1Char(' ')) || trimmed.contains(QLatin1Char(';'))) {
        return false;
    }
    const qsizetype eqIdx = trimmed.indexOf(QLatin1Char('='));
    const QString key = (eqIdx >= 0) ? trimmed.left(eqIdx) : trimmed;
    const QString val = (eqIdx >= 0) ? trimmed.mid(eqIdx + 1) : QString();
    if (!allowedExtraOptionKeys().contains(key)) {
        return false;
    }
    if (eqIdx >= 0) {
        static const QRegularExpression kValPattern(QStringLiteral("^[A-Za-z0-9_.:+-]{1,64}\\z"));
        return kValPattern.match(val).hasMatch();
    }
    return true;
}

SynthesizedUnits HelperEngine::synthesizeShareUnits(const QJsonObject& shareObj) {
    SynthesizedUnits out;

    const QString id = shareObj.value(QStringLiteral("id")).toString();
    if (!isValidShareId(id)) {
        out.error = QStringLiteral("Invalid share id in write_share_units");
        return out;
    }

    const QString protocol = shareObj.value(QStringLiteral("protocol")).toString(QStringLiteral("cifs"));
    if (protocol != QLatin1StringView("cifs") && protocol != QLatin1StringView("nfs") &&
        protocol != QLatin1StringView("sshfs")) {
        out.error = QStringLiteral("Unsupported share protocol: %1").arg(protocol);
        return out;
    }

    const QString displayName = shareObj.value(QStringLiteral("displayName")).toString().trimmed();
    if (displayName.isEmpty() || displayName.size() > 128 || containsControlOrNewline(displayName)) {
        out.error = QStringLiteral("Invalid displayName in write_share_units");
        return out;
    }

    const QString server = shareObj.value(QStringLiteral("server")).toString().trimmed();
    // A leading "-" would let mount tools read the address as an option.
    if (server.isEmpty() || server.size() > 255 || server.startsWith(QLatin1Char('-')) ||
        containsControlOrNewline(server) || server.contains(QLatin1Char('/')) || server.contains(QLatin1Char('\\')) ||
        server.contains(QLatin1Char(' '))) {
        out.error = QStringLiteral("Invalid server address in write_share_units");
        return out;
    }

    const QString shareName = shareObj.value(QStringLiteral("shareName")).toString().trimmed();
    if (shareName.isEmpty() || shareName.size() > 255 || containsControlOrNewline(shareName) ||
        shareName.contains(QLatin1StringView("..")) || shareName.contains(QLatin1Char('\\'))) {
        out.error = QStringLiteral("Invalid shareName in write_share_units");
        return out;
    }

    const QString mountPoint = shareObj.value(QStringLiteral("mountPoint")).toString();
    if (!isValidMountPoint(mountPoint) || mountPoint.startsWith(QLatin1StringView("/mnt/"))) {
        out.error = QStringLiteral("Invalid or forbidden mountPoint in write_share_units: %1").arg(mountPoint);
        return out;
    }

    const QString mode = shareObj.value(QStringLiteral("mode")).toString(QStringLiteral("automount"));
    if (mode != QLatin1StringView("automount") && mode != QLatin1StringView("boot") &&
        mode != QLatin1StringView("manual")) {
        out.error = QStringLiteral("Unsupported mount mode: %1").arg(mode);
        return out;
    }

    int idleTimeoutSec = 0;
    if (shareObj.contains(QStringLiteral("idleTimeoutSec")) &&
        !shareObj.value(QStringLiteral("idleTimeoutSec")).isNull()) {
        idleTimeoutSec = shareObj.value(QStringLiteral("idleTimeoutSec")).toInt(-1);
        if (idleTimeoutSec < 0 || idleTimeoutSec > 86400) {
            out.error = QStringLiteral("Invalid idleTimeoutSec in write_share_units");
            return out;
        }
    }

    const QJsonObject authObj = shareObj.value(QStringLiteral("auth")).toObject();
    const QString authKind = authObj.value(QStringLiteral("kind")).toString(QStringLiteral("guest"));
    if (authKind != QLatin1StringView("guest") && authKind != QLatin1StringView("password")) {
        out.error = QStringLiteral("Unsupported auth.kind: %1").arg(authKind);
        return out;
    }
    const bool encryptCredentials =
        (authKind == QLatin1StringView("password")) && authObj.value(QStringLiteral("encrypted")).toBool(false);
    QString credentialFile = authObj.value(QStringLiteral("credentialFile")).toString();
    if (authKind == QLatin1StringView("password")) {
        if (encryptCredentials) {
            const QString expectedEnc = QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(id);
            if (credentialFile.isEmpty()) {
                credentialFile = expectedEnc;
            } else if (credentialFile != expectedEnc) {
                out.error =
                    QStringLiteral("Encrypted credentialFile must match /etc/plasmaqol/credentials/<id>.cred.enc");
                return out;
            }
        } else if (!credentialFile.isEmpty() &&
                   (!credentialFile.startsWith(QLatin1Char('/')) || containsControlOrNewline(credentialFile) ||
                    credentialFile.contains(QLatin1StringView("..")) || credentialFile.contains(QLatin1Char(',')) ||
                    credentialFile.contains(QLatin1Char(' ')) || QDir::cleanPath(credentialFile) != credentialFile)) {
            out.error = QStringLiteral("Invalid credentialFile path in write_share_units");
            return out;
        }
    }

    const QJsonObject optsObj = shareObj.value(QStringLiteral("options")).toObject();
    const QString vers = optsObj.value(QStringLiteral("vers")).toString(QStringLiteral("auto"));
    static const QSet<QString> kValidVers = {
        QStringLiteral("auto"), QStringLiteral("3.1.1"), QStringLiteral("3.0"),
        QStringLiteral("2.1"),  QStringLiteral("1.0"),
    };
    if (!kValidVers.contains(vers)) {
        out.error = QStringLiteral("Unsupported SMB version: %1").arg(vers);
        return out;
    }

    const QString cache = optsObj.value(QStringLiteral("cache")).toString(QStringLiteral("strict"));
    static const QSet<QString> kValidCache = {
        QStringLiteral("strict"),
        QStringLiteral("loose"),
        QStringLiteral("none"),
    };
    if (!kValidCache.contains(cache)) {
        out.error = QStringLiteral("Unsupported cache mode: %1").arg(cache);
        return out;
    }

    static const QRegularExpression kOctal(QStringLiteral("^0?[0-7]{3,4}\\z"));
    const QString fileMode = optsObj.value(QStringLiteral("fileMode")).toString();
    const QString dirMode = optsObj.value(QStringLiteral("dirMode")).toString();
    if (!fileMode.isEmpty() && !kOctal.match(fileMode).hasMatch()) {
        out.error = QStringLiteral("Invalid fileMode in write_share_units");
        return out;
    }
    if (!dirMode.isEmpty() && !kOctal.match(dirMode).hasMatch()) {
        out.error = QStringLiteral("Invalid dirMode in write_share_units");
        return out;
    }

    const qint64 uid = optsObj.value(QStringLiteral("uid")).toInteger(1000);
    const qint64 gid = optsObj.value(QStringLiteral("gid")).toInteger(1000);
    if (uid < 0 || uid > kMaxAccountId || gid < 0 || gid > kMaxAccountId) {
        out.error = QStringLiteral("Invalid uid/gid in write_share_units");
        return out;
    }

    const int mountTimeoutSec = optsObj.value(QStringLiteral("mountTimeoutSec")).toInt(30);
    if (mountTimeoutSec < 5 || mountTimeoutSec > 300) {
        out.error = QStringLiteral("Invalid mountTimeoutSec in write_share_units");
        return out;
    }

    QStringList extraOpts;
    for (const auto& item : optsObj.value(QStringLiteral("extra")).toArray()) {
        if (!item.isString()) {
            out.error = QStringLiteral("Non-string extra mount option");
            return out;
        }
        const QString trimmed = item.toString().trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        if (!isValidExtraOption(trimmed)) {
            out.error = QStringLiteral("Unsupported or unsafe extra mount option: %1").arg(trimmed);
            return out;
        }
        extraOpts.append(trimmed);
    }

    const QString escapedUnitPrefix = systemdEscapePathHelper(mountPoint);
    const QString mountUnitName = escapedUnitPrefix + QStringLiteral(".mount");
    if (!isValidUnitName(mountUnitName)) {
        out.error = QStringLiteral("Derived mount unit name is invalid");
        return out;
    }

    QString whatSpec;
    QString unitFsType;
    QStringList mountOpts;

    if (protocol == QLatin1StringView("nfs")) {
        const QString exportPath = shareName.startsWith(QLatin1Char('/')) ? shareName : (QLatin1Char('/') + shareName);
        whatSpec = QStringLiteral("%1:%2").arg(server, exportPath);
        unitFsType = QStringLiteral("nfs4");
        mountOpts.append(QStringLiteral("nfsvers=4"));
        if (optsObj.value(QStringLiteral("readOnly")).toBool(false)) {
            mountOpts.append(QStringLiteral("ro"));
        }
        mountOpts.append(QStringLiteral("_netdev"));
        if (mode == QLatin1StringView("boot")) {
            mountOpts.append(QStringLiteral("nofail"));
        }
        for (const QString& extra : extraOpts) {
            mountOpts.append(extra);
        }
    } else if (protocol == QLatin1StringView("sshfs")) {
        const QString sshUser = authObj.value(QStringLiteral("username")).toString().trimmed();
        if (!sshUser.isEmpty() && (sshUser.startsWith(QLatin1Char('-')) || containsControlOrNewline(sshUser) ||
                                   sshUser.contains(QLatin1Char(' ')) || sshUser.contains(QLatin1Char('@')) ||
                                   sshUser.contains(QLatin1Char(':')))) {
            out.error = QStringLiteral("Invalid SSH username in write_share_units");
            return out;
        }
        const QString userPrefix = sshUser.isEmpty() ? QString() : (sshUser + QLatin1Char('@'));
        whatSpec = QStringLiteral("%1%2:%3").arg(userPrefix, server, shareName);
        unitFsType = QStringLiteral("fuse.sshfs");
        mountOpts.append(QStringLiteral("allow_other"));
        mountOpts.append(QStringLiteral("reconnect"));
        mountOpts.append(QStringLiteral("ServerAliveInterval=15"));
        mountOpts.append(QStringLiteral("ServerAliveCountMax=3"));
        if (!credentialFile.isEmpty()) {
            mountOpts.append(QStringLiteral("IdentityFile=%1").arg(credentialFile));
        }
        if (optsObj.value(QStringLiteral("readOnly")).toBool(false)) {
            mountOpts.append(QStringLiteral("ro"));
        }
        mountOpts.append(QStringLiteral("_netdev"));
        if (mode == QLatin1StringView("boot")) {
            mountOpts.append(QStringLiteral("nofail"));
        }
        for (const QString& extra : extraOpts) {
            mountOpts.append(extra);
        }
    } else {
        whatSpec = QStringLiteral("//%1/%2").arg(server, shareName);
        unitFsType = QStringLiteral("cifs");
        if (authKind == QLatin1StringView("guest")) {
            mountOpts.append(QStringLiteral("guest"));
        } else if (encryptCredentials) {
            mountOpts.append(QStringLiteral("credentials=%d/smb"));
        } else if (!credentialFile.isEmpty()) {
            mountOpts.append(QStringLiteral("credentials=%1").arg(credentialFile));
        }
        mountOpts.append(QStringLiteral("uid=%1").arg(uid));
        mountOpts.append(QStringLiteral("gid=%1").arg(gid));
        mountOpts.append(QStringLiteral("forceuid"));
        mountOpts.append(QStringLiteral("forcegid"));
        mountOpts.append(QStringLiteral("iocharset=utf8"));
        if (vers != QLatin1StringView("auto")) {
            mountOpts.append(QStringLiteral("vers=%1").arg(vers));
        }
        if (optsObj.value(QStringLiteral("seal")).toBool(false)) {
            mountOpts.append(QStringLiteral("seal"));
        }
        if (cache != QLatin1StringView("strict")) {
            mountOpts.append(QStringLiteral("cache=%1").arg(cache));
        }
        if (optsObj.value(QStringLiteral("readOnly")).toBool(false)) {
            mountOpts.append(QStringLiteral("ro"));
        }
        if (optsObj.value(QStringLiteral("nobrl")).toBool(false)) {
            mountOpts.append(QStringLiteral("nobrl"));
        }
        if (optsObj.value(QStringLiteral("noserverino")).toBool(false)) {
            mountOpts.append(QStringLiteral("noserverino"));
        }
        if (optsObj.value(QStringLiteral("mfsymlinks")).toBool(false)) {
            mountOpts.append(QStringLiteral("mfsymlinks"));
        }
        if (!fileMode.isEmpty()) {
            mountOpts.append(QStringLiteral("file_mode=%1").arg(fileMode));
        }
        if (!dirMode.isEmpty()) {
            mountOpts.append(QStringLiteral("dir_mode=%1").arg(dirMode));
        }
        mountOpts.append(QStringLiteral("_netdev"));
        if (mode == QLatin1StringView("boot")) {
            mountOpts.append(QStringLiteral("nofail"));
        }
        for (const QString& extra : extraOpts) {
            mountOpts.append(extra);
        }
    }

    QString escapedOpts = systemdEscapeSpecifiersHelper(mountOpts.join(QLatin1Char(',')));
    if (protocol == QLatin1StringView("cifs") && encryptCredentials) {
        escapedOpts.replace(QStringLiteral("credentials=%%d/smb"), QStringLiteral("credentials=%d/smb"));
    }

    QString mountText;
    mountText += QStringLiteral("# /etc/systemd/system/%1\n").arg(mountUnitName);
    mountText += QStringLiteral("# Managed by PlasmaQoL. Edit in the app; manual edits may be overwritten.\n");
    mountText += QStringLiteral("[Unit]\n");
    mountText += QStringLiteral("Description=PlasmaQoL share: %1 (%2)\n")
                     .arg(systemdEscapeSpecifiersHelper(displayName), systemdEscapeSpecifiersHelper(whatSpec));
    mountText += QStringLiteral("Wants=network-online.target\n");
    mountText += QStringLiteral("After=network-online.target\n");
    mountText += QStringLiteral("X-PlasmaQoL-Id=%1\n\n").arg(id);

    mountText += QStringLiteral("[Mount]\n");
    mountText += QStringLiteral("What=%1\n").arg(systemdEscapeSpecifiersHelper(whatSpec));
    mountText += QStringLiteral("Where=%1\n").arg(systemdEscapeSpecifiersHelper(mountPoint));
    mountText += QStringLiteral("Type=%1\n").arg(unitFsType);
    if (protocol == QLatin1StringView("cifs") && encryptCredentials) {
        mountText +=
            QStringLiteral("LoadCredentialEncrypted=smb:%1\n").arg(systemdEscapeSpecifiersHelper(credentialFile));
    }
    mountText += QStringLiteral("Options=%1\n").arg(escapedOpts);
    mountText += QStringLiteral("TimeoutSec=%1\n").arg(mountTimeoutSec);

    if (mode == QLatin1StringView("boot")) {
        mountText += QStringLiteral("\n[Install]\n");
        mountText += QStringLiteral("WantedBy=remote-fs.target\n");
    }

    out.mountUnitName = mountUnitName;
    out.mountUnitContent = std::move(mountText);

    if (mode == QLatin1StringView("automount")) {
        const QString autoUnitName = escapedUnitPrefix + QStringLiteral(".automount");
        if (!isValidUnitName(autoUnitName)) {
            out.error = QStringLiteral("Derived automount unit name is invalid");
            return out;
        }
        QString autoText;
        autoText += QStringLiteral("# /etc/systemd/system/%1\n").arg(autoUnitName);
        autoText += QStringLiteral("# Managed by PlasmaQoL. Edit in the app; manual edits may be overwritten.\n");
        autoText += QStringLiteral("[Unit]\n");
        autoText +=
            QStringLiteral("Description=PlasmaQoL automount: %1\n").arg(systemdEscapeSpecifiersHelper(displayName));
        autoText += QStringLiteral("X-PlasmaQoL-Id=%1\n\n").arg(id);

        autoText += QStringLiteral("[Automount]\n");
        autoText += QStringLiteral("Where=%1\n").arg(systemdEscapeSpecifiersHelper(mountPoint));
        if (idleTimeoutSec > 0) {
            autoText += QStringLiteral("TimeoutIdleSec=%1\n").arg(idleTimeoutSec);
        }

        autoText += QStringLiteral("\n[Install]\n");
        autoText += QStringLiteral("WantedBy=remote-fs.target\n");

        out.automountUnitName = autoUnitName;
        out.automountUnitContent = std::move(autoText);
    }

    out.ok = true;
    return out;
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

bool HelperEngine::managesUnits() const {
    return isRealRoot() || !m_systemctl.isEmpty();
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
    QSet<QString> unitsCreatedInTx;
    QVector<SynthesizedUnits> synthesizedPerOp(ops.size());

    const auto isUnitOnDisk = [this](const QString& unitName) {
        return QFileInfo::exists(joinRoot(kUnitDir + unitName));
    };
    const auto isManagedUnitOnDisk = [this](const QString& unitName) {
        QByteArray existing;
        return readFileContents(joinRoot(kUnitDir + unitName), existing) && existing.contains(kPlasmaQoLMarker);
    };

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
        } else if (opName == QLatin1StringView("write_share_units")) {
            mutatesFiles = true;
            if (!opObj.value(QStringLiteral("share")).isObject()) {
                return {.ok = false,
                        .payload = makeError(QStringLiteral("write_share_units requires a 'share' object"))};
            }
            const SynthesizedUnits synth = synthesizeShareUnits(opObj.value(QStringLiteral("share")).toObject());
            if (!synth.ok) {
                return {.ok = false, .payload = makeError(synth.error)};
            }
            const auto checkNotForeign = [&](const QString& unit) {
                return !isUnitOnDisk(unit) || isManagedUnitOnDisk(unit);
            };
            if (!checkNotForeign(synth.mountUnitName)) {
                return {.ok = false,
                        .payload = makeError(
                            QStringLiteral("Refusing to overwrite non-PlasmaQoL unit: %1").arg(synth.mountUnitName))};
            }
            unitsCreatedInTx.insert(synth.mountUnitName);
            if (!synth.automountUnitName.isEmpty()) {
                if (!checkNotForeign(synth.automountUnitName)) {
                    return {.ok = false,
                            .payload = makeError(QStringLiteral("Refusing to overwrite non-PlasmaQoL unit: %1")
                                                     .arg(synth.automountUnitName))};
                }
                unitsCreatedInTx.insert(synth.automountUnitName);
            }
            synthesizedPerOp[i] = synth;
        } else if (opName == QLatin1StringView("remove_unit")) {
            mutatesFiles = true;
            const QString unit = opObj.value(QStringLiteral("unit")).toString();
            if (!isValidUnitName(unit)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid unit name in remove_unit"))};
            }
            if (isUnitOnDisk(unit) && !isManagedUnitOnDisk(unit)) {
                return {.ok = false,
                        .payload = makeError(QStringLiteral("Refusing to remove non-PlasmaQoL unit: %1").arg(unit))};
            }
        } else if (opName == QLatin1StringView("ensure_mount_dir") ||
                   opName == QLatin1StringView("remove_mount_dir_if_empty") ||
                   opName == QLatin1StringView("unmount_if_mounted")) {
            const QString path = opObj.value(QStringLiteral("path")).toString();
            if (!isValidMountPoint(path)) {
                return {.ok = false,
                        .payload = makeError(QStringLiteral("Invalid or forbidden mount point: %1").arg(path))};
            }
            if (opName == QLatin1StringView("ensure_mount_dir")) {
                const qint64 uid = opObj.value(QStringLiteral("uid")).toInteger(-1);
                const qint64 gid = opObj.value(QStringLiteral("gid")).toInteger(-1);
                if (uid < -1 || uid > kMaxAccountId || gid < -1 || gid > kMaxAccountId) {
                    return {.ok = false, .payload = makeError(QStringLiteral("Invalid uid/gid in ensure_mount_dir"))};
                }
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
            if (lineNo <= 0 || expected.isEmpty() || !isSingleFstabLine(expected)) {
                return {.ok = false, .payload = makeError(QStringLiteral("Invalid comment_fstab_line parameters"))};
            }
            if (opObj.contains(QStringLiteral("markerDate"))) {
                const QString dateStr = opObj.value(QStringLiteral("markerDate")).toString();
                if (!dateStr.isEmpty() && !isValidMarkerDate(dateStr)) {
                    return {.ok = false,
                            .payload = makeError(QStringLiteral("Invalid markerDate in comment_fstab_line"))};
                }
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
                const QString unitName = u.toString();
                // A unit that is gone gets no rule. It must not block changes to the other shares.
                if (!unitsCreatedInTx.contains(unitName) && isUnitOnDisk(unitName) && !isManagedUnitOnDisk(unitName)) {
                    return {
                        .ok = false,
                        .payload = makeError(
                            QStringLiteral("Refusing to grant polkit rule for non-PlasmaQoL unit: %1").arg(unitName))};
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
    UnitChanges unitChanges;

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

    // Puts everything back. Returns false if a file could not be restored.
    const auto performRollback = [&]() -> bool {
        QString ignored;
        if (managesUnits()) {
            for (const QString& unit : unitChanges.started | std::views::reverse) {
                runSystemctl(m_systemctl, {QStringLiteral("stop"), unit}, ignored, kUnitJobTimeoutMs);
            }
            for (const QString& unit : unitChanges.enabled | std::views::reverse) {
                runSystemctl(m_systemctl, {QStringLiteral("disable"), unit}, ignored);
            }
        }
        bool restored = true;
        for (const RollbackEntry& entry : rollbackLog | std::views::reverse) {
            if (entry.wasDirectory && entry.existedBefore) {
                QStringList created;
                restored = ensureMountDirNoFollow(m_rootDir, entry.systemPath, entry.uid, entry.gid, isRealRoot(),
                                                  created, ignored, entry.originalMode) &&
                           restored;
            } else if (entry.wasDirectory) {
                ::rmdir(QFile::encodeName(entry.fullPath).constData());
            } else if (entry.existedBefore) {
                QByteArray original;
                restored = readFileContents(entry.backupCopyPath, original) &&
                           atomicWriteFile(entry.fullPath, original, entry.originalMode, ignored) && restored;
            } else {
                QFile::remove(entry.fullPath);
            }
        }
        // The copies in the backup are all that is left of a file that could not be written back
        if (!backupDir.isEmpty() && restored) {
            QDir(backupDir).removeRecursively();
        }
        if (managesUnits()) {
            runSystemctl(m_systemctl, {QStringLiteral("daemon-reload")}, ignored);
            for (const QString& unit : std::as_const(unitChanges.disabled)) {
                runSystemctl(m_systemctl, {QStringLiteral("enable"), unit}, ignored);
            }
            // In the order they were stopped: an automount unit does not start on a folder that is already mounted
            for (const QString& unit : std::as_const(unitChanges.stopped)) {
                runSystemctl(m_systemctl, {QStringLiteral("start"), unit}, ignored, kUnitJobTimeoutMs);
            }
        }
        return restored;
    };

    const auto fail = [&](const QString& message) -> ExecutionResult {
        if (performRollback()) {
            return {.ok = false, .payload = makeError(message)};
        }
        return {.ok = false,
                .payload = makeError(QStringLiteral("%1. Some files could not be put back. Copies of them are in "
                                                    "/etc/plasmaqol/backups/%2/files.")
                                         .arg(message, backupId))};
    };

    QJsonArray results;
    const auto reportOk = [&results](const QString& opName) {
        results.append(QJsonObject{{QStringLiteral("op"), opName}, {QStringLiteral("status"), QStringLiteral("ok")}});
    };
    const auto writeFile = [&](const QString& sysPath, const QByteArray& content, mode_t mode, QString& errOut) {
        return recordBeforeMutation(sysPath, errOut) && atomicWriteFile(joinRoot(sysPath), content, mode, errOut);
    };
    const auto removeFile = [&](const QString& sysPath, QString& errOut) {
        if (!recordBeforeMutation(sysPath, errOut)) {
            return false;
        }
        const QString fullPath = joinRoot(sysPath);
        if (QFileInfo::exists(fullPath) && !QFile::remove(fullPath)) {
            errOut = QStringLiteral("Failed to remove %1").arg(sysPath);
            return false;
        }
        return true;
    };

    // Phase 2: Execute validated operations with automatic rollback on any failure.
    for (int opIndex = 0; opIndex < ops.size(); ++opIndex) {
        const QJsonObject opObj = ops.at(opIndex).toObject();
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
            const QByteArray meta =
                QJsonDocument(opObj.value(QStringLiteral("data")).toObject()).toJson(QJsonDocument::Indented);
            if (!ensureDirWithMode(joinRoot(QStringLiteral("/etc/plasmaqol/shares.d")), 0755, opErr) ||
                !writeFile(QStringLiteral("/etc/plasmaqol/shares.d/%1.json").arg(shareId), meta, 0644, opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("remove_share_meta")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            if (!removeFile(QStringLiteral("/etc/plasmaqol/shares.d/%1.json").arg(shareId), opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("write_credentials")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            const bool encrypted = opObj.value(QStringLiteral("encrypted")).toBool(false);
            const QString plainSysPath = QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(shareId);
            const QString encSysPath = QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(shareId);
            const QString targetSysPath = encrypted ? encSysPath : plainSysPath;
            const QString staleSysPath = encrypted ? plainSysPath : encSysPath;

            if (!ensureDirWithMode(joinRoot(QStringLiteral("/etc/plasmaqol/credentials")), 0700, opErr) ||
                !recordBeforeMutation(targetSysPath, opErr) || !recordBeforeMutation(staleSysPath, opErr)) {
                return fail(opErr);
            }
            QString credText = QStringLiteral("username=%1\npassword=%2\n")
                                   .arg(opObj.value(QStringLiteral("username")).toString(),
                                        opObj.value(QStringLiteral("password")).toString());
            const QString domain = opObj.value(QStringLiteral("domain")).toString();
            if (!domain.isEmpty()) {
                credText.append(QStringLiteral("domain=%1\n").arg(domain));
            }

            QByteArray payload = credText.toUtf8();
            secureZeroString(credText);

            if (encrypted) {
                QByteArray cipherBytes;
                const bool ok = encryptCredentialsWithSystemdCreds(payload, isRealRoot(), cipherBytes, opErr);
                secureZeroBytes(payload);
                if (!ok) {
                    return fail(opErr);
                }
                payload = std::move(cipherBytes);
            }

            const bool wrote = atomicWriteFile(joinRoot(targetSysPath), payload, 0600, opErr);
            secureZeroBytes(payload);
            if (!wrote) {
                return fail(opErr);
            }
            const QString staleFullPath = joinRoot(staleSysPath);
            if (QFileInfo::exists(staleFullPath) && !QFile::remove(staleFullPath)) {
                return fail(QStringLiteral("Failed to remove stale %1").arg(staleSysPath));
            }
            results.append(QJsonObject{
                {QStringLiteral("op"), opName},
                {QStringLiteral("status"), QStringLiteral("ok")},
                {QStringLiteral("encrypted"), encrypted},
            });
        } else if (opName == QLatin1StringView("remove_credentials")) {
            const QString shareId = opObj.value(QStringLiteral("shareId")).toString();
            if (!removeFile(QStringLiteral("/etc/plasmaqol/credentials/%1.cred").arg(shareId), opErr) ||
                !removeFile(QStringLiteral("/etc/plasmaqol/credentials/%1.cred.enc").arg(shareId), opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("write_share_units")) {
            const SynthesizedUnits& synth = synthesizedPerOp.at(opIndex);
            const bool hasAutomount = !synth.automountUnitName.isEmpty();
            if (!writeFile(kUnitDir + synth.mountUnitName, synth.mountUnitContent.toUtf8(), 0644, opErr) ||
                (hasAutomount &&
                 !writeFile(kUnitDir + synth.automountUnitName, synth.automountUnitContent.toUtf8(), 0644, opErr))) {
                return fail(opErr);
            }
            QJsonObject opResult{
                {QStringLiteral("op"), opName},
                {QStringLiteral("status"), QStringLiteral("ok")},
                {QStringLiteral("mountUnit"), synth.mountUnitName},
            };
            if (hasAutomount) {
                opResult.insert(QStringLiteral("automountUnit"), synth.automountUnitName);
            }
            results.append(opResult);
        } else if (opName == QLatin1StringView("remove_unit")) {
            if (!removeFile(kUnitDir + opObj.value(QStringLiteral("unit")).toString(), opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("ensure_mount_dir")) {
            const QString sysPath = opObj.value(QStringLiteral("path")).toString();
            const int uid = opObj.value(QStringLiteral("uid")).toInt(-1);
            const int gid = opObj.value(QStringLiteral("gid")).toInt(-1);
            QStringList createdDirs;
            if (!ensureMountDirNoFollow(m_rootDir, sysPath, uid, gid, isRealRoot(), createdDirs, opErr)) {
                return fail(opErr);
            }
            for (const QString& dirFull : createdDirs) {
                rollbackLog.push_back(RollbackEntry{
                    .systemPath = sysPath,
                    .fullPath = dirFull,
                    .existedBefore = false,
                    .backupCopyPath = {},
                    .originalMode = 0755,
                    .wasDirectory = true,
                });
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("remove_mount_dir_if_empty")) {
            const QString sysPath = opObj.value(QStringLiteral("path")).toString();
            const QString fullPath = joinRoot(sysPath);
            // Safe by design: ONLY removes a real non-symlink directory if completely empty (never rm -rf).
            struct stat st{};
            const QByteArray encoded = QFile::encodeName(fullPath);
            if (::lstat(encoded.constData(), &st) == 0 && S_ISDIR(st.st_mode) && ::rmdir(encoded.constData()) == 0) {
                rollbackLog.push_back(RollbackEntry{
                    .systemPath = sysPath,
                    .fullPath = fullPath,
                    .existedBefore = true,
                    .backupCopyPath = {},
                    .originalMode = st.st_mode & 07777U,
                    .wasDirectory = true,
                    .uid = static_cast<int>(st.st_uid),
                    .gid = static_cast<int>(st.st_gid),
                });
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("unmount_if_mounted")) {
            const QString sysPath = opObj.value(QStringLiteral("path")).toString();
            if (!isRealRoot()) {
                results.append(QJsonObject{{QStringLiteral("op"), opName},
                                           {QStringLiteral("status"), QStringLiteral("simulated")}});
            } else {
                if (!runUmountIfCifsMounted(sysPath, opErr)) {
                    return fail(opErr);
                }
                reportOk(opName);
            }
        } else if (opName == QLatin1StringView("comment_fstab_line")) {
            const QString sysPath = QStringLiteral("/etc/fstab");
            const QString fullPath = joinRoot(sysPath);
            QByteArray raw;
            if (!readFileContents(fullPath, raw)) {
                return fail(QStringLiteral("Could not read /etc/fstab"));
            }
            // Work on bytes: the other lines may use an encoding other than UTF-8
            QList<QByteArray> lines = raw.split('\n');
            const int idx = opObj.value(QStringLiteral("lineNumber")).toInt() - 1;
            const QString expected = opObj.value(QStringLiteral("expectedLine")).toString().trimmed();
            if (idx < 0 || idx >= lines.size() || QString::fromUtf8(lines.at(idx)).trimmed() != expected) {
                return fail(QStringLiteral("/etc/fstab line %1 no longer matches expected entry").arg(idx + 1));
            }
            QString dateStr = opObj.value(QStringLiteral("markerDate")).toString();
            if (dateStr.isEmpty()) {
                dateStr = QDateTime::currentDateTimeUtc().toString(QStringLiteral("yyyy-MM-dd"));
            }
            lines[idx] = "# moved to PlasmaQoL " + dateStr.toUtf8() + "\n# " + lines.at(idx);
            if (!writeFile(sysPath, lines.join('\n'), readFileMode(fullPath, 0644), opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("write_polkit_rule")) {
            QStringList units;
            for (const auto& u : opObj.value(QStringLiteral("units")).toArray()) {
                if (isManagedUnitOnDisk(u.toString())) {
                    units.append(u.toString());
                }
            }
            if (!writeFile(kPolkitRulePath, generatePolkitRuleContent(units).toUtf8(), 0644, opErr) ||
                !writeFile(kPasswordlessMarkerPath,
                           QStringLiteral("Managed by PlasmaQoL. The rule is in %1\n").arg(kPolkitRulePath).toUtf8(),
                           0644, opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("remove_polkit_rule")) {
            if (!removeFile(kPolkitRulePath, opErr) || !removeFile(kPasswordlessMarkerPath, opErr)) {
                return fail(opErr);
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("restore_backup")) {
            const QString targetBackupId = opObj.value(QStringLiteral("backupId")).toString();
            const QString targetDir = joinRoot(QStringLiteral("/etc/plasmaqol/backups/%1").arg(targetBackupId));
            QByteArray manifestBytes;
            if (!readFileContents(QDir(targetDir).filePath(QStringLiteral("manifest.json")), manifestBytes)) {
                return fail(QStringLiteral("Could not read backup manifest"));
            }
            const QJsonDocument mDoc = QJsonDocument::fromJson(manifestBytes);
            const QJsonArray filesArr = mDoc.object().value(QStringLiteral("files")).toArray();

            // Units keep running after their file is gone, so switch them off first. Automount units come first.
            QStringList automountUnits;
            QStringList mountUnits;
            for (const auto& fVal : filesArr) {
                const QString sysPath = fVal.toObject().value(QStringLiteral("path")).toString();
                const QString unit = sysPath.startsWith(kUnitDir) ? sysPath.mid(kUnitDir.size()) : QString();
                if (isValidUnitName(unit)) {
                    (unit.endsWith(QLatin1StringView(".automount")) ? automountUnits : mountUnits).append(unit);
                }
            }
            const QStringList units = automountUnits + mountUnits;
            if (managesUnits()) {
                for (const QString& unit : units) {
                    if (isUnitOnDisk(unit) &&
                        (!changeUnit(m_systemctl, QStringLiteral("stop"), unit, unitChanges, opErr) ||
                         !changeUnit(m_systemctl, QStringLiteral("disable"), unit, unitChanges, opErr))) {
                        return fail(opErr);
                    }
                }
            }

            for (const auto& fVal : filesArr) {
                const QJsonObject fObj = fVal.toObject();
                const QString sysPath = fObj.value(QStringLiteral("path")).toString();
                const bool existedBefore = fObj.value(QStringLiteral("existedBefore")).toBool(false);
                const auto mode = static_cast<mode_t>(fObj.value(QStringLiteral("mode")).toInt(0644));
                if (!sysPath.startsWith(QLatin1StringView("/etc/")) || sysPath.contains(QLatin1StringView(".."))) {
                    return fail(QStringLiteral("Invalid path in backup manifest"));
                }
                if (!recordBeforeMutation(sysPath, opErr)) {
                    return fail(opErr);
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
                        return fail(opErr.isEmpty() ? QStringLiteral("Failed to restore %1").arg(sysPath) : opErr);
                    }
                } else {
                    QFile::remove(joinRoot(sysPath));
                }
            }
            if (managesUnits() && !units.isEmpty()) {
                if (!runSystemctl(m_systemctl, {QStringLiteral("daemon-reload")}, opErr)) {
                    return fail(opErr);
                }
                for (const QString& unit : units) {
                    QByteArray content;
                    if (!readFileContents(joinRoot(kUnitDir + unit), content) || !content.contains("[Install]")) {
                        continue;
                    }
                    if (!changeUnit(m_systemctl, QStringLiteral("enable"), unit, unitChanges, opErr)) {
                        return fail(opErr);
                    }
                    // The server may be offline right now. The files are back either way.
                    QString ignored;
                    changeUnit(m_systemctl, QStringLiteral("start"), unit, unitChanges, ignored);
                }
            }
            reportOk(opName);
        } else if (opName == QLatin1StringView("daemon_reload") || opName == QLatin1StringView("enable") ||
                   opName == QLatin1StringView("disable") || opName == QLatin1StringView("start") ||
                   opName == QLatin1StringView("stop")) {
            if (!managesUnits()) {
                results.append(QJsonObject{{QStringLiteral("op"), opName},
                                           {QStringLiteral("status"), QStringLiteral("simulated")}});
                continue;
            }
            const bool changed = opName == QLatin1StringView("daemon_reload")
                                     ? runSystemctl(m_systemctl, {QStringLiteral("daemon-reload")}, opErr)
                                     : changeUnit(m_systemctl, opName, opObj.value(QStringLiteral("unit")).toString(),
                                                  unitChanges, opErr);
            if (!changed) {
                return fail(opErr);
            }
            reportOk(opName);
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
