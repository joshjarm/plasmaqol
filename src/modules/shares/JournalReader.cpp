// SPDX-License-Identifier: GPL-3.0-or-later

#include "JournalReader.h"

#include <algorithm>

#include <QDateTime>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVector>

namespace PlasmaQoL {

namespace {

struct TimestampedLine {
    QDateTime ts;
    QString text;
    int order = 0;
};

QDateTime parseShortIsoTimestamp(const QString& line) {
    const QString firstToken = line.section(QLatin1Char(' '), 0, 0);
    return QDateTime::fromString(firstToken, Qt::ISODate);
}

QString runJournalctl(const QStringList& args) {
    const QString bin = QStandardPaths::findExecutable(QStringLiteral("journalctl"));
    if (bin.isEmpty()) {
        return {};
    }
    QProcess proc;
    proc.start(bin, args);
    if (!proc.waitForFinished(4000)) {
        proc.kill();
        return {};
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return {};
    }
    return QString::fromUtf8(proc.readAllStandardOutput());
}

} // namespace

QString JournalReader::mergeUnitAndKernelLogs(const QString& unitLog, const QString& kernelCifsLog,
                                              const QString& serverHost) {
    QVector<TimestampedLine> merged;
    QVector<QDateTime> unitTimestamps;
    int seq = 0;

    for (const QString& raw : unitLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (raw.startsWith(QLatin1StringView("-- "))) {
            continue;
        }
        const QDateTime ts = parseShortIsoTimestamp(raw);
        if (ts.isValid()) {
            unitTimestamps.push_back(ts);
        }
        merged.push_back({.ts = ts, .text = raw, .order = seq++});
    }

    if (!kernelCifsLog.isEmpty() && !unitTimestamps.isEmpty()) {
        for (const QString& raw : kernelCifsLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            if (raw.startsWith(QLatin1StringView("-- ")) ||
                !raw.contains(QLatin1StringView("CIFS"), Qt::CaseInsensitive)) {
                continue;
            }
            const QDateTime kts = parseShortIsoTimestamp(raw);
            if (!kts.isValid()) {
                continue;
            }
            const bool nearMount = std::ranges::any_of(
                unitTimestamps, [&](const QDateTime& uts) { return std::abs(uts.secsTo(kts)) <= 3; });
            const bool mentionsServer = !serverHost.isEmpty() && raw.contains(serverHost, Qt::CaseInsensitive);
            if (nearMount || mentionsServer) {
                merged.push_back({.ts = kts, .text = raw, .order = seq++});
            }
        }
    }

    std::ranges::stable_sort(merged, [](const TimestampedLine& a, const TimestampedLine& b) {
        if (a.ts.isValid() && b.ts.isValid() && a.ts != b.ts) {
            return a.ts < b.ts;
        }
        return a.order < b.order;
    });

    QStringList out;
    out.reserve(merged.size());
    for (const TimestampedLine& item : merged) {
        out.append(item.text);
    }
    return out.join(QLatin1Char('\n'));
}

QString JournalReader::readShareLogs(const QString& mountUnitName, const QString& automountUnitName,
                                     const QString& serverHost, int maxLines) {
    QStringList unitArgs = {
        QStringLiteral("-u"),
        mountUnitName,
        QStringLiteral("-n"),
        QString::number(maxLines),
        QStringLiteral("--output=short-iso"),
        QStringLiteral("--no-pager"),
    };
    if (!automountUnitName.isEmpty()) {
        unitArgs.append({QStringLiteral("-u"), automountUnitName});
    }

    const QString unitLog = runJournalctl(unitArgs);

    const QString kernelLog = runJournalctl({
        QStringLiteral("-k"),
        QStringLiteral("-g"),
        QStringLiteral("CIFS"),
        QStringLiteral("-n"),
        QStringLiteral("40"),
        QStringLiteral("--output=short-iso"),
        QStringLiteral("--no-pager"),
    });

    return mergeUnitAndKernelLogs(unitLog, kernelLog, serverHost);
}

} // namespace PlasmaQoL
