// SPDX-License-Identifier: GPL-3.0-or-later

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "SettingsStore.h"

class TestSettingsStore : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void loadsDefaultsAndPersistsChanges() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgPath = dir.filePath(QStringLiteral("plasmaqolrc"));

        {
            PlasmaQoL::SettingsStore store(cfgPath);
            QCOMPARE(store.windowWidth(), 1200);
            QCOMPARE(store.windowHeight(), 760);
            QCOMPARE(store.defaultMountBase(), QStringLiteral("/var/mnt"));
            QCOMPARE(store.trayEnabled(), true);
            QCOMPARE(store.startAtLogin(), false);
            QCOMPARE(store.activeFilter(), QStringLiteral("all"));

            store.setWindowWidth(1400);
            store.setWindowHeight(900);
            store.setDefaultMountBase(QStringLiteral("/var/mnt/nas/"));
            store.setTrayEnabled(false);
            store.setStartAtLogin(true);
            store.setActiveFilter(QStringLiteral("problems"));
        }

        {
            PlasmaQoL::SettingsStore reloaded(cfgPath);
            QCOMPARE(reloaded.windowWidth(), 1400);
            QCOMPARE(reloaded.windowHeight(), 900);
            QCOMPARE(reloaded.defaultMountBase(), QStringLiteral("/var/mnt/nas"));
            QCOMPARE(reloaded.trayEnabled(), false);
            QCOMPARE(reloaded.startAtLogin(), true);
            QCOMPARE(reloaded.activeFilter(), QStringLiteral("problems"));

            reloaded.resetToDefaults();
            QCOMPARE(reloaded.windowWidth(), 1200);
            QCOMPARE(reloaded.defaultMountBase(), QStringLiteral("/var/mnt"));
            QCOMPARE(reloaded.activeFilter(), QStringLiteral("all"));
        }
    }

    void normalizesAtomicMountPaths() {
        QCOMPARE(PlasmaQoL::SettingsStore::normalizeMountBase(QStringLiteral("/mnt")), QStringLiteral("/var/mnt"));
        QCOMPARE(PlasmaQoL::SettingsStore::normalizeMountBase(QStringLiteral("/mnt/media/")),
                 QStringLiteral("/var/mnt/media"));
        QCOMPARE(PlasmaQoL::SettingsStore::normalizeMountBase(QStringLiteral("  /var/mnt/shares/// ")),
                 QStringLiteral("/var/mnt/shares"));
        QCOMPARE(PlasmaQoL::SettingsStore::normalizeMountBase(QStringLiteral("relative/path")),
                 QStringLiteral("/var/mnt"));
        QCOMPARE(PlasmaQoL::SettingsStore::normalizeMountBase(QStringLiteral("")), QStringLiteral("/var/mnt"));
    }

    void clampsInvalidDimensionsAndFilter() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        PlasmaQoL::SettingsStore store(dir.filePath(QStringLiteral("plasmaqolrc")));

        store.setWindowWidth(100);
        QCOMPARE(store.windowWidth(), 700);
        store.setWindowHeight(99999);
        QCOMPARE(store.windowHeight(), 2160);

        store.setActiveFilter(QStringLiteral("bogus"));
        QCOMPARE(store.activeFilter(), QStringLiteral("all"));
    }

    void correctedMountFolderIsShownAgain() {
        QTemporaryDir dir;
        PlasmaQoL::SettingsStore store(dir.filePath(QStringLiteral("plasmaqolrc")));
        QSignalSpy changed(&store, &PlasmaQoL::SettingsStore::defaultMountBaseChanged);

        // The value in use stays the same, but the text field has to replace what was typed.
        store.setDefaultMountBase(QStringLiteral("not a path"));
        QCOMPARE(store.defaultMountBase(), QStringLiteral("/var/mnt"));
        QCOMPARE(changed.count(), 1);
        store.setDefaultMountBase(QStringLiteral("/var/mnt"));
        QCOMPARE(changed.count(), 1);
    }
};

QTEST_MAIN(TestSettingsStore)
#include "TestSettingsStore.moc"
