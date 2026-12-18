// SPDX-License-Identifier: GPL-3.0-or-later

#include <QProcess>
#include <QStandardPaths>
#include <QTest>

#include "SystemdEscape.h"

class TestSystemdEscape : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void escapesStandardAndSpecialPaths() {
        QCOMPARE(PlasmaQoL::systemdEscapePath(QStringLiteral("/var/mnt/media")), QStringLiteral("var-mnt-media"));
        QCOMPARE(PlasmaQoL::systemdEscapePath(QStringLiteral("/var/mnt/my-media")),
                 QStringLiteral("var-mnt-my\\x2dmedia"));
        QCOMPARE(PlasmaQoL::systemdEscapePath(QStringLiteral("/var/mnt/Game Clips")),
                 QStringLiteral("var-mnt-Game\\x20Clips"));
        QCOMPARE(PlasmaQoL::systemdEscapePath(QStringLiteral("/.hidden/dir")), QStringLiteral("\\x2ehidden-dir"));
        QCOMPARE(PlasmaQoL::systemdEscapePath(QStringLiteral("/")), QStringLiteral("-"));
        QCOMPARE(PlasmaQoL::systemdUnitName(QStringLiteral("/var/mnt/photos"), QStringLiteral("mount")),
                 QStringLiteral("var-mnt-photos.mount"));
        QCOMPARE(PlasmaQoL::systemdUnitName(QStringLiteral("/var/mnt/photos"), QStringLiteral("automount")),
                 QStringLiteral("var-mnt-photos.automount"));
    }

    void escapesSystemdSpecifiers() {
        QCOMPARE(PlasmaQoL::systemdEscapeSpecifiers(QStringLiteral("//server/100%_backup")),
                 QStringLiteral("//server/100%%_backup"));
    }

    void matchesRealSystemdEscapeBinary() {
        const QString bin = QStandardPaths::findExecutable(QStringLiteral("systemd-escape"));
        if (bin.isEmpty()) {
            QSKIP("systemd-escape binary not installed in test environment");
        }

        const QStringList cases = {
            QStringLiteral("/var/mnt/media"),
            QStringLiteral("/var/mnt/my-nas_01"),
            QStringLiteral("/var/mnt/Game Clips"),
            QStringLiteral("/var/mnt/100%"),
            QStringLiteral("/var/mnt/a.b:c"),
            QStringLiteral("/.dotroot/sub"),
            QStringLiteral("/"),
        };

        for (const QString& path : cases) {
            QProcess proc;
            proc.start(bin, {QStringLiteral("-p"), path});
            QVERIFY(proc.waitForFinished(3000));
            QCOMPARE(proc.exitCode(), 0);
            const QString expected = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
            QCOMPARE(PlasmaQoL::systemdEscapePath(path), expected);
        }
    }
};

QTEST_MAIN(TestSystemdEscape)
#include "TestSystemdEscape.moc"
