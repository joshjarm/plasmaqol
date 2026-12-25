// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "ActivitiesModule.h"
#include "DesktopGridModule.h"
#include "KRunnerProvider.h"
#include "RdpSetup.h"
#include "ReadinessDoctor.h"
#include "RemoteDesktopModule.h"
#include "ShortcutsModule.h"
#include "StartMenuModule.h"
#include "SuiteBundleManager.h"
#include "TerminalKeysModule.h"
#include "TitleBarsModule.h"
#include "WidgetsModule.h"

namespace {

void writeFile(const QString& path, const QByteArray& content) {
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(content), content.size());
}

QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QString columns(double first) {
    return QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":%1},{"width":%2}]})")
        .arg(first)
        .arg(1.0 - first);
}

/// The settings folders of one computer, with the three modules that a snapshot restores piece by piece.
class FakePc {
  public:
    FakePc(const QString& desktopIdPrefix, int desktopCount, const QStringList& installedApps) {
        {
            KConfig cfg(path("kwinrc"), KConfig::SimpleConfig);
            KConfigGroup d = cfg.group(QStringLiteral("Desktops"));
            d.writeEntry("Number", desktopCount);
            for (int i = 1; i <= desktopCount; ++i) {
                d.writeEntry(QStringLiteral("Id_%1").arg(i), QStringLiteral("%1-%2").arg(desktopIdPrefix).arg(i));
                d.writeEntry(QStringLiteral("Name_%1").arg(i), QStringLiteral("%1 %2").arg(desktopIdPrefix).arg(i));
            }
        }
        for (const QString& app : installedApps) {
            writeFile(path("sys-apps/") + app, "[Desktop Entry]\nType=Application\nName=App\nExec=app\n"
                                               "Categories=Game;\n");
            // Offline, the Shortcuts module only looks in its own applications folder.
            writeFile(path("applications/") + app, "[Desktop Entry]\nType=Application\nName=App\nExec=app\n");
        }
        writeFile(path("kglobalshortcutsrc"), "[kwin]\n_k_friendly_name=KWin\nExpose=Ctrl+F9,Ctrl+F9,Windows\n");
        writeFile(path("statsrc"), "[Favorites-org.kde.plasma.kickoff.favorites.instance-1-global]\n"
                                   "ordering=applications:default.desktop\n");

        grid = std::make_unique<PlasmaQoL::DesktopGridModule>(nullptr, path("kwinrc"), path("grid.json"), false);
        shortcuts = std::make_unique<PlasmaQoL::ShortcutsModule>(nullptr, path("kglobalshortcutsrc"), false,
                                                                 path("applications"), path("kxmlgui5"));
        startMenu = std::make_unique<PlasmaQoL::StartMenuModule>(nullptr, path("user-apps"),
                                                                 QStringList{path("sys-apps")}, false, path("statsrc"),
                                                                 path("menus/apps.menu"), path("directories"));
        bundle = std::make_unique<PlasmaQoL::SuiteBundleManager>(PlasmaQoL::SuiteModules{
            .shares = nullptr,
            .desktopGrid = grid.get(),
            .shortcuts = shortcuts.get(),
            .startMenu = startMenu.get(),
            .titleBars = nullptr,
            .terminalKeys = nullptr,
            .widgets = nullptr,
        });
    }

    QString path(const char* relative) const { return m_root.filePath(QString::fromLatin1(relative)); }

    QStringList files(const char* folder, const QString& pattern) const {
        return QDir(path(folder)).entryList({pattern}, QDir::Files);
    }

    QString globalKey(const QString& desktopId) const {
        const KConfig cfg(path("kglobalshortcutsrc"), KConfig::SimpleConfig);
        return cfg.group(QStringLiteral("services")).group(desktopId).readEntry("_launch", QString());
    }

    QStringList favorites() const {
        QStringList ids;
        for (const QVariant& f : startMenu->favorites()) {
            ids.append(f.toMap().value(QStringLiteral("desktopId")).toString());
        }
        return ids;
    }

    QVariantMap menuLocation(const QString& id) const {
        for (const QVariant& l : startMenu->menuLocations()) {
            if (l.toMap().value(QStringLiteral("id")).toString() == id) {
                return l.toMap();
            }
        }
        return {};
    }

    std::unique_ptr<PlasmaQoL::DesktopGridModule> grid;
    std::unique_ptr<PlasmaQoL::ShortcutsModule> shortcuts;
    std::unique_ptr<PlasmaQoL::StartMenuModule> startMenu;
    std::unique_ptr<PlasmaQoL::SuiteBundleManager> bundle;

  private:
    QTemporaryDir m_root;
};

QString errorsOf(const QVariantMap& result) {
    return result.value(QStringLiteral("errors")).toStringList().join(QStringLiteral("; "));
}

} // namespace

class TestSuiteBundle : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void exportsPreviewsAndRestoresFullSuiteSnapshot() {
        QTemporaryDir srcRoot;
        QTemporaryDir dstRoot;
        QVERIFY(srcRoot.isValid());
        QVERIFY(dstRoot.isValid());

        // Set up source modules in isolated temp dirs (offline / non-DBus mode)
        PlasmaQoL::DesktopGridModule srcGrid(nullptr, srcRoot.filePath(QStringLiteral("kwinrc")),
                                             srcRoot.filePath(QStringLiteral("grid.json")), false);
        QVERIFY(srcGrid.saveCurrentAsProfile(QStringLiteral("Work 2x2")));

        PlasmaQoL::TitleBarsModule srcTitleBars(nullptr, srcRoot.filePath(QStringLiteral("kwinrc")),
                                                srcRoot.filePath(QStringLiteral("kwinrulesrc")),
                                                srcRoot.filePath(QStringLiteral("breezerc")), false);
        srcTitleBars.setBorderlessMaximized(true);

        PlasmaQoL::TerminalKeysModule srcTerminal(
            nullptr, srcRoot.filePath(QStringLiteral("konsole")), {}, srcRoot.filePath(QStringLiteral("konsolerc")),
            srcRoot.filePath(QStringLiteral(".inputrc")), srcRoot.filePath(QStringLiteral(".bashrc")));
        srcTerminal.setHistoryPrefixSearch(true);
        srcTerminal.setDisableBell(true);

        PlasmaQoL::WidgetsModule srcWidgets(nullptr, srcRoot.filePath(QStringLiteral("plasmoids")), false);
        QVERIFY(srcWidgets.installWidget(QStringLiteral("io.github.joshjarm.plasmaqol.shares.widget")));

        PlasmaQoL::SuiteBundleManager srcBundle(PlasmaQoL::SuiteModules{
            .shares = nullptr,
            .desktopGrid = &srcGrid,
            .shortcuts = nullptr,
            .startMenu = nullptr,
            .titleBars = &srcTitleBars,
            .terminalKeys = &srcTerminal,
            .widgets = &srcWidgets,
        });

        const QString bundlePath = srcRoot.filePath(QStringLiteral("pc.plasmaqol.json"));
        const QVariantMap expRes = srcBundle.exportBundleToFile(bundlePath);
        QVERIFY2(expRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(expRes.value(QStringLiteral("error")).toString()));
        QCOMPARE(expRes.value(QStringLiteral("moduleCount")).toInt(), 4);

        // Preview bundle
        const QVariantMap prevRes = srcBundle.previewBundleFile(bundlePath);
        QVERIFY(prevRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(prevRes.value(QStringLiteral("modules")).toList().size(), 4);

        // Restore into a completely fresh destination directory
        PlasmaQoL::DesktopGridModule dstGrid(nullptr, dstRoot.filePath(QStringLiteral("kwinrc")),
                                             dstRoot.filePath(QStringLiteral("grid.json")), false);
        PlasmaQoL::TitleBarsModule dstTitleBars(nullptr, dstRoot.filePath(QStringLiteral("kwinrc")),
                                                dstRoot.filePath(QStringLiteral("kwinrulesrc")),
                                                dstRoot.filePath(QStringLiteral("breezerc")), false);
        PlasmaQoL::TerminalKeysModule dstTerminal(
            nullptr, dstRoot.filePath(QStringLiteral("konsole")), {}, dstRoot.filePath(QStringLiteral("konsolerc")),
            dstRoot.filePath(QStringLiteral(".inputrc")), dstRoot.filePath(QStringLiteral(".bashrc")));
        PlasmaQoL::WidgetsModule dstWidgets(nullptr, dstRoot.filePath(QStringLiteral("plasmoids")), false);

        PlasmaQoL::SuiteBundleManager dstBundle(PlasmaQoL::SuiteModules{
            .shares = nullptr,
            .desktopGrid = &dstGrid,
            .shortcuts = nullptr,
            .startMenu = nullptr,
            .titleBars = &dstTitleBars,
            .terminalKeys = &dstTerminal,
            .widgets = &dstWidgets,
        });

        const QVariantMap impRes = dstBundle.importBundleFromFile(bundlePath);
        QVERIFY2(impRes.value(QStringLiteral("ok")).toBool(),
                 qPrintable(impRes.value(QStringLiteral("errors")).toStringList().join(QStringLiteral("; "))));
        QCOMPARE(impRes.value(QStringLiteral("restoredModules")).toInt(), 4);

        // Verify restored state across all 4 modules
        QCOMPARE(dstGrid.profileCount(), 1);
        QCOMPARE(dstTitleBars.borderlessMaximized(), true);
        QCOMPARE(dstTerminal.historyPrefixSearch(), true);
        QCOMPARE(dstTerminal.disableBell(), true);
        QCOMPARE(dstWidgets.installedCompanionCount(), 1);
    }

    void restoresTheWholeSetupOnAnotherPc() {
        const QString game = QStringLiteral("org.example.game.desktop");
        const QString onlyOld = QStringLiteral("org.example.onlyold.desktop");
        const FakePc oldPc(QStringLiteral("old"), 3, {game, onlyOld});

        // Snap layouts: one for every desktop, another for the third one.
        const QStringList zoneKeys{QStringLiteral("Meta+1"), QStringLiteral("Meta+2")};
        QVERIFY(oldPc.grid->applyMonitorSnapLayout(QString(), columns(0.5), zoneKeys));
        QVERIFY(oldPc.grid->applyMonitorSnapLayout(QString(), columns(0.3), zoneKeys, QStringLiteral("old-3")));
        QVERIFY(oldPc.grid->saveCustomSnapLayout(QString(), QStringLiteral("Coding"), columns(0.4), zoneKeys));
        QVERIFY(oldPc.grid->setTilePadding(12));
        QVERIFY(oldPc.grid->applyEasySnap(QStringLiteral("overlay"), false, QString()));
        QVERIFY(oldPc.grid->updateViewportSettings({{QStringLiteral("tabBoxDelayMs"), 40}}));
        QVERIFY(oldPc.grid->deleteResizePreset(QStringLiteral("hd-720p")));
        QVERIFY(oldPc.grid->saveResizePreset({{QStringLiteral("name"), QStringLiteral("Chat")},
                                              {QStringLiteral("width"), 500},
                                              {QStringLiteral("height"), 900},
                                              {QStringLiteral("shortcut"), QStringLiteral("Meta+Alt+1")}}));

        // Every kind of shortcut.
        QVERIFY(oldPc.shortcuts->setShortcut(QStringLiteral("kwin"), QStringLiteral("Expose"),
                                             {QStringLiteral("Meta+Tab")}));
        QVERIFY(oldPc.shortcuts->createCommandShortcut(QStringLiteral("Today"), QStringLiteral("date +%d > ~/today"),
                                                       QStringLiteral("clock"), QStringLiteral("Meta+T")));
        QVERIFY(oldPc.shortcuts->createCommandShortcut(QStringLiteral("No key"), QStringLiteral("true"), QString(),
                                                       QString()));
        QVERIFY(oldPc.shortcuts->createAppShortcut(game, QStringLiteral("Meta+G")));
        QVERIFY(oldPc.shortcuts->createAppShortcut(onlyOld, QStringLiteral("Meta+O")));
        QVERIFY(oldPc.shortcuts->createAppScopedShortcut(QStringLiteral("Record"), QStringLiteral("echo 100%"),
                                                         QString(), game, QStringLiteral("Game"),
                                                         QStringLiteral("Meta+Alt+R")));
        writeFile(oldPc.path("kxmlgui5/konsole/konsoleui.rc"),
                  "<gui name=\"konsole\" version=\"9\">\n <MenuBar><Action name=\"new-tab\"/></MenuBar>\n"
                  " <ActionProperties/>\n</gui>\n");
        QVERIFY(oldPc.shortcuts->setKXmlGuiShortcut(oldPc.path("kxmlgui5/konsole/konsoleui.rc"),
                                                    QStringLiteral("new-tab"), QStringLiteral("Ctrl+T")));

        // Start Menu.
        QVERIFY(oldPc.startMenu->addFavorite(onlyOld));
        QVERIFY(oldPc.startMenu->addFavorite(game));
        QVERIFY(oldPc.startMenu->moveFavorite(2, 0));
        QVERIFY(oldPc.startMenu->removeFavorite(QStringLiteral("default.desktop")));
        QVERIFY(oldPc.startMenu->createCustomCategory(QStringLiteral("Streaming"), QStringLiteral("package")));
        QVERIFY(oldPc.startMenu->moveAppToCategory(game, QStringLiteral("custom:Streaming")));
        QVERIFY(oldPc.startMenu->editCategory(QStringLiteral("custom:Streaming"), QStringLiteral("Broadcast"),
                                              QStringLiteral("camera-video"), QStringLiteral("Go live")));
        QVERIFY(oldPc.startMenu->editCategory(QStringLiteral("Games"), QStringLiteral("Arcade"),
                                              QStringLiteral("input-gaming"), QString()));

        const QString file = oldPc.path("pc.plasmaqol.json");
        QVERIFY(oldPc.bundle->exportBundleToFile(file).value(QStringLiteral("ok")).toBool());
        for (const QVariant& m : oldPc.bundle->previewBundleFile(file).value(QStringLiteral("modules")).toList()) {
            const bool isShortcuts = m.toMap().value(QStringLiteral("id")).toString() == QLatin1StringView("shortcuts");
            QCOMPARE(m.toMap().value(QStringLiteral("commandCount")).toInt(), isShortcuts ? 3 : 0);
        }

        const FakePc newPc(QStringLiteral("new"), 1, {game});
        const QVariantMap result = newPc.bundle->importBundleFromFile(file);
        QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(errorsOf(result)));
        QCOMPARE(result.value(QStringLiteral("restoredModules")).toInt(), 3);
        QCOMPARE(result.value(QStringLiteral("commands")).toInt(), 2);
        QCOMPARE(result.value(QStringLiteral("skipped")).toInt(), 1); // the key of the app that isn't installed

        // The third desktop had its own layout, so this PC gets a third desktop. Its ID differs from the old one.
        QCOMPARE(newPc.grid->desktopCount(), 3);
        const QVariantMap third = newPc.grid->desktops().at(2).toMap();
        QCOMPARE(third.value(QStringLiteral("name")).toString(), QStringLiteral("old 3"));
        const QString thirdId = third.value(QStringLiteral("id")).toString();
        QVERIFY(!thirdId.startsWith(QLatin1StringView("old")));
        const QString zones = readFile(newPc.path("kwin-scripts/plasmaqol-snap-zones/contents/code/main.js"));
        QVERIFY(zones.contains(thirdId));
        QVERIFY(zones.contains(QStringLiteral("Meta+2")));
        QVERIFY(!zones.contains(QStringLiteral("old-3")));
        QCOMPARE(newPc.grid->tilePadding(), 12);
        QVERIFY(QFileInfo::exists(newPc.path("kwin-scripts/plasmaqol-easy-snap/contents/ui/main.qml")));
        const QVariantMap viewport = newPc.grid->viewportSettings();
        QCOMPARE(viewport.value(QStringLiteral("easySnapMode")).toString(), QStringLiteral("overlay"));
        QCOMPARE(viewport.value(QStringLiteral("electricBorderTiling")).toBool(), false);
        QCOMPARE(viewport.value(QStringLiteral("tabBoxDelayMs")).toInt(), 40);
        QCOMPARE(newPc.grid->customSnapLayouts(), oldPc.grid->customSnapLayouts());
        QCOMPARE(newPc.grid->resizePresets(), oldPc.grid->resizePresets()); // the deleted built-in stays deleted
        QVERIFY(readFile(newPc.path("kwin-scripts/plasmaqol-easy-resize/contents/code/main.js"))
                    .contains(QStringLiteral("Chat")));

        QVERIFY(readFile(newPc.path("kglobalshortcutsrc")).contains(QStringLiteral("Expose=Meta+Tab")));
        QCOMPARE(newPc.shortcuts->customCommandsCount(), 2);
        const QString today = newPc.files("applications", QStringLiteral("net.local.plasmaqol-today-*")).value(0);
        QCOMPARE(newPc.globalKey(today), QStringLiteral("Meta+T"));
        const KConfig command(newPc.path("applications/") + today, KConfig::SimpleConfig);
        QCOMPARE(command.group(QStringLiteral("Desktop Entry")).readEntry("Exec", QString()),
                 QStringLiteral("date +%%d > ~/today"));
        QCOMPARE(newPc.globalKey(game), QStringLiteral("Meta+G"));
        QCOMPARE(newPc.globalKey(onlyOld), QString());
        QCOMPARE(newPc.shortcuts->appScopedShortcutsForApp(QStringLiteral("game")),
                 oldPc.shortcuts->appScopedShortcutsForApp(QStringLiteral("game")));
        QCOMPARE(newPc.files("kglobalaccel", QStringLiteral("*.desktop")),
                 oldPc.files("kglobalaccel", QStringLiteral("*.desktop")));
        QVERIFY(readFile(newPc.path("kwin-scripts/plasmaqol-app-shortcuts/contents/code/main.js"))
                    .contains(QStringLiteral("Meta+Alt+R")));

        // Konsole never ran on this PC. Version 0 makes KDE merge the key into Konsole's own, newer file.
        const QString konsole = readFile(newPc.path("kxmlgui5/konsole/konsoleui.rc"));
        QVERIFY(konsole.contains(QStringLiteral("<gui name=\"konsole\" version=\"0\">")));
        QVERIFY(konsole.contains(QStringLiteral("<Action name=\"new-tab\" shortcut=\"Ctrl+T\"/>")));

        // Favorites keep their order. The missing app stays listed and appears once it is installed.
        QCOMPARE(newPc.favorites(), QStringList({game, onlyOld}));
        QCOMPARE(newPc.menuLocation(QStringLiteral("custom:Streaming")),
                 oldPc.menuLocation(QStringLiteral("custom:Streaming")));
        QCOMPARE(newPc.menuLocation(QStringLiteral("custom:Streaming")).value(QStringLiteral("label")).toString(),
                 QStringLiteral("Broadcast"));
        QCOMPARE(newPc.menuLocation(QStringLiteral("Games")).value(QStringLiteral("label")).toString(),
                 QStringLiteral("Arcade"));

        // Restoring again must not duplicate anything.
        QVERIFY(newPc.bundle->importBundleFromFile(file).value(QStringLiteral("ok")).toBool());
        QCOMPARE(newPc.grid->desktopCount(), 3);
        QCOMPARE(newPc.grid->customSnapLayouts().size(), 1);
        QCOMPARE(newPc.grid->resizePresets(), oldPc.grid->resizePresets());
        QCOMPARE(newPc.shortcuts->customCommandsCount(), 2);
        QCOMPARE(newPc.shortcuts->appScopedShortcutsForApp(QString()).size(), 1);
        QCOMPARE(newPc.files("kglobalaccel", QStringLiteral("*.desktop")).size(), 1);
        QCOMPARE(newPc.favorites(), QStringList({game, onlyOld}));
    }

    void restoresTheRemoteDesktopModeButNotTheMonitor() {
        const QTemporaryDir oldPc;
        const QTemporaryDir newPc;
        const QString program = QCoreApplication::applicationFilePath();
        PlasmaQoL::RemoteDesktopModule before(oldPc.path(), program, false);
        PlasmaQoL::RemoteDesktopModule after(newPc.path(), program, false);
        QVERIFY(before.setMode(QStringLiteral("one"), QStringLiteral("DP-7")));

        PlasmaQoL::SuiteModules oldModules;
        oldModules.remoteDesktop = &before;
        PlasmaQoL::SuiteModules newModules;
        newModules.remoteDesktop = &after;
        const QString file = oldPc.filePath(QStringLiteral("pc.plasmaqol.json"));
        QVERIFY(
            PlasmaQoL::SuiteBundleManager(oldModules).exportBundleToFile(file).value(QStringLiteral("ok")).toBool());
        QVERIFY(!readFile(file).contains(QStringLiteral("DP-7"))); // Another PC's monitors have other names

        const QVariantMap result = PlasmaQoL::SuiteBundleManager(newModules).importBundleFromFile(file);
        QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(errorsOf(result)));
        QCOMPARE(after.mode(), QStringLiteral("one"));
        QVERIFY(QFile::exists(PlasmaQoL::RdpSetupIO::dropInPath(newPc.path())));
    }

    void restoresTheAppsOfActivities() {
        const QTemporaryDir oldPc;
        const QTemporaryDir newPc;
        const auto activitiesOf = [](const QTemporaryDir& pc, const QString& gamingId) {
            QFile launcher(pc.filePath(QStringLiteral("steam.desktop")));
            if (launcher.open(QIODevice::WriteOnly)) {
                launcher.write("[Desktop Entry]\nType=Application\nName=Steam\nExec=steam\n");
            }
            launcher.close();
            auto module = std::make_unique<PlasmaQoL::ActivitiesModule>(
                nullptr, pc.filePath(QStringLiteral("kwinrulesrc")), pc.path(), QStringList(), false);
            module->setActivities({{.id = gamingId, .name = QStringLiteral("Gaming"), .icon = {}}}, gamingId);
            module->refresh();
            return module;
        };
        const auto before = activitiesOf(oldPc, QStringLiteral("old-id"));
        const auto after = activitiesOf(newPc, QStringLiteral("new-id"));
        QVERIFY(before->setApps(QStringLiteral("old-id"), {QStringLiteral("steam")}));

        PlasmaQoL::SuiteModules oldModules;
        oldModules.activities = before.get();
        PlasmaQoL::SuiteModules newModules;
        newModules.activities = after.get();
        const QString file = oldPc.filePath(QStringLiteral("pc.plasmaqol.json"));
        QVERIFY(
            PlasmaQoL::SuiteBundleManager(oldModules).exportBundleToFile(file).value(QStringLiteral("ok")).toBool());
        const QVariantMap result = PlasmaQoL::SuiteBundleManager(newModules).importBundleFromFile(file);
        QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(errorsOf(result)));
        QVERIFY(readFile(newPc.filePath(QStringLiteral("kwinrulesrc"))).contains(QStringLiteral("activity=new-id")));
    }

    void untouchedSetupChangesNothing() {
        // Before, a PC without any shortcut or launcher edits made a snapshot that failed to restore.
        const FakePc oldPc(QStringLiteral("old"), 1, {});
        const QString file = oldPc.path("pc.plasmaqol.json");
        QVERIFY(oldPc.bundle->exportBundleToFile(file).value(QStringLiteral("ok")).toBool());

        const FakePc newPc(QStringLiteral("new"), 1, {});
        const QString kwinrc = readFile(newPc.path("kwinrc"));
        const QVariantMap result = newPc.bundle->importBundleFromFile(file);
        QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(errorsOf(result)));
        QCOMPARE(result.value(QStringLiteral("skipped")).toInt(), 0);
        QCOMPARE(readFile(newPc.path("kwinrc")), kwinrc);
        QVERIFY(!QFileInfo::exists(newPc.path("kwin-scripts"))); // built-in resize presets must not become active
    }

    void snapshotsFromOlderVersionsKeepNewerSettings() {
        const FakePc pc(QStringLiteral("pc"), 2, {});
        QVERIFY(pc.grid->applyMonitorSnapLayout(QString(), columns(0.3), {QStringLiteral("Meta+1")}));
        QVERIFY(pc.grid->setTilePadding(9));
        QVERIFY(pc.shortcuts->createCommandShortcut(QStringLiteral("Mine"), QStringLiteral("true"), QString(),
                                                    QStringLiteral("Meta+M")));
        const QString zones = readFile(pc.path("kwin-scripts/plasmaqol-snap-zones/contents/code/main.js"));

        const QString file = pc.path("v1.3.0.plasmaqol.json");
        writeFile(file, R"({"format": "plasmaqol-suite-bundle", "schemaVersion": 1, "modules": {
            "desktopgrid": {"format": "plasmaqol-desktopgrid-export", "version": 1, "profiles": [
                {"id": "p1", "name": "Work", "rows": 1, "desktopNames": ["A", "B"]}]},
            "shortcuts": {"format": "plasmaqol-shortcuts-export", "schemaVersion": 1, "shortcuts": [
                {"componentId": "kwin", "actionId": "Expose", "activeKeys": ["Meta+Tab"]},
                {"componentId": "kwin", "actionId": "PlasmaQoL_SnapZone_Meta+1", "activeKeys": ["Meta+1"]}]},
            "startmenu": {"format": "plasmaqol-startmenu-export", "schemaVersion": 1, "overrides": []}}})");
        const QVariantMap result = pc.bundle->importBundleFromFile(file);
        QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(errorsOf(result)));
        QCOMPARE(result.value(QStringLiteral("skipped")).toInt(), 0);
        QCOMPARE(pc.grid->profileCount(), 1);
        QVERIFY(readFile(pc.path("kglobalshortcutsrc")).contains(QStringLiteral("Expose=Meta+Tab")));

        QCOMPARE(pc.grid->tilePadding(), 9);
        QCOMPARE(readFile(pc.path("kwin-scripts/plasmaqol-snap-zones/contents/code/main.js")), zones);
        QCOMPARE(pc.shortcuts->customCommandsCount(), 1);
        QCOMPARE(pc.favorites(), QStringList{QStringLiteral("default.desktop")});
    }

    void restoringKeepsWhatWasAddedLater() {
        const FakePc pc(QStringLiteral("pc"), 1, {});
        const auto preset = [](const QString& name, const QString& key) {
            return QVariantMap{{QStringLiteral("name"), name}, {QStringLiteral("shortcut"), key}};
        };
        QVERIFY(pc.grid->saveResizePreset(preset(QStringLiteral("First"), QStringLiteral("Meta+Alt+9"))));
        QVERIFY(pc.startMenu->createCustomCategory(QStringLiteral("Before"), QString()));
        const QString file = pc.path("pc.plasmaqol.json");
        QVERIFY(pc.bundle->exportBundleToFile(file).value(QStringLiteral("ok")).toBool());
        const auto presetsByName = [&pc] {
            QHash<QString, QString> keys;
            for (const QVariant& p : pc.grid->resizePresets()) {
                keys.insert(p.toMap().value(QStringLiteral("name")).toString(),
                            p.toMap().value(QStringLiteral("shortcut")).toString());
            }
            return keys;
        };

        QVERIFY(pc.grid->deleteResizePreset(
            pc.grid->resizePresets().constLast().toMap().value(QStringLiteral("id")).toString()));
        QVERIFY(!presetsByName().contains(QStringLiteral("First")));
        QVERIFY(pc.grid->saveResizePreset(preset(QStringLiteral("Second"), QStringLiteral("Meta+Alt+9"))));
        QVERIFY(pc.startMenu->createCustomCategory(QStringLiteral("After"), QString()));

        const QVariantMap result = pc.bundle->importBundleFromFile(file);
        QVERIFY2(result.value(QStringLiteral("ok")).toBool(), qPrintable(errorsOf(result)));
        QCOMPARE(presetsByName().value(QStringLiteral("First")), QStringLiteral("Meta+Alt+9"));
        QVERIFY(presetsByName().contains(QStringLiteral("Second")));
        QCOMPARE(presetsByName().value(QStringLiteral("Second")), QString()); // one key, one preset
        QVERIFY(!pc.menuLocation(QStringLiteral("custom:Before")).isEmpty());
        QVERIFY(!pc.menuLocation(QStringLiteral("custom:After")).isEmpty());
    }

    void snapshotCannotWriteOutsideItsFolders() {
        const QString app = QStringLiteral("net.local.realapp.desktop");
        const FakePc pc(QStringLiteral("pc"), 1, {app});
        const QString realApp = readFile(pc.path("applications/") + app);
        const auto command = [](const QString& id) {
            return QJsonObject{{QStringLiteral("desktopId"), id},
                               {QStringLiteral("name"), QStringLiteral("Bad")},
                               {QStringLiteral("command"), QStringLiteral("bad")}};
        };
        const auto inApp = [](const QString& folder, const QString& file) {
            return QJsonObject{{QStringLiteral("app"), folder},
                               {QStringLiteral("file"), file},
                               {QStringLiteral("actionId"), QStringLiteral("quit")},
                               {QStringLiteral("shortcut"), QStringLiteral("Ctrl+Q")}};
        };
        const QJsonObject shortcuts{
            {QStringLiteral("format"), QStringLiteral("plasmaqol-shortcuts-export")},
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("customCommands"),
             QJsonArray{command(QStringLiteral("net.local.x/../../evil.desktop")),
                        command(QStringLiteral("org.kde.dolphin.desktop")), command(app)}},
            {QStringLiteral("appSpecificShortcuts"),
             QJsonArray{QJsonObject{{QStringLiteral("id"), QStringLiteral("../../evil")},
                                    {QStringLiteral("name"), QStringLiteral("Bad")},
                                    {QStringLiteral("command"), QStringLiteral("bad")},
                                    {QStringLiteral("targetDesktopId"), app},
                                    {QStringLiteral("targetWindowClass"), QStringLiteral("realapp")},
                                    {QStringLiteral("keySequence"), QStringLiteral("Meta+B")}}}},
            {QStringLiteral("inAppShortcuts"), QJsonArray{inApp(QStringLiteral(".."), QStringLiteral("evil.rc")),
                                                          inApp(QStringLiteral("app"), QStringLiteral("../../evil.rc")),
                                                          inApp(QStringLiteral("app"), QStringLiteral("evil.sh"))}},
        };
        const QVariantMap result = pc.shortcuts->restoreSnapshot(shortcuts);
        QCOMPARE(result.value(QStringLiteral("skipped")).toInt(), 7);
        QCOMPARE(result.value(QStringLiteral("commands")).toInt(), 0);
        QCOMPARE(pc.files("applications", QStringLiteral("*")), QStringList{app});
        QCOMPARE(readFile(pc.path("applications/") + app), realApp);
        QVERIFY(!QFileInfo::exists(pc.path("evil.desktop")));
        QVERIFY(!QFileInfo::exists(pc.path("evil.rc")));
        QVERIFY(!QFileInfo::exists(pc.path("kxmlgui5")));
        QVERIFY(!QFileInfo::exists(pc.path("kglobalaccel")));
    }

    void krunnerMatchesAndExecutesSuiteActions() {
        QTemporaryDir root;
        QVERIFY(root.isValid());

        PlasmaQoL::DesktopGridModule grid(nullptr, root.filePath(QStringLiteral("kwinrc")),
                                          root.filePath(QStringLiteral("grid.json")), false);
        QVERIFY(grid.saveCurrentAsProfile(QStringLiteral("Gaming")));

        PlasmaQoL::TitleBarsModule titleBars(nullptr, root.filePath(QStringLiteral("kwinrc")),
                                             root.filePath(QStringLiteral("kwinrulesrc")),
                                             root.filePath(QStringLiteral("breezerc")), false);
        QCOMPARE(titleBars.borderlessMaximized(), false);

        PlasmaQoL::KRunnerProvider runner(PlasmaQoL::SuiteModules{
            .shares = nullptr,
            .desktopGrid = &grid,
            .shortcuts = nullptr,
            .startMenu = nullptr,
            .titleBars = &titleBars,
            .terminalKeys = nullptr,
            .widgets = nullptr,
        });

        // Ignores non-qol queries
        QVERIFY(runner.Match(QStringLiteral("firefox")).isEmpty());

        // Matches grid profile and borderless toggle
        const auto gridMatches = runner.Match(QStringLiteral("qol gaming"));
        QCOMPARE(gridMatches.size(), 1);
        QVERIFY(gridMatches.first().id.startsWith(QLatin1StringView("grid-profile:")));

        const auto borderlessMatches = runner.Match(QStringLiteral("qol borderless"));
        QCOMPARE(borderlessMatches.size(), 1);
        runner.Run(borderlessMatches.first().id, {});
        QCOMPARE(titleBars.borderlessMaximized(), true);
    }

    void readinessDoctorAndExpandedTitleBarRulesWork() {
        PlasmaQoL::ReadinessDoctor doctor;
        QVERIFY(doctor.checks().isEmpty()); // The checks start other programs, so they only run when they are shown.
        doctor.runChecks();
        QVERIFY(doctor.checks().size() >= 6);
        QCOMPARE(doctor.okCount() + doctor.warningCount() + doctor.errorCount(), doctor.checks().size());

        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString rulesPath = root.filePath(QStringLiteral("kwinrulesrc"));

        PlasmaQoL::TitleBarRule rule;
        rule.id = QStringLiteral("game-rule-1");
        rule.description = QStringLiteral("Steam Game Low-Latency");
        rule.wmClass = QStringLiteral("steam_app_12345");
        rule.blockCompositingRule = 2;
        rule.blockCompositing = true;
        rule.fullscreenRule = 3;
        rule.fullscreen = true;
        QVERIFY(PlasmaQoL::TitleBarConfigIO::upsertRule(rulesPath, rule));

        const auto loaded = PlasmaQoL::TitleBarConfigIO::readRules(rulesPath);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.first().blockCompositing, true);
        QCOMPARE(loaded.first().fullscreen, true);
        QVERIFY(loaded.first().summaryLine().contains(QStringLiteral("Block compositing")));
    }
};

QTEST_MAIN(TestSuiteBundle)
#include "TestSuiteBundle.moc"
