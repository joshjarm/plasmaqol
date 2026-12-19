// SPDX-License-Identifier: GPL-3.0-or-later

#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "DesktopGridConfig.h"
#include "DesktopGridModule.h"
#include "ModuleRegistry.h"

class TestDesktopGrid : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void managesVirtualDesktopGridAndProtectsLastDesktop() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString profilesPath = root.filePath(QStringLiteral("profiles.json"));

        {
            KConfig cfg(kwinPath, KConfig::SimpleConfig);
            KConfigGroup d = cfg.group(QStringLiteral("Desktops"));
            d.writeEntry(QStringLiteral("Number"), 2);
            d.writeEntry(QStringLiteral("Rows"), 1);
            d.writeEntry(QStringLiteral("Id_1"), QStringLiteral("desk-1"));
            d.writeEntry(QStringLiteral("Name_1"), QStringLiteral("Main"));
            d.writeEntry(QStringLiteral("Id_2"), QStringLiteral("desk-2"));
            d.writeEntry(QStringLiteral("Name_2"), QStringLiteral("Chat"));
            QVERIFY(cfg.sync());
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::DesktopGridModule mod(&registry, kwinPath, profilesPath, false);

        QCOMPARE(mod.desktopCount(), 2);
        QCOMPARE(mod.rows(), 1);
        QCOMPARE(mod.columns(), 2);
        QCOMPARE(registry.moduleById(QStringLiteral("desktop-grid")).value(QStringLiteral("isReady")).toBool(), true);
        QCOMPARE(registry.moduleById(QStringLiteral("desktop-grid")).value(QStringLiteral("badgeCount")).toInt(), 2);

        // Apply 2x2 grid preset -> expands to 4 desktops, 2 rows, 2 cols
        QVERIFY(mod.applyGridDimensions(2, 2));
        QCOMPARE(mod.desktopCount(), 4);
        QCOMPARE(mod.rows(), 2);
        QCOMPARE(mod.columns(), 2);

        // Rename and switch
        QVERIFY(mod.renameDesktop(QStringLiteral("desk-2"), QStringLiteral("Code")));
        QVERIFY(mod.switchToDesktop(QStringLiteral("desk-2")));
        QCOMPARE(mod.currentDesktopId(), QStringLiteral("desk-2"));

        // Wrap around toggle
        QVERIFY(mod.setWrapAround(true));
        QCOMPARE(mod.wrapAround(), true);

        // Shrink down to 1 desktop and verify last desktop cannot be deleted
        QVERIFY(mod.applyGridDimensions(1, 1));
        QCOMPARE(mod.desktopCount(), 1);
        QVERIFY(!mod.removeDesktop(mod.currentDesktopId()));
        QCOMPARE(mod.desktopCount(), 1);
    }

    void appliesPlasmaTilingPresetsAndPaddingAcrossOutputs() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString profilesPath = root.filePath(QStringLiteral("profiles.json"));

        {
            KConfig cfg(kwinPath, KConfig::SimpleConfig);
            KConfigGroup d = cfg.group(QStringLiteral("Desktops"));
            d.writeEntry(QStringLiteral("Number"), 2);
            d.writeEntry(QStringLiteral("Rows"), 1);
            d.writeEntry(QStringLiteral("Id_1"), QStringLiteral("uuid-a"));
            d.writeEntry(QStringLiteral("Name_1"), QStringLiteral("Work"));
            d.writeEntry(QStringLiteral("Id_2"), QStringLiteral("uuid-b"));
            d.writeEntry(QStringLiteral("Name_2"), QStringLiteral("Media"));

            // Seed an existing monitor-specific tiling group to ensure it also updates.
            KConfigGroup outGrp =
                cfg.group(QStringLiteral("Tiling")).group(QStringLiteral("uuid-a")).group(QStringLiteral("monitor-1"));
            outGrp.writeEntry(QStringLiteral("padding"), 2);
            outGrp.writeEntry(
                QStringLiteral("tiles"),
                QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.5},{"width":0.5}]})"));
            QVERIFY(cfg.sync());
        }

        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, profilesPath, false);
        QCOMPARE(mod.activeTilingPresetId(), QStringLiteral("split-50-50"));
        QCOMPARE(mod.tilePadding(), 2);

        QVERIFY(mod.applyTilingPreset(QStringLiteral("main-and-stack")));
        QCOMPARE(mod.activeTilingPresetId(), QStringLiteral("main-and-stack"));

        QVERIFY(mod.setTilePadding(8));
        QCOMPARE(mod.tilePadding(), 8);

        const KConfig check(kwinPath, KConfig::SimpleConfig);
        const KConfigGroup mon1 =
            check.group(QStringLiteral("Tiling")).group(QStringLiteral("uuid-a")).group(QStringLiteral("monitor-1"));
        QCOMPARE(mon1.readEntry(QStringLiteral("padding"), -1), 8);
        QCOMPARE(PlasmaQoL::DesktopGridIO::detectTilingPresetId(mon1.readEntry(QStringLiteral("tiles"), QString())),
                 QStringLiteral("main-and-stack"));
    }

    void savesAppliesAndRoundTripsProfilesJson() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString profilesPath = root.filePath(QStringLiteral("profiles.json"));

        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, profilesPath, false);
        QVERIFY(mod.applyGridDimensions(2, 2));
        QVERIFY(mod.setWrapAround(true));
        QVERIFY(mod.applyTilingPreset(QStringLiteral("quad-2x2")));
        QVERIFY(mod.setTilePadding(6));
        QVERIFY(mod.saveCurrentAsProfile(QStringLiteral("Work 2x2")));
        QCOMPARE(mod.profileCount(), 1);

        // Mutate grid to 1x1, then apply saved profile -> restores 2x2 + quad tiling + wrapAround!
        QVERIFY(mod.applyGridDimensions(1, 1));
        QVERIFY(mod.setWrapAround(false));
        QCOMPARE(mod.desktopCount(), 1);

        const QString profId = mod.profiles().first().toMap().value(QStringLiteral("id")).toString();
        QVERIFY(mod.applyProfile(profId));
        QCOMPARE(mod.desktopCount(), 4);
        QCOMPARE(mod.rows(), 2);
        QCOMPARE(mod.wrapAround(), true);
        QCOMPARE(mod.activeTilingPresetId(), QStringLiteral("quad-2x2"));
        QCOMPARE(mod.tilePadding(), 6);

        // Export & import into a fresh profiles store
        const QString exportPath = root.filePath(QStringLiteral("grid-export.json"));
        const QVariantMap expRes = mod.exportProfilesToFile(exportPath);
        QVERIFY(expRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(expRes.value(QStringLiteral("count")).toInt(), 1);

        const QString profilesPath2 = root.filePath(QStringLiteral("profiles-2.json"));
        PlasmaQoL::DesktopGridModule mod2(nullptr, kwinPath, profilesPath2, false);
        QCOMPARE(mod2.profileCount(), 0);
        const QVariantMap impRes = mod2.importProfilesFromFile(exportPath);
        QVERIFY(impRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(impRes.value(QStringLiteral("imported")).toInt(), 1);
        QCOMPARE(mod2.profileCount(), 1);

        // Reject malformed / wrong format JSON
        const PlasmaQoL::DesktopGridImportResult bad =
            PlasmaQoL::DesktopGridIO::parseProfilesJson(QByteArrayLiteral(R"({"format":"other","version":1})"));
        QVERIFY(!bad.ok);
    }

    void managesEasyWindowResizePresetsAndGeneratesKWinScript() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString profilesPath = root.filePath(QStringLiteral("profiles.json"));

        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, profilesPath, false);
        QCOMPARE(mod.resizePresetCount(), 5); // 5 built-in presets

        QVERIFY(mod.saveResizePreset(QVariantMap{
            {QStringLiteral("id"), QStringLiteral("custom-stream")},
            {QStringLiteral("name"), QStringLiteral("Stream 1080p")},
            {QStringLiteral("width"), 1920},
            {QStringLiteral("height"), 1080},
            {QStringLiteral("percentage"), false},
            {QStringLiteral("position"), QStringLiteral("center")},
            {QStringLiteral("shortcut"), QStringLiteral("Meta+Alt+9")},
        }));
        QCOMPARE(mod.resizePresetCount(), 6);

        // Verify KWin 6 script package and kwinrc [Plugins] enablement were written
        const QString jsPath =
            root.filePath(QStringLiteral("kwin-scripts/plasmaqol-easy-resize/contents/code/main.js"));
        QVERIFY(QFileInfo::exists(jsPath));
        QFile jsFile(jsPath);
        QVERIFY(jsFile.open(QIODevice::ReadOnly));
        const QString jsText = QString::fromUtf8(jsFile.readAll());
        QVERIFY(jsText.contains(QStringLiteral("registerShortcut(")));
        QVERIFY(jsText.contains(QStringLiteral("Stream 1080p")));
        QVERIFY(jsText.contains(QStringLiteral("Meta+Alt+9")));

        const KConfig cfg(kwinPath, KConfig::SimpleConfig);
        QCOMPARE(cfg.group(QStringLiteral("Plugins")).readEntry(QStringLiteral("plasmaqol-easy-resizeEnabled"), false),
                 true);

        // Delete custom preset
        QVERIFY(mod.deleteResizePreset(QStringLiteral("custom-stream")));
        QCOMPARE(mod.resizePresetCount(), 5);
    }
};

QTEST_MAIN(TestDesktopGrid)
#include "TestDesktopGrid.moc"
