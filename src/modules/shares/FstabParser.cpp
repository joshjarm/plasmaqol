// SPDX-License-Identifier: GPL-3.0-or-later

#include "FstabParser.h"

#include <unistd.h>

#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QUuid>

#include "SettingsStore.h"

namespace PlasmaQoL {

namespace {
bool splitUncSpec(const QString& spec, QString& serverOut, QString& shareOut) {
    QString normalized = spec.trimmed();
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (!normalized.startsWith(QLatin1StringView("//"))) {
        return false;
    }
    normalized.remove(0, 2);
    while (normalized.endsWith(QLatin1Char('/'))) {
        normalized.chop(1);
    }

    const qsizetype slashIdx = normalized.indexOf(QLatin1Char('/'));
    if (slashIdx <= 0 || slashIdx == normalized.size() - 1) {
        return false;
    }

    serverOut = normalized.left(slashIdx);
    shareOut = normalized.mid(slashIdx + 1);
    return !serverOut.isEmpty() && !shareOut.isEmpty();
}

int parseDurationSeconds(const QString& raw, int fallback) {
    QString val = raw.trimmed().toLower();
    if (val.isEmpty()) {
        return fallback;
    }
    int multiplier = 1;
    if (val.endsWith(QLatin1StringView("min"))) {
        multiplier = 60;
        val.chop(3);
    } else if (val.endsWith(QLatin1Char('m'))) {
        multiplier = 60;
        val.chop(1);
    } else if (val.endsWith(QLatin1Char('h'))) {
        multiplier = 3600;
        val.chop(1);
    } else if (val.endsWith(QLatin1Char('s'))) {
        val.chop(1);
    }
    bool ok = false;
    const int n = val.toInt(&ok);
    return (ok && n >= 0) ? (n * multiplier) : fallback;
}
} // namespace

QString FstabParser::unescapeOctal(const QString& input) {
    QString out;
    out.reserve(input.size());
    for (qsizetype i = 0; i < input.size(); ++i) {
        if (input.at(i) == QLatin1Char('\\') && i + 3 < input.size()) {
            const QString oct = input.mid(i + 1, 3);
            bool ok = false;
            const int code = oct.toInt(&ok, 8);
            if (ok && code > 0 && code < 128) {
                out.append(QLatin1Char(static_cast<char>(code)));
                i += 3;
                continue;
            }
        }
        out.append(input.at(i));
    }
    return out;
}

QVector<FstabCifsEntry> FstabParser::parse(const QString& content) {
    QVector<FstabCifsEntry> entries;
    const QStringList lines = content.split(QLatin1Char('\n'));
    static const QRegularExpression kWhitespace(QStringLiteral("\\s+"));

    for (int i = 0; i < lines.size(); ++i) {
        const QString& rawLine = lines.at(i);
        const QString trimmed = rawLine.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) {
            continue;
        }

        const QStringList fields = trimmed.split(kWhitespace, Qt::SkipEmptyParts);
        if (fields.size() < 4) {
            continue;
        }

        const QString fsType = fields.at(2).toLower();
        if (fsType != QLatin1StringView("cifs") && fsType != QLatin1StringView("smb3")) {
            continue;
        }

        const QString spec = unescapeOctal(fields.at(0));
        QString server;
        QString shareName;
        if (!splitUncSpec(spec, server, shareName)) {
            continue;
        }

        FstabCifsEntry entry;
        entry.lineNumber = i + 1;
        entry.rawLine = rawLine;
        entry.rawSpec = spec;
        entry.server = server;
        entry.shareName = shareName;
        entry.mountPoint = unescapeOctal(fields.at(1));
        entry.fsType = fsType;
        entry.options = fields.at(3).split(QLatin1Char(','), Qt::SkipEmptyParts);

        for (const QString& opt : entry.options) {
            if (opt == QLatin1StringView("x-systemd.automount")) {
                entry.hasAutomount = true;
            } else if (opt == QLatin1StringView("noauto")) {
                entry.hasNoauto = true;
            } else if (opt.startsWith(QLatin1StringView("credentials="))) {
                entry.credentialsFile = opt.mid(12);
            } else if (opt.startsWith(QLatin1StringView("cred="))) {
                entry.credentialsFile = opt.mid(5);
            } else if (opt.startsWith(QLatin1StringView("username="))) {
                entry.hasInlineCredentials = true;
                entry.inlineUsername = opt.mid(9);
            } else if (opt.startsWith(QLatin1StringView("user="))) {
                entry.hasInlineCredentials = true;
                entry.inlineUsername = opt.mid(5);
            } else if (opt.startsWith(QLatin1StringView("password=")) || opt.startsWith(QLatin1StringView("pass="))) {
                entry.hasInlineCredentials = true;
            } else if (opt.startsWith(QLatin1StringView("domain="))) {
                entry.inlineDomain = opt.mid(7);
            } else if (opt.startsWith(QLatin1StringView("dom="))) {
                entry.inlineDomain = opt.mid(4);
            }
        }

        entries.push_back(entry);
    }

    return entries;
}

QVector<FstabCifsEntry> FstabParser::parseFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    QTextStream stream(&file);
    return parse(stream.readAll());
}

Share FstabCifsEntry::toShareModel() const {
    Share share;
    share.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    share.server = server;
    share.shareName = shareName;
    share.mountPoint = SettingsStore::normalizeMountBase(mountPoint);

    const QString leaf = share.mountPoint.section(QLatin1Char('/'), -1);
    share.displayName = leaf.isEmpty() ? shareName : leaf;

    share.options.uid = static_cast<int>(::getuid());
    share.options.gid = static_cast<int>(::getgid());

    if (hasAutomount) {
        share.mode = MountMode::Automount;
        share.idleTimeoutSec = 600;
    } else if (hasNoauto) {
        share.mode = MountMode::Manual;
        share.idleTimeoutSec = std::nullopt;
    } else {
        share.mode = MountMode::Boot;
        share.idleTimeoutSec = std::nullopt;
    }

    if (!credentialsFile.isEmpty() || hasInlineCredentials) {
        share.auth.kind = ShareAuth::Kind::Password;
        share.auth.username = inlineUsername;
        share.auth.domain = inlineDomain;
        share.auth.credentialFile = credentialsFile;
    } else {
        share.auth.kind = ShareAuth::Kind::Guest;
    }

    for (const QString& rawOpt : options) {
        const QString opt = rawOpt.trimmed();
        if (opt.isEmpty() || opt == QLatin1StringView("defaults") || opt == QLatin1StringView("_netdev") ||
            opt == QLatin1StringView("nofail") || opt == QLatin1StringView("noauto") ||
            opt == QLatin1StringView("auto") || opt == QLatin1StringView("rw") || opt == QLatin1StringView("guest") ||
            opt == QLatin1StringView("x-systemd.automount") || opt == QLatin1StringView("iocharset=utf8") ||
            opt.startsWith(QLatin1StringView("credentials=")) || opt.startsWith(QLatin1StringView("cred=")) ||
            opt.startsWith(QLatin1StringView("username=")) || opt.startsWith(QLatin1StringView("user=")) ||
            opt.startsWith(QLatin1StringView("password=")) || opt.startsWith(QLatin1StringView("pass=")) ||
            opt.startsWith(QLatin1StringView("domain=")) || opt.startsWith(QLatin1StringView("dom="))) {
            continue;
        }

        // Hints for file managers, for systemd and for "mount" run by a user. A unit neither needs nor accepts them.
        static const QSet<QString> kOnlyForFstab = {
            QStringLiteral("user"),  QStringLiteral("users"), QStringLiteral("nouser"),
            QStringLiteral("owner"), QStringLiteral("group"), QStringLiteral("exec"),
            QStringLiteral("suid"),  QStringLiteral("dev"),   QStringLiteral("async"),
        };
        const bool isSystemdTimeout = opt.startsWith(QLatin1StringView("x-systemd.idle-timeout=")) ||
                                      opt.startsWith(QLatin1StringView("x-systemd.mount-timeout="));
        if (kOnlyForFstab.contains(opt) || opt.startsWith(QLatin1StringView("comment=")) ||
            (opt.startsWith(QLatin1StringView("x-")) && !isSystemdTimeout)) {
            continue;
        }

        if (opt == QLatin1StringView("ro")) {
            share.options.readOnly = true;
        } else if (opt == QLatin1StringView("seal")) {
            share.options.seal = true;
        } else if (opt == QLatin1StringView("nobrl")) {
            share.options.nobrl = true;
        } else if (opt == QLatin1StringView("noserverino")) {
            share.options.noserverino = true;
        } else if (opt == QLatin1StringView("mfsymlinks")) {
            share.options.mfsymlinks = true;
        } else if (opt.startsWith(QLatin1StringView("vers="))) {
            // "3" means 3.0 or newer, which is what the kernel picks by itself
            const QString version = opt.mid(5);
            const bool isAuto = version == QLatin1StringView("3") || version == QLatin1StringView("default");
            share.options.vers = isAuto ? QStringLiteral("auto") : version;
        } else if (opt.startsWith(QLatin1StringView("cache="))) {
            share.options.cache = opt.mid(6);
        } else if (opt.startsWith(QLatin1StringView("uid="))) {
            bool ok = false;
            const int v = opt.mid(4).toInt(&ok);
            if (ok) {
                share.options.uid = v;
            }
        } else if (opt.startsWith(QLatin1StringView("gid="))) {
            bool ok = false;
            const int v = opt.mid(4).toInt(&ok);
            if (ok) {
                share.options.gid = v;
            }
        } else if (opt.startsWith(QLatin1StringView("file_mode="))) {
            share.options.fileMode = opt.mid(10);
        } else if (opt.startsWith(QLatin1StringView("dir_mode="))) {
            share.options.dirMode = opt.mid(9);
        } else if (opt.startsWith(QLatin1StringView("x-systemd.idle-timeout="))) {
            const int secs = parseDurationSeconds(opt.mid(23), 600);
            share.idleTimeoutSec = (secs > 0) ? std::optional<int>(secs) : std::nullopt;
        } else if (opt.startsWith(QLatin1StringView("x-systemd.mount-timeout="))) {
            share.options.mountTimeoutSec = parseDurationSeconds(opt.mid(24), 30);
        } else {
            share.options.extra.append(opt);
        }
    }

    return share;
}

} // namespace PlasmaQoL
