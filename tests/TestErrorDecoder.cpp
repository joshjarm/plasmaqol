// SPDX-License-Identifier: GPL-3.0-or-later

#include <QTest>

#include <KLocalizedString>

#include "ErrorDecoder.h"
#include "JournalReader.h"

class TestErrorDecoder : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void decodesAllCoreMountCifsAndKernelErrors() {
        PlasmaQoL::Share share;
        share.displayName = QStringLiteral("Game Clips");
        share.server = QStringLiteral("GAMING-PC");
        share.shareName = QStringLiteral("Clips");
        share.mountPoint = QStringLiteral("/var/mnt/clips");
        share.auth.kind = PlasmaQoL::ShareAuth::Kind::Password;
        share.auth.username = QStringLiteral("clips");

        // Error 13 + STATUS_LOGON_FAILURE
        {
            const auto d =
                PlasmaQoL::ErrorDecoder::decode(QStringLiteral("kernel: CIFS: 0xc000006d STATUS_LOGON_FAILURE\n"
                                                               "mount[123]: mount error(13): Permission denied\n"),
                                                share, true);
            QVERIFY(d.recognized);
            QVERIFY(d.title.contains(QStringLiteral("Wrong password")));
            QVERIFY(d.technicalSummary.contains(QStringLiteral("STATUS_LOGON_FAILURE")));
            QVERIFY(!d.fixes.isEmpty());
            QCOMPARE(d.fixes.at(0).actionId, QStringLiteral("update_password"));
        }

        // Error 13 + STATUS_ACCESS_DENIED (distinguished from wrong password!)
        {
            const auto d =
                PlasmaQoL::ErrorDecoder::decode(QStringLiteral("kernel: CIFS: 0xc0000022 STATUS_ACCESS_DENIED\n"
                                                               "mount[123]: mount error(13): Permission denied\n"),
                                                share, true);
            QVERIFY(d.recognized);
            QVERIFY(d.title.contains(QStringLiteral("not allowed")));
        }

        // Error 2 (No such file or directory)
        {
            const auto d =
                PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(2): No such file or directory"), share);
            QVERIFY(d.recognized);
            QVERIFY(d.title.contains(QStringLiteral("not found")));
        }

        // Error 112 (Host is down — reachable vs unreachable)
        {
            const auto mismatch =
                PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(112): Host is down"), share, true);
            QVERIFY(mismatch.recognized);
            QVERIFY(mismatch.title.contains(QStringLiteral("SMB version")));

            const auto offline =
                PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(112): Host is down"), share, false);
            QVERIFY(offline.recognized);
            QVERIFY(offline.title.contains(QStringLiteral("offline")));
        }

        // Error 95, 115, 6, 22, 16
        QVERIFY(PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(95): Operation not supported"), share)
                    .recognized);
        QVERIFY(PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(115): Operation now in progress"), share)
                    .recognized);
        QVERIFY(PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(6): could not resolve address"), share)
                    .recognized);
        QVERIFY(PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(22): Invalid argument"), share).recognized);
        QVERIFY(PlasmaQoL::ErrorDecoder::decode(QStringLiteral("mount error(16): Device or resource busy"), share)
                    .recognized);
    }

    void offersOnlyFixesThatFitTheProtocol() {
        PlasmaQoL::Share share;
        share.server = QStringLiteral("nas.local");
        share.shareName = QStringLiteral("srv/media");
        const QString refused = QStringLiteral("mount error(111): could not connect to nas.local");
        const QString unknown = QStringLiteral("something nobody has seen before");
        const auto actions = [&share](const QString& log) {
            QStringList ids;
            for (const PlasmaQoL::DiagnosticFix& fix : PlasmaQoL::ErrorDecoder::decode(log, share, true).fixes) {
                ids.append(fix.actionId);
            }
            return ids;
        };
        QVERIFY(actions(unknown).contains(QStringLiteral("test_connection")));

        share.protocol = PlasmaQoL::ShareProtocol::Nfs;
        for (const QString& log : {refused, unknown, QStringLiteral("mount error(13): Permission denied")}) {
            const QStringList ids = actions(log);
            QVERIFY(!ids.isEmpty());
            for (const QString& id : ids) {
                QVERIFY2(id == QLatin1StringView("retry") || id == QLatin1StringView("edit_options"), qPrintable(id));
            }
        }
        const PlasmaQoL::DecodedError error = PlasmaQoL::ErrorDecoder::decode(refused, share, true);
        QVERIFY2(error.shortSummary.contains(QStringLiteral("2049")), qPrintable(error.shortSummary));
        QVERIFY(!error.explanation.contains(QStringLiteral("SMB")));
    }

    void correlatesKernelCifsLogsWithUnitTimestamps() {
        const QString unitLog =
            QStringLiteral("2026-12-18T09:12:04-0500 bazzite systemd[1]: Mounting var-mnt-clips.mount...\n"
                           "2026-12-18T09:12:05-0500 bazzite mount[48211]: mount error(13): Permission denied\n");
        const QString kernelLog =
            QStringLiteral("2026-12-18T08:00:00-0500 bazzite kernel: CIFS: unrelated old message\n"
                           "2026-12-18T09:12:04-0500 bazzite kernel: CIFS: 0xc000006d STATUS_LOGON_FAILURE\n");

        const QString merged =
            PlasmaQoL::JournalReader::mergeUnitAndKernelLogs(unitLog, kernelLog, QStringLiteral("GAMING-PC"));
        QVERIFY(merged.contains(QStringLiteral("STATUS_LOGON_FAILURE")));
        QVERIFY(!merged.contains(QStringLiteral("unrelated old message")));

        // Verify reversed short-iso-precise kernel output sorts ascending and ignores older mounts on the same host.
        const QString preciseUnit = QStringLiteral(
            "2026-12-18T16:19:10.400000-05:00 bazzite systemd[1]: Mounting var-mnt-pqolprivate.mount...\n"
            "2026-12-18T16:19:10.420000-05:00 bazzite mount[516]: mount error(13): Permission denied\n");
        const QString reversedKernel = QStringLiteral(
            "2026-12-18T16:19:10.411657-05:00 bazzite kernel: CIFS: VFS: cifs_mount failed w/return code = -13\n"
            "2026-12-18T16:19:10.411572-05:00 bazzite kernel: CIFS: Status code returned 0xc000006d "
            "STATUS_LOGON_FAILURE\n"
            "2026-12-18T16:15:13.100000-05:00 bazzite kernel: CIFS: Attempting to mount //127.0.0.1/public\n");
        const QString preciseMerged =
            PlasmaQoL::JournalReader::mergeUnitAndKernelLogs(preciseUnit, reversedKernel, QStringLiteral("127.0.0.1"));
        QVERIFY(!preciseMerged.contains(QStringLiteral("//127.0.0.1/public")));
        const qsizetype statusPos = preciseMerged.indexOf(QStringLiteral("STATUS_LOGON_FAILURE"));
        const qsizetype failedPos = preciseMerged.indexOf(QStringLiteral("cifs_mount failed"));
        QVERIFY(statusPos >= 0 && failedPos > statusPos);
    }
};

QTEST_MAIN(TestErrorDecoder)
#include "TestErrorDecoder.moc"
