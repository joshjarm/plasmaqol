// SPDX-License-Identifier: GPL-3.0-or-later

#include <QTest>

#include "MountInfoReader.h"

class TestMountInfoReader : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void parsesCifsSmb3AndAutofsEntries() {
        const QString sample = QStringLiteral(
            "30 1 0:26 / / rw,relatime shared:1 - btrfs /dev/nvme0n1p3 rw,compress=zstd:1\n"
            "412 30 0:68 / /var/mnt/media rw,relatime shared:244 - cifs //truenas.local/media "
            "rw,vers=3.1.1,cache=strict,uid=1000,gid=1000\n"
            "413 30 0:69 / /var/mnt/My\\040Backups rw,relatime - autofs systemd-1 rw,fd=52,pgrp=1,timeout=600\n"
            "414 30 0:70 / /var/mnt/clips ro,relatime shared:245 master:12 - smb3 //GAMING-PC/Clips ro,vers=3.0\n");

        const auto entries = PlasmaQoL::MountInfoReader::parse(sample);
        QCOMPARE(entries.size(), 3);

        QCOMPARE(entries.at(0).mountPoint, QStringLiteral("/var/mnt/media"));
        QCOMPARE(entries.at(0).isCifs(), true);
        QCOMPARE(entries.at(0).source, QStringLiteral("//truenas.local/media"));
        QVERIFY(entries.at(0).superOptions.contains(QStringLiteral("vers=3.1.1")));

        QCOMPARE(entries.at(1).mountPoint, QStringLiteral("/var/mnt/My Backups"));
        QCOMPARE(entries.at(1).isAutofs(), true);
        QCOMPARE(entries.at(1).isCifs(), false);

        QCOMPARE(entries.at(2).mountPoint, QStringLiteral("/var/mnt/clips"));
        QCOMPARE(entries.at(2).isCifs(), true);
        QCOMPARE(entries.at(2).fsType, QStringLiteral("smb3"));
    }
};

QTEST_MAIN(TestMountInfoReader)
#include "TestMountInfoReader.moc"
