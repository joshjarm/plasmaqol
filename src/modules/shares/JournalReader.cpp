// SPDX-License-Identifier: GPL-3.0-or-later

#include "JournalReader.h"

#include <algorithm>

#include <QDateTime>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThreadPool>
#include <QVector>

namespace PlasmaQoL {

namespace {

struct TimestampedLine {
    QDateTime ts;
    QString rawTimestamp;
    QString text;
    int order = 0;
};

QDateTime parseShortIsoTimestamp(const QString& line, QString* rawTokenOut = nullptr) {
    const QString firstToken = line.section(QLatin1Char(' '), 0, 0);
    if (rawTokenOut != nullptr) {
        *rawTokenOut = firstToken;
    }
    QDateTime dt = QDateTime::fromString(firstToken, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(firstToken, Qt::ISODate);
    }
    return dt;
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
        QString rawTs;
        const QDateTime ts = parseShortIsoTimestamp(raw, &rawTs);
        if (ts.isValid()) {
            unitTimestamps.push_back(ts);
        }
        merged.push_back({.ts = ts, .rawTimestamp = rawTs, .text = raw, .order = seq++});
    }

    if (!kernelCifsLog.isEmpty() && !unitTimestamps.isEmpty()) {
        for (const QString& raw : kernelCifsLog.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
            if (raw.startsWith(QLatin1StringView("-- ")) ||
                !raw.contains(QLatin1StringView("CIFS"), Qt::CaseInsensitive)) {
                continue;
            }
            // If the kernel line explicitly names a UNC server (//host/...) and doesn't match serverHost, skip it.
            if (!serverHost.isEmpty() && raw.contains(QLatin1StringView("//")) &&
                !raw.contains(QLatin1StringView("//") + serverHost, Qt::CaseInsensitive)) {
                continue;
            }
            QString rawTs;
            const QDateTime kts = parseShortIsoTimestamp(raw, &rawTs);
            if (!kts.isValid()) {
                continue;
            }
            const bool nearMount = std::ranges::any_of(
                unitTimestamps, [&](const QDateTime& uts) { return std::abs(uts.secsTo(kts)) <= 3; });
            if (nearMount) {
                merged.push_back({.ts = kts, .rawTimestamp = rawTs, .text = raw, .order = seq++});
            }
        }
    }

    std::ranges::stable_sort(merged, [](const TimestampedLine& a, const TimestampedLine& b) {
        if (a.ts.isValid() && b.ts.isValid()) {
            if (a.ts != b.ts) {
                return a.ts < b.ts;
            }
            // Preserve microsecond precision from short-iso-precise when within the same millisecond.
            if (a.rawTimestamp != b.rawTimestamp) {
                return a.rawTimestamp < b.rawTimestamp;
            }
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
        QStringLiteral("--output=short-iso-precise"),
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
        QStringLiteral("--output=short-iso-precise"),
        QStringLiteral("--no-pager"),
    });

    return mergeUnitAndKernelLogs(unitLog, kernelLog, serverHost);
}

void JournalReader::readShareLogsAsync(const QString& mountUnitName, const QString& automountUnitName,
                                       const QString& serverHost, int maxLines, QObject* context,
                                       std::function<void(QString)> callback) {
    QPointer<QObject> guard(context);
    QThreadPool::globalInstance()->start(
        [mountUnitName, automountUnitName, serverHost, maxLines, guard, cb = std::move(callback)]() mutable {
            QString logs = readShareLogs(mountUnitName, automountUnitName, serverHost, maxLines);
            if (!guard) {
                return;
            }
            QMetaObject::invokeMethod(
                guard.data(),
                [guard, cb = std::move(cb), logs = std::move(logs)]() mutable {
                    if (guard && cb) {
                        cb(std::move(logs));
                    }
                },
                Qt::QueuedConnection);
        });
}

} // namespace PlasmaQoL
