// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <memory>

#include <QFile>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QTest>
#include <QWindow>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "DesktopGridConfig.h"
#include "DesktopGridModule.h"
#include "KeyCapture.h"
#include "ModuleRegistry.h"
#include "OverviewEffect.h"

class FakeWorkspace : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList windows MEMBER m_windows CONSTANT)

  Q_SIGNALS:
    void windowAdded(QObject* window);

  private:
    QVariantList m_windows;
};

namespace {

bool setGrid(PlasmaQoL::DesktopGridModule& mod, int rows, int desktops) {
    while (mod.desktopCount() < desktops && mod.addDesktop()) {
    }
    while (mod.desktopCount() > desktops &&
           mod.removeDesktop(mod.desktops().last().toMap().value(QStringLiteral("id")).toString())) {
    }
    return mod.desktopCount() == desktops && mod.setRows(rows);
}

} // namespace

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
        QCOMPARE(registry.moduleById(QStringLiteral("desktop-grid")).value(QStringLiteral("badgeCount")).toInt(), 2);

        // Apply 2x2 grid preset -> expands to 4 desktops, 2 rows, 2 cols
        QVERIFY(setGrid(mod, 2, 4));
        QCOMPARE(mod.desktopCount(), 4);
        QCOMPARE(mod.rows(), 2);
        QCOMPARE(mod.columns(), 2);

        QVERIFY(mod.renameDesktop(QStringLiteral("desk-2"), QStringLiteral("Code")));
        QCOMPARE(mod.desktops().at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Code"));

        // Wrap around toggle
        QVERIFY(mod.setWrapAround(true));
        QCOMPARE(mod.wrapAround(), true);

        // Shrink down to 1 desktop and verify last desktop cannot be deleted
        QVERIFY(setGrid(mod, 1, 1));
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

        QVERIFY(mod.applyMonitorSnapLayout(QString(), mod.tilesJsonForPreset(QStringLiteral("main-and-stack")), {}));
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
        QVERIFY(setGrid(mod, 2, 4));
        QVERIFY(mod.setWrapAround(true));
        QVERIFY(mod.applyMonitorSnapLayout(QString(), mod.tilesJsonForPreset(QStringLiteral("quad-2x2")), {}));
        QVERIFY(mod.setTilePadding(6));
        QVERIFY(mod.saveCurrentAsProfile(QStringLiteral("Work 2x2")));
        QCOMPARE(mod.profileCount(), 1);

        // Mutate grid to 1x1, then apply saved profile -> restores 2x2 + quad tiling + wrapAround!
        QVERIFY(setGrid(mod, 1, 1));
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

    void updatesViewportTabBoxSettingsAndCustomSnapZones() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString profilesPath = root.filePath(QStringLiteral("profiles.json"));

        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, profilesPath, false);

        // 1. Update Overview, Desktop Switcher, Alt+Tab TabBox, and Virtual Desktop Strip dock edge
        QVERIFY(mod.updateViewportSettings(QVariantMap{
            {QStringLiteral("overviewLayoutMode"), 2},
            {QStringLiteral("overviewIgnoreMinimized"), true},
            {QStringLiteral("overviewScreenEdge"), 5},
            {QStringLiteral("switchAnimation"), QStringLiteral("cube")},
            {QStringLiteral("tabBoxLayout"), QStringLiteral("sidebar")},
            {QStringLiteral("tabBoxCurrentDesktopOnly"), false},
            {QStringLiteral("tabBoxDelayMs"), 40},
            {QStringLiteral("desktopBarEdge"), QStringLiteral("left")},
        }));

        const QVariantMap vp = mod.viewportSettings();
        QCOMPARE(vp.value(QStringLiteral("overviewLayoutMode")).toInt(), 2);
        QCOMPARE(vp.value(QStringLiteral("switchAnimation")).toString(), QStringLiteral("cube"));
        QCOMPARE(vp.value(QStringLiteral("tabBoxLayout")).toString(), QStringLiteral("sidebar"));
        QCOMPARE(vp.value(QStringLiteral("tabBoxCurrentDesktopOnly")).toBool(), false);
        QCOMPARE(vp.value(QStringLiteral("desktopBarEdge")).toString(), QStringLiteral("left"));

        // Verify persisted in kwinrc
        const KConfig cfg(kwinPath, KConfig::SimpleConfig);
        QCOMPARE(cfg.group(QStringLiteral("TabBox")).readEntry(QStringLiteral("LayoutName"), QString()),
                 QStringLiteral("sidebar"));
        QCOMPARE(cfg.group(QStringLiteral("Plugins")).readEntry(QStringLiteral("cubeEnabled"), false), true);

        // 2. Custom Snap Zones: save, flatten leaf rects, apply to KWin, and generate Snap-to-Zone KWin script
        const QString customTiles = QStringLiteral(
            R"({"layoutDirection":"horizontal","tiles":[{"width":0.3},{"width":0.7,"layoutDirection":"vertical","tiles":[{"height":0.6},{"height":0.4}]}]})");
        const auto zones = PlasmaQoL::DesktopGridIO::flattenSnapZones(customTiles);
        QCOMPARE(zones.size(), 3);

        const QStringList zoneKeys = {QStringLiteral("Meta+Ctrl+1"), QStringLiteral("Meta+Ctrl+2"),
                                      QStringLiteral("Meta+Ctrl+3")};
        QVERIFY(mod.saveCustomSnapLayout(QString(), QStringLiteral("Coding 3-Zone"), customTiles, zoneKeys));
        QCOMPARE(mod.customSnapLayouts().size(), 1);
        QVERIFY(mod.applyMonitorSnapLayout(QString(), customTiles, zoneKeys));

        const QString snapJs = root.filePath(QStringLiteral("kwin-scripts/plasmaqol-snap-zones/contents/code/main.js"));
        QVERIFY(QFileInfo::exists(snapJs));
        QFile f(snapJs);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QString text = QString::fromUtf8(f.readAll());
        QVERIFY(text.contains(QStringLiteral("PlasmaQoL_SnapZone_")));
        QVERIFY(text.contains(QStringLiteral("\"index\":1")));
        QVERIFY(text.contains(QStringLiteral("Meta+Ctrl+3")));

        // 3. Easy Snap (Drag without Shift): generates declarative KWin 6 QML overlay & persists ElectricBorderTiling
        QVERIFY(mod.applyEasySnap(QStringLiteral("top-bar"), false, customTiles));
        QCOMPARE(mod.viewportSettings().value(QStringLiteral("easySnapMode")).toString(), QStringLiteral("top-bar"));
        QCOMPARE(mod.viewportSettings().value(QStringLiteral("electricBorderTiling")).toBool(), false);
        const QString easySnapQml =
            root.filePath(QStringLiteral("kwin-scripts/plasmaqol-easy-snap/contents/ui/main.qml"));
        QVERIFY(QFileInfo::exists(easySnapQml));
        QFile ef(easySnapQml);
        QVERIFY(ef.open(QIODevice::ReadOnly));
        const QString qmlText = QString::fromUtf8(ef.readAll());
        QVERIFY(qmlText.contains(QStringLiteral("top-bar")));
        QVERIFY(qmlText.contains(QStringLiteral("interactiveMoveResizeFinished")));
        QVERIFY(!qmlText.contains(QStringLiteral("windowList"))); // only exists in KWin's JavaScript API

        const KConfig cfgAfter(kwinPath, KConfig::SimpleConfig);
        QCOMPARE(
            cfgAfter.group(QStringLiteral("Plugins")).readEntry(QStringLiteral("plasmaqol-easy-snapEnabled"), false),
            true);
        QCOMPARE(cfgAfter.group(QStringLiteral("Windows")).readEntry(QStringLiteral("ElectricBorderTiling"), true),
                 false);

        // 4. Custom Alt+Tab Studio: installs ~/.local/share/kwin/tabbox/plasmaqol_custom & dual-switcher rules
        QVERIFY(mod.updateViewportSettings({
            {QStringLiteral("tabBoxLayout"), QStringLiteral("plasmaqol_custom")},
            {QStringLiteral("tabBoxCustomStyle"), QStringLiteral("dock")},
            {QStringLiteral("tabBoxCustomPosition"), QStringLiteral("bottom")},
            {QStringLiteral("tabBoxSwitchingMode"), 1},
            {QStringLiteral("tabBoxOrderMinimized"), 1},
            {QStringLiteral("tabBoxAltLayout"), QStringLiteral("compact")},
            {QStringLiteral("tabBoxAltCurrentDesktopOnly"), false},
        }));
        const QString switcher = root.filePath(QStringLiteral("kwin-tabbox/plasmaqol_custom"));
        QCOMPARE(readFile(switcher + QStringLiteral("/contents/ui/main.qml")),
                 readFile(QStringLiteral(":/plasmaqol/switcher/contents/ui/main.qml")));
        const QByteArray design = readFile(switcher + QStringLiteral("/contents/settings.ini"));
        QVERIFY2(design.contains("style=dock\nposition=bottom\nthumbnailWidth=240\n"), design.constData());

        const KConfig cfgTab(kwinPath, KConfig::SimpleConfig);
        QCOMPARE(cfgTab.group(QStringLiteral("TabBox")).readEntry(QStringLiteral("LayoutName"), QString()),
                 QStringLiteral("plasmaqol_custom"));
        QCOMPARE(cfgTab.group(QStringLiteral("TabBox")).readEntry(QStringLiteral("SwitchingMode"), 0), 1);
        QCOMPARE(cfgTab.group(QStringLiteral("TabBoxAlternative")).readEntry(QStringLiteral("LayoutName"), QString()),
                 QStringLiteral("compact"));

        // 5. Per-monitor snap zone layouts (writes per-output UUID in kwinrc + zonesByOutput in Easy Snap & Hotkeys)
        const QString outCfgPath = root.filePath(QStringLiteral("kwinoutputconfig.json"));
        {
            QFile of(outCfgPath);
            QVERIFY(of.open(QIODevice::WriteOnly));
            of.write(R"([{"name":"outputs","data":[)"
                     R"({"connectorName":"DP-1","uuid":"uuid-dp1"},)"
                     R"({"connectorName":"HDMI-A-1","uuid":"uuid-hdmi1"}]}])");
        }
        const QString dp1Tiles =
            QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.25},{"width":0.5},{"width":0.25}]})");
        const QString hdmiTiles =
            QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.5},{"width":0.5}]})");
        QVERIFY(mod.applyMonitorSnapLayout(QStringLiteral("DP-1"), dp1Tiles, zoneKeys));
        QVERIFY(mod.applyMonitorSnapLayout(QStringLiteral("HDMI-A-1"), hdmiTiles, zoneKeys));

        QCOMPARE(mod.monitorSnapLayout(QStringLiteral("DP-1")).value(QStringLiteral("hasCustom")).toBool(), true);
        QCOMPARE(mod.monitorSnapLayout(QStringLiteral("HDMI-A-1")).value(QStringLiteral("hasCustom")).toBool(), true);

        QFile ef2(easySnapQml);
        QVERIFY(ef2.open(QIODevice::ReadOnly));
        const QString easyMultiText = QString::fromUtf8(ef2.readAll());
        QVERIFY(easyMultiText.contains(QStringLiteral("\"DP-1\"")));
        QVERIFY(easyMultiText.contains(QStringLiteral("\"HDMI-A-1\"")));

        // 6. Window alignment detector (used when capturing an open window's size for Easy Resize)
        QCOMPARE(PlasmaQoL::DesktopGridIO::detectWindowAlignment(320, 180, 1280, 720, 0, 0, 1920, 1080),
                 QStringLiteral("center"));
        QCOMPARE(PlasmaQoL::DesktopGridIO::detectWindowAlignment(10, 10, 900, 500, 0, 0, 1920, 1080),
                 QStringLiteral("top-left"));
        QCOMPARE(PlasmaQoL::DesktopGridIO::detectWindowAlignment(1010, 570, 900, 500, 0, 0, 1920, 1080),
                 QStringLiteral("bottom-right"));
    }

    void paddingChangeKeepsCustomLayouts() {
        QTemporaryDir root;
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        seedDesktops(kwinPath, 2);
        const QString custom =
            QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.4},{"width":0.6}]})");
        {
            KConfig cfg(kwinPath, KConfig::SimpleConfig);
            tilingGroup(cfg, QStringLiteral("uuid-1"), QStringLiteral("monitor-1")).writeEntry("tiles", custom);
        }

        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, root.filePath(QStringLiteral("profiles.json")), false);
        QVERIFY(mod.setTilePadding(10));
        QCOMPARE(mod.tilePadding(), 10);

        const KConfig cfg(kwinPath, KConfig::SimpleConfig);
        const KConfigGroup saved = tilingGroup(cfg, QStringLiteral("uuid-1"), QStringLiteral("monitor-1"));
        QCOMPARE(saved.readEntry("tiles", QString()), custom);
        QCOMPARE(saved.readEntry("padding", -1), 10);
        QVERIFY(!tilingGroup(cfg, QStringLiteral("uuid-2"), QString()).hasKey("tiles"));
    }

    void nestedZonesAreConvertedToKWinUnits() {
        // Left half split again into left/right: KWin stores fractions of the screen, not of the parent.
        const QString designer = QStringLiteral(
            R"({"layoutDirection":"vertical","tiles":[{"height":0.5,"layoutDirection":"horizontal","tiles":[{"width":0.5,"layoutDirection":"vertical","tiles":[{"height":0.4},{"height":0.6}]},{"width":0.5}]},{"height":0.5}]})");
        const QJsonObject kwin =
            QJsonDocument::fromJson(PlasmaQoL::DesktopGridIO::toKWinTiles(designer).toUtf8()).object();
        const QJsonArray inner =
            kwin.value(QStringLiteral("tiles"))[0][QStringLiteral("tiles")][0][QStringLiteral("tiles")].toArray();
        QCOMPARE(inner.at(0)[QStringLiteral("height")].toDouble(), 0.2);
        QCOMPARE(inner.at(1)[QStringLiteral("height")].toDouble(), 0.3);

        const auto rects = [](const QString& tiles) {
            QStringList out;
            for (const PlasmaQoL::SnapZoneRect& z : PlasmaQoL::DesktopGridIO::flattenSnapZones(tiles)) {
                out << QStringLiteral("%1,%2 %3x%4")
                           .arg(z.x, 0, 'f', 3)
                           .arg(z.y, 0, 'f', 3)
                           .arg(z.width, 0, 'f', 3)
                           .arg(z.height, 0, 'f', 3);
            }
            return out;
        };
        const QString back = PlasmaQoL::DesktopGridIO::fromKWinTiles(PlasmaQoL::DesktopGridIO::toKWinTiles(designer));
        QCOMPARE(rects(back), rects(designer));
        QCOMPARE(rects(designer).size(), 4);

        // A split in the parent's own direction becomes one flat row, which is all KWin's tile tree can hold.
        const QString sameDirection = QStringLiteral(
            R"({"layoutDirection":"horizontal","tiles":[{"width":0.6,"layoutDirection":"horizontal","tiles":[{"width":0.5},{"width":0.5}]},{"width":0.4}]})");
        const QJsonArray flat = QJsonDocument::fromJson(PlasmaQoL::DesktopGridIO::toKWinTiles(sameDirection).toUtf8())
                                    .object()
                                    .value(QStringLiteral("tiles"))
                                    .toArray();
        QCOMPARE(flat.size(), 3);
        QCOMPARE(flat.at(0)[QStringLiteral("width")].toDouble(), 0.3);

        QVERIFY(PlasmaQoL::DesktopGridIO::toKWinTiles(QStringLiteral("{}")).isEmpty());
        QVERIFY(PlasmaQoL::DesktopGridIO::fromKWinTiles(
                    QStringLiteral(R"({"layoutDirection":"floating","tiles":[{"x":0,"y":0,"width":1,"height":1}]})"))
                    .isEmpty());
    }

    void presetIsRecognizedAfterKWinRewritesIt() {
        QCOMPARE(
            PlasmaQoL::DesktopGridIO::detectTilingPresetId(QStringLiteral(
                R"({"tiles":[{"width":0.65},{"width":0.35000000000000003,"tiles":[{"height":0.5},{"height":0.5}],"layoutDirection":"vertical"}],"layoutDirection":"horizontal"})")),
            QStringLiteral("main-and-stack"));
    }

    void monitorAndDesktopLayoutsStayIndependent() {
        QTemporaryDir root;
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        seedDesktops(kwinPath, 2);
        writeOutputs(root.filePath(QStringLiteral("kwinoutputconfig.json")),
                     R"({"connectorName":"DP-1","uuid":"uuid-dp1"},{"connectorName":"HDMI-A-1","uuid":"uuid-hdmi1"})");
        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, root.filePath(QStringLiteral("profiles.json")), false);

        const QString halves = columns({0.5, 0.5});
        const QString quarters = columns({0.25, 0.75});
        const QString thirds = columns({0.2, 0.8});
        const QStringList sharedKeys{QStringLiteral("Meta+1"), QStringLiteral("Meta+2")};
        const QStringList dpKeys{QStringLiteral("Meta+F1"), QString()};
        const QString d1 = QStringLiteral("uuid-1");
        const QString d2 = QStringLiteral("uuid-2");
        const QString dp = QStringLiteral("DP-1");
        const QString hdmi = QStringLiteral("HDMI-A-1");
        const auto snap = [&root](const QString& key, const QString& output, const QString& desktop) {
            return snappedX(root.filePath(QStringLiteral("kwin-scripts/plasmaqol-snap-zones/contents/code/main.js")),
                            key, output, desktop);
        };

        // Giving one monitor its own layout and keys leaves the shared ones working everywhere else.
        QVERIFY(mod.applyMonitorSnapLayout(QStringLiteral("__all__"), halves, sharedKeys));
        QVERIFY(mod.applyMonitorSnapLayout(dp, quarters, dpKeys));
        QCOMPARE(snap(QStringLiteral("Meta+2"), hdmi, d1), 502);
        QCOMPARE(snap(QStringLiteral("Meta+F1"), dp, d1), 4);
        QCOMPARE(snap(QStringLiteral("Meta+2"), dp, d1), -1);

        // A layout without keys borrows the shared ones by zone number.
        QVERIFY(mod.applyMonitorSnapLayout(dp, quarters, {}));
        QCOMPARE(snap(QStringLiteral("Meta+2"), dp, d1), 252);
        QCOMPARE(mod.monitorSnapLayout(dp).value(QStringLiteral("zoneShortcuts")).toStringList(), sharedKeys);

        // "Current desktop only" stays on that desktop.
        QVERIFY(mod.applyMonitorSnapLayout(QString(), thirds, sharedKeys, d2));
        QCOMPARE(snap(QStringLiteral("Meta+2"), hdmi, d2), 202);
        QCOMPARE(snap(QStringLiteral("Meta+2"), dp, d2), 202);
        QCOMPARE(snap(QStringLiteral("Meta+2"), hdmi, d1), 502);

        const KConfig cfg(kwinPath, KConfig::SimpleConfig);
        QVERIFY(tilingGroup(cfg, d1, QStringLiteral("uuid-dp1"))
                    .readEntry("tiles", QString())
                    .contains(QLatin1String("0.25")));
        QVERIFY(tilingGroup(cfg, d2, QStringLiteral("uuid-dp1"))
                    .readEntry("tiles", QString())
                    .contains(QLatin1String("0.2}")));

        // Applying to every monitor replaces all of the above, also after a restart.
        QVERIFY(mod.applyMonitorSnapLayout(QStringLiteral("__all__"), halves, sharedKeys));
        PlasmaQoL::DesktopGridModule reopened(nullptr, kwinPath, root.filePath(QStringLiteral("profiles.json")), false);
        QCOMPARE(reopened.monitorSnapLayout(dp).value(QStringLiteral("hasCustom")).toBool(), false);
        QCOMPARE(snap(QStringLiteral("Meta+2"), dp, d2), 502);

        // The page applies a preset with the hotkeys that are already set.
        QVERIFY(mod.applyMonitorSnapLayout(QStringLiteral("__all__"),
                                           mod.tilesJsonForPreset(QStringLiteral("wide-70-30")), sharedKeys));
        QCOMPARE(snap(QStringLiteral("Meta+2"), hdmi, d1), 702);
    }

    void gapsAreTheSameAsInKWin() {
        // Two halves of a 1000 px wide screen, with the numbers KWin 6.8 gives its own tiles
        const auto place = [this](int gap, const QString& key) {
            const QByteArray script = PlasmaQoL::DesktopGridIO::generateSnapZonesKWinScript(
                                          {{.output = QString(),
                                            .desktopId = QString(),
                                            .tilesJson = columns({0.5, 0.5}),
                                            .zoneShortcuts = {QStringLiteral("Meta+1"), QStringLiteral("Meta+2")}}},
                                          gap)
                                          .toUtf8();
            return snapped(script, key, QStringLiteral("DP-1"), QStringLiteral("uuid-1"));
        };
        QCOMPARE(place(10, QStringLiteral("Meta+1")), QRect(10, 10, 485, 980));
        QCOMPARE(place(10, QStringLiteral("Meta+2")), QRect(505, 10, 485, 980));
        QCOMPARE(place(0, QStringLiteral("Meta+2")), QRect(500, 0, 500, 1000));
        // An odd gap keeps its size
        QCOMPARE(place(5, QStringLiteral("Meta+2")).left() - place(5, QStringLiteral("Meta+1")).right() - 1, 5);
    }

    void designerStartsFromTheAppliedLayout() {
        QTemporaryDir root;
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        seedDesktops(kwinPath, 1);
        {
            KConfig cfg(kwinPath, KConfig::SimpleConfig);
            tilingGroup(cfg, QStringLiteral("uuid-1"), QStringLiteral("monitor-1"))
                .writeEntry("tiles", columns({0.4, 0.6}));
        }
        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, root.filePath(QStringLiteral("profiles.json")), false);
        const auto firstZone = [&mod] {
            const QString tiles =
                mod.monitorSnapLayout(QStringLiteral("__all__")).value(QStringLiteral("tilesJson")).toString();
            return PlasmaQoL::DesktopGridIO::flattenSnapZones(tiles).value(0).width;
        };
        QCOMPARE(firstZone(), 0.4); // made in Plasma's own tile editor

        QVERIFY(mod.applyMonitorSnapLayout(QString(), columns({0.3, 0.7}), {QStringLiteral("Meta+1")}));
        QCOMPARE(firstZone(), 0.3);
        QCOMPARE(mod.monitorSnapLayout(QString()).value(QStringLiteral("zoneShortcuts")).toStringList(),
                 QStringList{QStringLiteral("Meta+1")});
    }

    void connectorsSharedByTwoMonitorsHaveNoUuid() {
        QTemporaryDir root;
        const QString path = root.filePath(QStringLiteral("kwinoutputconfig.json"));
        writeOutputs(path, R"({"connectorName":"HDMI-A-1","uuid":"tv"},{"connectorName":"DP-1","uuid":"desk"},)"
                           R"({"connectorName":"HDMI-A-1","uuid":"projector"})");
        const QHash<QString, QString> uuids = PlasmaQoL::DesktopGridIO::readKWinOutputUuids(path);
        QCOMPARE(uuids.value(QStringLiteral("DP-1")), QStringLiteral("desk"));
        QVERIFY(!uuids.contains(QStringLiteral("HDMI-A-1")));
    }

    void savingUnderNewNameKeepsTheOriginal() {
        QTemporaryDir root;
        PlasmaQoL::DesktopGridModule mod(nullptr, root.filePath(QStringLiteral("kwinrc")),
                                         root.filePath(QStringLiteral("profiles.json")), false);
        QVERIFY(mod.saveCustomSnapLayout(QString(), QStringLiteral("Coding"), columns({0.5, 0.5})));
        const QString id = mod.customSnapLayouts().at(0).toMap().value(QStringLiteral("id")).toString();
        QVERIFY(mod.saveCustomSnapLayout(id, QStringLiteral("Streaming"), columns({0.3, 0.7})));
        QCOMPARE(mod.customSnapLayouts().size(), 2);
        QCOMPARE(mod.customSnapLayouts().at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("Coding"));
        QVERIFY(mod.customSnapLayouts().at(1).toMap().value(QStringLiteral("id")).toString() != id);

        QVERIFY(mod.saveCustomSnapLayout(id, QStringLiteral("Coding"), columns({0.4, 0.6})));
        QCOMPARE(mod.customSnapLayouts().size(), 2);
        QCOMPARE(mod.customSnapLayouts().at(0).toMap().value(QStringLiteral("id")).toString(), id);
    }

    void profilesRestoreCustomLayoutsAndHotkeys() {
        QTemporaryDir root;
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        seedDesktops(kwinPath, 2);
        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, root.filePath(QStringLiteral("profiles.json")), false);
        const QStringList keys{QStringLiteral("Meta+1"), QStringLiteral("Meta+2")};
        QVERIFY(mod.applyMonitorSnapLayout(QString(), columns({0.5, 0.5}), keys));
        QVERIFY(mod.applyMonitorSnapLayout(QString(), columns({0.3, 0.7}), keys, QStringLiteral("uuid-2")));
        QVERIFY(mod.saveCurrentAsProfile(QStringLiteral("Mine")));

        // Through the export file and onto recreated desktops, whose UUIDs are new.
        const QString exported = root.filePath(QStringLiteral("export.json"));
        QVERIFY(mod.exportProfilesToFile(exported).value(QStringLiteral("ok")).toBool());
        QVERIFY(mod.importProfilesFromFile(exported).value(QStringLiteral("ok")).toBool());
        QVERIFY(mod.applyMonitorSnapLayout(QString(), mod.tilesJsonForPreset(QStringLiteral("quad-2x2")), {}));
        QVERIFY(setGrid(mod, 1, 1));
        QVERIFY(mod.applyProfile(mod.profiles().at(0).toMap().value(QStringLiteral("id")).toString()));

        const QString secondId = mod.desktops().at(1).toMap().value(QStringLiteral("id")).toString();
        QVERIFY(secondId != QStringLiteral("uuid-2"));
        const QString js = root.filePath(QStringLiteral("kwin-scripts/plasmaqol-snap-zones/contents/code/main.js"));
        QCOMPARE(snappedX(js, QStringLiteral("Meta+2"), QStringLiteral("DP-1"), QStringLiteral("uuid-1")), 502);
        QCOMPARE(snappedX(js, QStringLiteral("Meta+2"), QStringLiteral("DP-1"), secondId), 302);
    }

    void viewportSettingsWriteOnlyWhatChanged() {
        QTemporaryDir root;
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        PlasmaQoL::DesktopGridModule mod(nullptr, kwinPath, root.filePath(QStringLiteral("profiles.json")), false);
        QCOMPARE(mod.viewportSettings().value(QStringLiteral("slideHorizontalGap")).toInt(), 45);
        QCOMPARE(mod.viewportSettings().value(QStringLiteral("osdEnabled")).toBool(), false);

        QVERIFY(mod.updateViewportSettings({{QStringLiteral("tabBoxDelayMs"), 40}}));
        const KConfig cfg(kwinPath, KConfig::SimpleConfig);
        QCOMPARE(cfg.group(QStringLiteral("TabBox")).keyList(), QStringList{QStringLiteral("DelayTime")});
        QCOMPARE(cfg.groupList(), QStringList{QStringLiteral("TabBox")});
    }

    void recordedKeysMatchWhatKWinReports_data() {
        QTest::addColumn<int>("key");
        QTest::addColumn<Qt::KeyboardModifiers>("mods");
        QTest::addColumn<QString>("expected");
        const Qt::KeyboardModifiers metaShift = Qt::MetaModifier | Qt::ShiftModifier;
        QTest::newRow("symbol") << int(Qt::Key_Exclam) << metaShift << QStringLiteral("Meta+!");
        QTest::newRow("letter") << int(Qt::Key_W) << metaShift << QStringLiteral("Meta+Shift+W");
        QTest::newRow("function") << int(Qt::Key_F5) << metaShift << QStringLiteral("Meta+Shift+F5");
        QTest::newRow("arrow") << int(Qt::Key_Left) << metaShift << QStringLiteral("Meta+Shift+Left");
        QTest::newRow("space") << int(Qt::Key_Space) << metaShift << QStringLiteral("Meta+Shift+Space");
        QTest::newRow("backtab") << int(Qt::Key_Backtab) << Qt::KeyboardModifiers(Qt::MetaModifier)
                                 << QStringLiteral("Meta+Shift+Tab");
        QTest::newRow("digit") << int(Qt::Key_1) << Qt::KeyboardModifiers(Qt::MetaModifier) << QStringLiteral("Meta+1");
        QTest::newRow("modifier only") << int(Qt::Key_Shift) << metaShift << QString();
    }

    void recordedKeysMatchWhatKWinReports() {
        QFETCH(int, key);
        QFETCH(Qt::KeyboardModifiers, mods);
        QFETCH(QString, expected);
        QCOMPARE(PlasmaQoL::portableKeySequence(key, mods.toInt()), expected);
    }

    void builtInPresetsRespectKWinsMinimumTileSize() {
        using IO = PlasmaQoL::DesktopGridIO;
        for (const auto& preset : IO::builtInTilingPresets()) {
            for (const auto& zone : IO::flattenSnapZones(preset.tilesJson)) {
                QVERIFY2(std::min(zone.width, zone.height) >= 0.15, qPrintable(preset.id));
            }
        }
    }

    void easySnapScriptLoadsNextToKWinsOwnTypes() {
        // KWin exports a "Window" that cannot be created, which must not hide the one from QtQuick.
        FakeWorkspace workspace;
        qmlRegisterUncreatableType<QObject>("org.kde.kwin", 3, 0, "Window", QStringLiteral("Managed by KWin"));
        qmlRegisterSingletonInstance("org.kde.kwin", 3, 0, "Workspace", &workspace);
        QQmlEngine engine;
        const auto layout = PlasmaQoL::SnapAssignment{
            .output = {}, .desktopId = {}, .tilesJson = columns({0.5, 0.5}), .zoneShortcuts = {}};
        for (const QString& mode : {QStringLiteral("overlay"), QStringLiteral("top-bar")}) {
            QQmlComponent component(&engine);
            component.setData(PlasmaQoL::DesktopGridIO::generateEasySnapKWinQml({layout}, mode, 4).toUtf8(), QUrl());
            const std::unique_ptr<QObject> script(component.create());
            QVERIFY2(script != nullptr, qPrintable(component.errorString()));

            // The zones have to be on the screen as well: Qt never shows a window whose parent item has no window.
            const auto visibleWindows = [] {
                return std::ranges::count_if(QGuiApplication::topLevelWindows(), &QWindow::isVisible);
            };
            QCOMPARE(visibleWindows(), 0);
            script->setProperty("overlayVisible", true);
            QCOMPARE(visibleWindows(), 1); // all zones, or the bar at the top
            script->setProperty("hoveredZoneIndex", 0);
            QCOMPARE(visibleWindows(), mode == QLatin1StringView("overlay") ? 1 : 2); // the bar adds a preview
            script->setProperty("overlayVisible", false);
            QTRY_COMPARE(visibleWindows(), 0);
        }
    }

    void resizeHotkeysPlaceTheWindow_data() {
        QTest::addColumn<QString>("position");
        QTest::addColumn<bool>("percentage");
        QTest::addColumn<QString>("expected");
        // The window starts full screen at 900,20 on a 1000x800 work area at 100,50 and becomes 400x200 (or 40%x25%)
        QTest::newRow("center") << "center" << false << "400,350 400x200";
        QTest::newRow("left") << "left" << false << "100,350 400x200";
        QTest::newRow("right") << "right" << true << "700,350 400x200";
        QTest::newRow("top left") << "top-left" << true << "100,50 400x200";
        QTest::newRow("bottom right") << "bottom-right" << false << "700,650 400x200";
        QTest::newRow("keep, moved back onto the screen") << "keep" << false << "700,50 400x200";
    }

    void resizeHotkeysPlaceTheWindow() {
        QFETCH(QString, position);
        QFETCH(bool, percentage);
        QFETCH(QString, expected);
        const PlasmaQoL::WindowResizePreset preset{
            .id = QStringLiteral("p"),
            .name = QStringLiteral("Preset"),
            .width = percentage ? 40 : 400,
            .height = percentage ? 25 : 200,
            .percentage = percentage,
            .position = position,
            .shortcut = QStringLiteral("Meta+1"),
        };
        QJSEngine js;
        js.evaluate(QStringLiteral(R"(
            var press, KWin = { MaximizeArea: 0 };
            var win = {
                fullScreen: true, get resizeable() { return !this.fullScreen; }, setMaximize: function() {},
                frameGeometry: { x: 900, y: 20, width: 1200, height: 900 },
            };
            var workspace = {
                activeWindow: win, clientArea: function() { return { x: 100, y: 50, width: 1000, height: 800 }; },
            };
            function registerShortcut(id, text, key, callback) { press = callback; }
        )"));
        const QJSValue loaded = js.evaluate(PlasmaQoL::DesktopGridIO::generateResizeKWinScript({preset}));
        QVERIFY2(!loaded.isError(), qPrintable(loaded.toString()));
        const QJSValue placed =
            js.evaluate(QStringLiteral("press(); const g = win.frameGeometry; `${g.x},${g.y} ${g.width}x${g.height}`"));
        QCOMPARE(placed.toString(), expected);
    }

  private:
    static QByteArray readFile(const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("missing: ") + path.toUtf8();
    }

    static void seedDesktops(const QString& kwinPath, int count) {
        KConfig cfg(kwinPath, KConfig::SimpleConfig);
        KConfigGroup d = cfg.group(QStringLiteral("Desktops"));
        d.writeEntry("Number", count);
        for (int i = 1; i <= count; ++i) {
            d.writeEntry(QStringLiteral("Id_%1").arg(i), QStringLiteral("uuid-%1").arg(i));
        }
    }

    static void writeOutputs(const QString& path, const QByteArray& entries) {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"([{"name":"outputs","data":[)" + entries + "]}]");
    }

    template <typename Config>
    static KConfigGroup tilingGroup(Config& cfg, const QString& desktop, const QString& output) {
        return cfg.group(QStringLiteral("Tiling")).group(desktop).group(output);
    }

    static QString columns(const QList<double>& widths) {
        QJsonArray tiles;
        for (const double w : widths) {
            tiles.append(QJsonObject{{QStringLiteral("width"), w}});
        }
        return QString::fromUtf8(
            QJsonDocument(QJsonObject{{QStringLiteral("layoutDirection"), QStringLiteral("horizontal")},
                                      {QStringLiteral("tiles"), tiles}})
                .toJson(QJsonDocument::Compact));
    }

    /// Run the generated snap script against a fake 1000 px wide workspace and press `key`.
    /// Returns the window's new x (zone start + half of the 4 px gap), or -1 if it didn't move.
    static int snappedX(const QString& scriptPath, const QString& key, const QString& output, const QString& desktop) {
        QFile f(scriptPath);
        return f.open(QIODevice::ReadOnly) ? snapped(f.readAll(), key, output, desktop).x() : -2;
    }

    static QRect snapped(const QByteArray& script, const QString& key, const QString& output, const QString& desktop) {
        QJSEngine js;
        js.evaluate(QStringLiteral(R"(
            var actions = {}, KWin = { MaximizeArea: 0 };
            // KWin calls a full screen window not resizable
            var win = {
                fullScreen: true, get resizeable() { return !this.fullScreen; },
                output: { name: '%1' }, setMaximize: function() {}, frameGeometry: { x: -1 },
            };
            var workspace = {
                activeWindow: win, currentDesktop: { id: '%2' },
                clientArea: function() { return { x: 0, y: 0, width: 1000, height: 1000 }; },
            };
            function registerShortcut(id, text, key, callback) { actions[key] = callback; }
        )")
                        .arg(output, desktop));
        const QJSValue loaded = js.evaluate(QString::fromUtf8(script));
        if (loaded.isError()) {
            qWarning() << loaded.toString();
            return QRect(-3, 0, 0, 0);
        }
        const QJSValue place =
            js.evaluate(QStringLiteral("if (actions['%1']) actions['%1'](); win.frameGeometry").arg(key));
        const auto number = [&place](const char* name) { return place.property(QLatin1StringView(name)).toInt(); };
        return {number("x"), number("y"), number("width"), number("height")};
    }

  private Q_SLOTS:
    void overviewLayoutFitsWindowsInProportion() {
        QFile file(QStringLiteral(":/plasmaqol/overview/contents/code/layout.js"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QJSEngine js;
        QVERIFY(!js.evaluate(QString::fromUtf8(file.readAll())).isError());

        // Every window stays inside its group's frame, keeps its shape, isn't enlarged and overlaps no other.
        const QJSValue problems = js.evaluate(QStringLiteral(R"(
            (function () {
                const found = [];
                const options = { gap: 24, padding: 16, headerHeight: 40, labelHeight: 30, emptyWidth: 180 };
                const box = { x: 200, y: 80, width: 1400, height: 900 };
                for (const counts of [[1], [2, 2, 2], [7, 1], [1, 0, 12, 3], [8, 0, 0, 1], [0, 0, 0], [30], [1, 1, 1, 1, 1, 1, 1, 1, 1]]) {
                    let id = 0;
                    const groups = counts.map((count, key) => ({ key: key, windows: Array.from({ length: count }, () => {
                        ++id;
                        return { id: "w" + id, width: 300 + id * 137 % 1500, height: 200 + id * 91 % 900 };
                    }) }));
                    const placed = placeGroups(groups, box, options);
                    const all = [];
                    groups.forEach((group, index) => {
                        const frame = placed.frames[index];
                        for (const win of group.windows) {
                            const r = placed.rects[win.id];
                            if (!r) { found.push(counts + ": missing " + win.id); continue; }
                            if (r.x < frame.x || r.y < frame.y + options.headerHeight - 0.01
                                || r.x + r.width > frame.x + frame.width + 0.01
                                || r.y + r.height + options.labelHeight > frame.y + frame.height + 0.01)
                                found.push(counts + ": outside " + win.id);
                            if (Math.abs(r.width / r.height - win.width / win.height) > 0.01)
                                found.push(counts + ": distorted " + win.id);
                            if (r.width > win.width + 0.01) found.push(counts + ": enlarged " + win.id);
                            for (const o of all)
                                if (r.x < o.x + o.width && o.x < r.x + r.width && r.y < o.y + o.height && o.y < r.y + r.height)
                                    found.push(counts + ": overlap " + win.id);
                            all.push(r);
                        }
                        // Empty groups stay wide enough to drop a window on, but leave the room to the others.
                        if (group.windows.length === 0 && counts.some(count => count > 0)
                            && Math.abs(frame.width - options.emptyWidth) > 0.01)
                            found.push(counts + ": empty group is " + frame.width + " wide");
                        if (frame.x + frame.width > box.x + box.width + 0.01 || frame.y + frame.height > box.y + box.height + 0.01)
                            found.push(counts + ": frame outside");
                    });
                }
                return found.join("; ");
            })())"));
        QVERIFY2(!problems.isError(), qPrintable(problems.toString()));
        QCOMPARE(problems.toString(), QString());

        const auto eval = [&js](const char* code) { return js.evaluate(QString::fromUtf8(code)).toString(); };
        QCOMPARE(eval("Object.keys(placeGroups([], {x: 0, y: 0, width: 9, height: 9}, {gap: 1}).rects).length"),
                 QStringLiteral("0"));
        QCOMPARE(eval("appName('org.kde.kwrite', 'notes.txt \u2014 KWrite')"), QStringLiteral("KWrite"));
        QCOMPARE(eval("appName('org.kde.dolphin.desktop', 'Home')"), QStringLiteral("Dolphin"));
        QCOMPARE(eval("matches('Notes - KWrite', 'kwr  not')"), QStringLiteral("true"));
        QCOMPARE(eval("matches('Notes - KWrite', 'kate')"), QStringLiteral("false"));

        js.evaluate(
            QStringLiteral("var grid = {a: {x: 0, y: 0, width: 9, height: 9}, b: {x: 20, y: 1, width: 9, height: 9},"
                           "c: {x: 0, y: 20, width: 9, height: 9}}; var ids = ['a', 'b', 'c'];"));
        QCOMPARE(eval("neighbour(grid, ids, 'a', 1, 0)"), QStringLiteral("b"));
        QCOMPARE(eval("neighbour(grid, ids, 'a', 0, 1)"), QStringLiteral("c"));
        QCOMPARE(eval("neighbour(grid, ids, 'a', -1, 0)"), QStringLiteral("a"));
        QCOMPARE(eval("neighbour(grid, ids, '', 0, 1)"), QStringLiteral("a"));
    }

    void overviewSettingsRoundTripAndIgnoreBadValues() {
        QTemporaryDir root;
        const QString kwinRc = root.filePath(QStringLiteral("kwinrc"));
        const PlasmaQoL::OverviewSettings defaults = PlasmaQoL::OverviewEffect::readSettings(kwinRc);
        QCOMPARE(defaults, PlasmaQoL::OverviewSettings());

        const PlasmaQoL::OverviewSettings changed = defaults.with({
            {QStringLiteral("barEdge"), QStringLiteral("bottom")},
            {QStringLiteral("barSize"), 9999},
            {QStringLiteral("groupBy"), QStringLiteral("app")},
            {QStringLiteral("background"), QStringLiteral("../../evil")},
            {QStringLiteral("showSearch"), false},
            {QStringLiteral("allMonitors"), true},
            {QStringLiteral("screenEdge"), 3},
            {QStringLiteral("unknown"), 1},
        });
        QCOMPARE(changed.barEdge, QStringLiteral("bottom"));
        QCOMPARE(changed.barSize, 320);
        QCOMPARE(changed.background, QStringLiteral("blur"));
        QCOMPARE(changed.showSearch, false);
        QCOMPARE(changed.allMonitors, true);
        QCOMPARE(changed.screenEdge, 3);
        QVERIFY(PlasmaQoL::OverviewEffect::writeSettings(kwinRc, changed));
        QCOMPARE(PlasmaQoL::OverviewEffect::readSettings(kwinRc), changed);
    }

    void overviewReplacesPlasmasAndGivesItBack_data() {
        QTest::addColumn<QString>("plasmaEdge"); // Raw entry, null = none
        QTest::addColumn<int>("edge");
        QTest::newRow("Plasma's default corner") << QString() << 7;
        QTest::newRow("another corner") << QStringLiteral("3") << 3;
        QTest::newRow("switched off") << QStringLiteral("9") << -1;
    }

    void overviewReplacesPlasmasAndGivesItBack() {
        QFETCH(QString, plasmaEdge);
        QFETCH(int, edge);
        QTemporaryDir root;
        const QString kwinRc = root.filePath(QStringLiteral("kwinrc"));
        const auto plasmaEntry = [&kwinRc] { return PlasmaQoL::OverviewEffect::readPlasmaScreenEdge(kwinRc); };
        if (!plasmaEdge.isNull()) {
            KConfig cfg(kwinRc, KConfig::SimpleConfig);
            cfg.group(QStringLiteral("Effect-overview")).writeEntry("BorderActivate", plasmaEdge);
        }
        const auto makeModule = [&] {
            return std::make_unique<PlasmaQoL::DesktopGridModule>(
                nullptr, kwinRc, root.filePath(QStringLiteral("profiles.json")), false);
        };

        const QString installedMain =
            root.filePath(QStringLiteral("kwin-effects/plasmaqol-overview/contents/ui/main.qml"));
        auto mod = makeModule();
        QVERIFY(!mod->overviewEnabled());
        QCOMPARE(mod->overviewSettings().value(QStringLiteral("screenEdge")).toInt(), edge);
        QVERIFY(!mod->snapshot().contains(QStringLiteral("overview")));

        // Plasma's own setting, so it is saved with or without our overview and stays when ours is given back.
        QVERIFY(!KConfig(kwinRc, KConfig::SimpleConfig).hasGroup(QStringLiteral("Windows")));
        QVERIFY(mod->updateViewportSettings({{QStringLiteral("desktopsPerMonitor"), true}}));
        QVERIFY(KConfig(kwinRc, KConfig::SimpleConfig)
                    .group(QStringLiteral("Windows"))
                    .readEntry("PerOutputVirtualDesktops", false));

        QVariantMap design = mod->overviewSettings();
        design.insert(QStringLiteral("barEdge"), QStringLiteral("right"));
        QVERIFY(mod->applyOverview(design));
        QVERIFY(mod->overviewEnabled());
        QCOMPARE(readFile(installedMain), readFile(QStringLiteral(":/plasmaqol/overview/contents/ui/main.qml")));
        QCOMPARE(plasmaEntry(), QStringLiteral("9"));

        // Still there after a restart, and an outdated copy of the effect is replaced.
        QFile effect(installedMain);
        QVERIFY(effect.open(QIODevice::WriteOnly | QIODevice::Truncate));
        effect.close();
        mod = makeModule();
        QVERIFY(mod->overviewEnabled());
        QCOMPARE(readFile(installedMain), readFile(QStringLiteral(":/plasmaqol/overview/contents/ui/main.qml")));
        QCOMPARE(mod->overviewSettings(), design);

        // Changing the design again must not forget what Plasma had.
        design.insert(QStringLiteral("gap"), 40);
        QVERIFY(mod->applyOverview(design));
        const QJsonObject snapshot = mod->snapshot();
        QCOMPARE(
            snapshot.value(QStringLiteral("viewport")).toObject().value(QStringLiteral("overviewScreenEdge")).toInt(),
            edge);
        QVERIFY(mod->restorePlasmaOverview());
        QVERIFY(!mod->overviewEnabled());
        QCOMPARE(plasmaEntry(), plasmaEdge);
        QCOMPARE(plasmaEntry().isNull(), plasmaEdge.isNull());
        QCOMPARE(mod->overviewSettings().value(QStringLiteral("barEdge")).toString(), QStringLiteral("right"));

        // Switched off in System Settings: Plasma's Overview is still without its screen edge at that point.
        const auto switchOffElsewhere = [&] {
            KConfig cfg(kwinRc, KConfig::SimpleConfig);
            cfg.group(QStringLiteral("Plugins")).writeEntry("plasmaqol-overviewEnabled", false);
            cfg.sync();
            mod = makeModule();
        };
        QVERIFY(mod->applyOverview(design));
        switchOffElsewhere();
        QVERIFY(!mod->overviewEnabled());
        QVERIFY(mod->applyOverview(design));
        QVERIFY(mod->restorePlasmaOverview());
        QCOMPARE(plasmaEntry(), plasmaEdge);

        // An edge that was chosen in the meantime counts more than the remembered one.
        QVERIFY(mod->applyOverview(design));
        switchOffElsewhere();
        QVERIFY(
            PlasmaQoL::OverviewEffect::writeEnabled(kwinRc, false, {.keys = {}, .screenEdge = QStringLiteral("3")}));
        QVERIFY(mod->applyOverview(design));
        QVERIFY(mod->restorePlasmaOverview());
        QCOMPARE(plasmaEntry(), QStringLiteral("3"));

        // Restore on another PC, and once more on the same one.
        QTemporaryDir other;
        PlasmaQoL::DesktopGridModule target(nullptr, other.filePath(QStringLiteral("kwinrc")),
                                            other.filePath(QStringLiteral("profiles.json")), false);
        for (int i = 0; i < 2; ++i) {
            const QVariantMap result = target.restoreSnapshot(snapshot);
            QVERIFY2(result.value(QStringLiteral("ok")).toBool(),
                     qPrintable(result.value(QStringLiteral("error")).toString()));
            QVERIFY(target.overviewEnabled());
            QCOMPARE(target.overviewSettings(), design);
            QVERIFY(target.viewportSettings().value(QStringLiteral("desktopsPerMonitor")).toBool());
        }
        QVERIFY(target.restorePlasmaOverview());
        QCOMPARE(target.viewportSettings().value(QStringLiteral("overviewScreenEdge")).toInt(), edge);
    }
};

QTEST_MAIN(TestDesktopGrid)
#include "TestDesktopGrid.moc"
