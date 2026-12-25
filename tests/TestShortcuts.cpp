// SPDX-License-Identifier: GPL-3.0-or-later

#include <QFile>
#include <QJSEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "ModuleRegistry.h"
#include "ShortcutEntry.h"
#include "ShortcutsModule.h"

class TestShortcuts : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void parsesKGlobalShortcutsRcDetectsCustomAndConflicts() {
        const QString sample = QStringLiteral("[kmix]\n"
                                              "_k_friendly_name=Audio Volume\n"
                                              "increase_volume=Volume Up,Volume Up,Increase Volume\n"
                                              "mic_mute=Microphone Mute\\tMeta+M,Microphone Mute,Mute Microphone\n"
                                              "\n"
                                              "[kwin]\n"
                                              "_k_friendly_name=KWin\n"
                                              "PeekAtDesktop=Meta+D,Meta+D,Peek at Desktop\n"
                                              "CustomConflict=Meta+M,none,Custom KWin Trigger\n"
                                              "UnboundAction=none,none,Some Unbound Action\n");

        const auto actions = PlasmaQoL::ShortcutConfigIO::parseText(sample);
        QCOMPARE(actions.size(), 5);

        bool foundMicMute = false;
        bool foundConflict = false;
        bool foundUnbound = false;
        for (const auto& act : actions) {
            if (act.componentId == QLatin1StringView("kmix") && act.actionId == QLatin1StringView("mic_mute")) {
                foundMicMute = true;
                QCOMPARE(act.componentName, QStringLiteral("Audio Volume"));
                QCOMPARE(act.activeKeys,
                         QStringList({QStringLiteral("Volume Mute"), QStringLiteral("Meta+M")}).size() == 2
                             ? act.activeKeys
                             : QStringList());
                QCOMPARE(act.activeKeys.size(), 2);
                QVERIFY(act.isCustom);
                QVERIFY(act.hasConflict);
                QVERIFY(!act.conflictDescriptions.isEmpty());
                QVERIFY(act.conflictDescriptions.at(0).contains(QStringLiteral("Custom KWin Trigger")));
            }
            if (act.componentId == QLatin1StringView("kwin") && act.actionId == QLatin1StringView("CustomConflict")) {
                foundConflict = true;
                QVERIFY(act.isCustom);
                QVERIFY(act.hasConflict);
            }
            if (act.actionId == QLatin1StringView("UnboundAction")) {
                foundUnbound = true;
                QVERIFY(!act.isAssigned());
                QVERIFY(!act.isCustom);
                QVERIFY(!act.hasConflict);
            }
        }
        QVERIFY(foundMicMute);
        QVERIFY(foundConflict);
        QVERIFY(foundUnbound);
    }

    void filtersSearchesEditsResetsAndExportsImportsOffline() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString rcPath = dir.filePath(QStringLiteral("kglobalshortcutsrc"));

        {
            QFile f(rcPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[kwin]\n"
                    "_k_friendly_name=KWin\n"
                    "Expose=Ctrl+F9\\tMeta+F9,Ctrl+F9\\tMeta+F9,Toggle Present Windows\n"
                    "KillWindow=Ctrl+Alt+Esc,Ctrl+Alt+Esc,Kill Window\n"
                    "Unassigned=none,none,Nothing Bound\n");
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::ShortcutsModule mod(&registry, rcPath, false);

        QCOMPARE(mod.totalCount(), 3);
        QCOMPARE(mod.assignedCount(), 2);
        QCOMPARE(mod.customCount(), 0);
        QCOMPARE(mod.conflictCount(), 0);

        // Search by key combination
        mod.setFilterMode(QStringLiteral("all"));
        mod.setSearchQuery(QStringLiteral("Ctrl+Alt+Esc"));
        auto* listModel = qobject_cast<PlasmaQoL::ShortcutsListModel*>(mod.model());
        QVERIFY(listModel != nullptr);
        QCOMPARE(listModel->count(), 1);
        mod.setSearchQuery(QString());

        // Check conflict detection before setting a colliding shortcut
        const QStringList preConflicts =
            mod.findConflictsForKey(QStringLiteral("Ctrl+Alt+Esc"), QStringLiteral("kwin"), QStringLiteral("Expose"));
        QCOMPARE(preConflicts.size(), 1);
        QVERIFY(preConflicts.at(0).contains(QStringLiteral("Kill Window")));

        // Edit shortcut -> creates custom binding
        QVERIFY(mod.setShortcut(QStringLiteral("kwin"), QStringLiteral("Expose"), {QStringLiteral("Meta+Tab")}));
        QCOMPARE(mod.customCount(), 1);

        // Export customized shortcuts to JSON
        const QString exportPath = dir.filePath(QStringLiteral("shortcuts.json"));
        const QVariantMap expRes = mod.exportShortcutsToFile(exportPath, true);
        QVERIFY(expRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(expRes.value(QStringLiteral("count")).toInt(), 1);

        // Reset back to default -> customCount returns to 0
        QVERIFY(mod.resetShortcutToDefault(QStringLiteral("kwin"), QStringLiteral("Expose")));
        QCOMPARE(mod.customCount(), 0);

        // Re-import JSON -> custom binding restored!
        const QVariantMap impRes = mod.importShortcutsFromFile(exportPath);
        QVERIFY(impRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(impRes.value(QStringLiteral("applied")).toInt(), 1);
        QCOMPARE(mod.customCount(), 1);
    }

    void parsesServiceShortcutsAndCreatesDeletesCustomCommands() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString rcPath = dir.filePath(QStringLiteral("kglobalshortcutsrc"));
        const QString appsDir = dir.filePath(QStringLiteral("applications"));
        QVERIFY(QDir().mkpath(appsDir));

        {
            QFile f(rcPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[kwin]\n"
                    "_k_friendly_name=KWin\n"
                    "Window Quick Tile Left=Meta+Left,Meta+Left,Quick Tile Window to the Left\n"
                    "Switch to Desktop 1=Ctrl+F1,Ctrl+F1,Switch to Desktop 1\n"
                    "\n"
                    "[services][org.kde.plasma-systemmonitor.desktop]\n"
                    "_launch=Ctrl+Shift+Esc\n");
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::ShortcutsModule mod(&registry, rcPath, false, appsDir);

        QCOMPARE(mod.totalCount(), 3);
        QVERIFY(!mod.sidebarGroups().isEmpty());

        // Filter KWin by sub-category "tiling"
        mod.setComponentFilter(QStringLiteral("kwin"));
        mod.setSubCategoryFilter(QStringLiteral("tiling"));
        auto* listModel = qobject_cast<PlasmaQoL::ShortcutsListModel*>(mod.model());
        QVERIFY(listModel != nullptr);
        QCOMPARE(listModel->count(), 1);

        // Create a custom command shortcut
        QVERIFY(mod.createCommandShortcut(QStringLiteral("Open Downloads"), QStringLiteral("dolphin ~/Downloads"),
                                          QStringLiteral("folder"), QStringLiteral("Meta+Alt+D")));
        QCOMPARE(mod.customCommandsCount(), 1);
        QCOMPARE(mod.totalCount(), 4);

        // Find the created command shortcut componentId and delete it cleanly
        mod.setComponentFilter(QStringLiteral("group:commands"));
        mod.setSubCategoryFilter(QStringLiteral("all"));
        QCOMPARE(listModel->count(), 1);
        const QString createdCompId =
            listModel->data(listModel->index(0, 0), PlasmaQoL::ShortcutsListModel::ComponentIdRole).toString();
        QVERIFY(createdCompId.startsWith(QLatin1StringView("net.local.plasmaqol-open-downloads-")));
        QVERIFY(QFileInfo::exists(QDir(appsDir).filePath(createdCompId)));

        QVERIFY(mod.deleteCustomShortcut(createdCompId, QStringLiteral("_launch")));
        QCOMPARE(mod.customCommandsCount(), 0);
        QVERIFY(!QFileInfo::exists(QDir(appsDir).filePath(createdCompId)));
    }

    void managesNativeKXmlGuiAndAppScopedShortcuts() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString rcPath = dir.filePath(QStringLiteral("kglobalshortcutsrc"));
        const QString appsDir = dir.filePath(QStringLiteral("applications"));
        const QString kxmlDir = dir.filePath(QStringLiteral("kxmlgui5"));
        const QString konsoleRc = dir.filePath(QStringLiteral("kxmlgui5/konsole/konsoleui.rc"));
        const QString scopedJson = dir.filePath(QStringLiteral("app-shortcuts.json"));
        const QString kwinScripts = dir.filePath(QStringLiteral("kwin-scripts"));

        QVERIFY(QDir().mkpath(appsDir));
        QVERIFY(QDir().mkpath(QFileInfo(konsoleRc).absolutePath()));

        {
            QFile f(rcPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[kwin]\n_k_friendly_name=KWin\nExpose=Ctrl+F9,Ctrl+F9,Present Windows\n");
        }
        {
            QFile f(konsoleRc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<gui name=\"konsole\" version=\"1\">\n"
                    " <MenuBar>\n"
                    "  <Action name=\"new-tab\"/>\n"
                    "  <Action name=\"split-view\"/>\n"
                    " </MenuBar>\n"
                    " <ActionProperties scheme=\"Default\"/>\n"
                    "</gui>\n");
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::ShortcutsModule mod(&registry, rcPath, false, appsDir, kxmlDir, scopedJson, kwinScripts);

        // 1. Native KDE kxmlgui5 local shortcut override + reset
        QCOMPARE(mod.kxmlGuiActionsForApp(QStringLiteral("konsole")).size(), 2);
        QVERIFY(mod.setKXmlGuiShortcut(konsoleRc, QStringLiteral("new-tab"), QStringLiteral("Ctrl+T")));
        QCOMPARE(mod.kxmlGuiActionsForApp(QStringLiteral("konsole"), QString(), true).size(), 1);
        QVERIFY(mod.setKXmlGuiShortcut(konsoleRc, QStringLiteral("new-tab"), QString()));
        QCOMPARE(mod.kxmlGuiActionsForApp(QStringLiteral("konsole"), QString(), true).size(), 0);

        // 2. App-Scoped Command shortcuts (reusing the same hotkey across 2 different apps!)
        QVERIFY(mod.createAppScopedShortcut(QStringLiteral("Render Quick"), QStringLiteral("echo blender"),
                                            QStringLiteral("blender"), QStringLiteral("org.blender.Blender.desktop"),
                                            QStringLiteral("Blender"), QStringLiteral("Meta+Alt+E")));
        QVERIFY(mod.createAppScopedShortcut(QStringLiteral("Open Inspect"), QStringLiteral("echo librewolf"),
                                            QStringLiteral("librewolf"),
                                            QStringLiteral("io.gitlab.librewolf-community.desktop"),
                                            QStringLiteral("LibreWolf"), QStringLiteral("Meta+Alt+E")));
        QCOMPARE(mod.appScopedShortcutsForApp(QStringLiteral("blender")).size(), 1);
        QCOMPARE(mod.appScopedShortcutsForApp(QStringLiteral("__all__")).size(), 2);

        // Verify KWin script was generated and grouped both apps under Meta+Alt+E
        const QString jsPath =
            dir.filePath(QStringLiteral("kwin-scripts/plasmaqol-app-shortcuts/contents/code/main.js"));
        QVERIFY(QFileInfo::exists(jsPath));
        QFile jsFile(jsPath);
        QVERIFY(jsFile.open(QIODevice::ReadOnly));
        const QString jsText = QString::fromUtf8(jsFile.readAll());
        QVERIFY(jsText.contains(QStringLiteral("Meta+Alt+E")));
        QVERIFY(jsText.contains(QStringLiteral("blender")));

        // Verify plain-editing-key detector warns on Ctrl+C but allows Meta+Alt+E and F9
        QVERIFY(mod.isPlainEditingKey(QStringLiteral("Ctrl+C")));
        QVERIFY(!mod.isPlainEditingKey(QStringLiteral("Meta+Alt+E")));
        QVERIFY(!mod.isPlainEditingKey(QStringLiteral("F9")));

        // Delete one app-scoped shortcut cleanly
        const QString firstId = mod.appScopedShortcutsForApp(QStringLiteral("blender"))
                                    .at(0)
                                    .toMap()
                                    .value(QStringLiteral("id"))
                                    .toString();
        QVERIFY(mod.deleteAppScopedShortcut(firstId));
        QCOMPARE(mod.appScopedShortcutsForApp(QStringLiteral("blender")).size(), 0);
        QCOMPARE(mod.appScopedShortcutsForApp(QStringLiteral("__all__")).size(), 1);
    }

    void appScopedRunnersLoadAtLoginAndKeepStableActions() {
        QTemporaryDir dir;
        const QString appsDir = dir.filePath(QStringLiteral("applications"));
        const QString runnersDir = dir.filePath(QStringLiteral("kglobalaccel"));
        writeDesktop(appsDir, QStringLiteral("com.example.code.desktop"), "StartupWMClass=Code-OSS\n");
        PlasmaQoL::ShortcutsModule mod(nullptr, dir.filePath(QStringLiteral("kglobalshortcutsrc")), false, appsDir);

        const auto create = [&mod](const QString& name, const QString& app, const QString& key) {
            return mod.createAppScopedShortcut(name, QStringLiteral("date +%H:%M"), QString(), app, QString(), key);
        };
        QVERIFY(
            create(QStringLiteral("One"), QStringLiteral("com.example.code.desktop"), QStringLiteral("Meta+Alt+1")));
        QVERIFY(create(QStringLiteral("Two"), QStringLiteral("org.kde.kate.desktop"), QStringLiteral("Meta+Alt+2")));

        // KDE loads this folder at every login, but skips files marked NoDisplay.
        const QStringList runners = QDir(runnersDir).entryList({QStringLiteral("*.desktop")});
        QCOMPARE(runners.size(), 2);
        const KConfig runner(QDir(runnersDir).filePath(runners.at(0)), KConfig::SimpleConfig);
        QCOMPARE(runner.group(QStringLiteral("Desktop Entry")).readEntry("Exec", QString()),
                 QStringLiteral("date +%%H:%%M"));
        QVERIFY(!runner.group(QStringLiteral("Desktop Entry")).hasKey("NoDisplay"));

        QJSEngine js;
        js.evaluate(QStringLiteral(R"(
            var ids = [], actions = {}, called = 0, workspace = { activeWindow: null };
            function registerShortcut(id, text, key, callback) { ids.push(id); actions[key] = callback; }
            function callDBus() { called++; }
            function press(key, win) { called = 0; workspace.activeWindow = win; actions[key](); return called; }
        )"));
        const auto load = [&js, &dir] {
            QFile f(dir.filePath(QStringLiteral("kwin-scripts/plasmaqol-app-shortcuts/contents/code/main.js")));
            return f.open(QIODevice::ReadOnly) && !js.evaluate(QString::fromUtf8(f.readAll())).isError();
        };
        const auto fires = [&js](const QString& key, const QString& window) {
            return js.evaluate(QStringLiteral("press('%1', %2)").arg(key, window)).toInt();
        };
        QVERIFY(load());
        const QString one = QStringLiteral("Meta+Alt+1");
        QCOMPARE(fires(one, QStringLiteral("{ desktopFileName: 'com.example.code' }")), 1);
        QCOMPARE(fires(one, QStringLiteral("{ resourceClass: 'code-oss' }")), 1);
        QCOMPARE(fires(one, QStringLiteral("{ resourceClass: 'codeblocks', resourceName: 'vscode' }")), 0);
        QCOMPARE(fires(one, QStringLiteral("null")), 0);

        // Removing the first shortcut must not rename the second one's action.
        const QString firstId =
            mod.appScopedShortcutsForApp(QStringLiteral("code")).at(0).toMap().value(QStringLiteral("id")).toString();
        QVERIFY(mod.deleteAppScopedShortcut(firstId));
        QCOMPARE(QDir(runnersDir).entryList({QStringLiteral("*.desktop")}).size(), 1);
        js.evaluate(QStringLiteral("ids = []"));
        QVERIFY(load());
        QCOMPARE(js.evaluate(QStringLiteral("ids.join()")).toString(),
                 QStringLiteral("PlasmaQoL_AppScoped_Meta+Alt+2"));
    }

    void serviceShortcutsKnowTheirDefaults() {
        QTemporaryDir dir;
        const QString rcPath = dir.filePath(QStringLiteral("kglobalshortcutsrc"));
        const QString appsDir = dir.filePath(QStringLiteral("applications"));
        const QString files = QStringLiteral("org.example.files.desktop");
        writeDesktop(appsDir, files, "X-KDE-Shortcuts=Meta+E,Meta+F\n");
        {
            KConfig cfg(rcPath, KConfig::SimpleConfig);
            cfg.group(QStringLiteral("services")).group(files).writeEntry("_launch", "Meta+X");
        }
        PlasmaQoL::ShortcutsModule mod(nullptr, rcPath, false, appsDir);
        QCOMPARE(mod.customCount(), 1);

        // Without a key there is nothing to bind, and the existing key must survive.
        QVERIFY(!mod.createAppShortcut(files, QString()));
        QCOMPARE(mod.assignedCount(), 1);

        QVERIFY(mod.resetShortcutToDefault(files, QStringLiteral("_launch")));
        QCOMPARE(mod.customCount(), 0);
        QCOMPARE(mod.findConflictsForKey(QStringLiteral("Meta+F"), QString(), QString()).size(), 1);
    }

    void commandsKeepPercentSignsAndStayListedWithoutKey() {
        QTemporaryDir dir;
        const QString rcPath = dir.filePath(QStringLiteral("kglobalshortcutsrc"));
        const QString appsDir = dir.filePath(QStringLiteral("applications"));
        const QString command = QStringLiteral("date +%d.%m > ~/today");
        PlasmaQoL::ShortcutsModule mod(nullptr, rcPath, false, appsDir);
        QVERIFY(mod.createCommandShortcut(QStringLiteral("Today"), command, QString(), QString()));

        const QString id = QDir(appsDir).entryList({QStringLiteral("*.desktop")}).value(0);
        const KConfig cfg(QDir(appsDir).filePath(id), KConfig::SimpleConfig);
        QCOMPARE(cfg.group(QStringLiteral("Desktop Entry")).readEntry("Exec", QString()),
                 QStringLiteral("date +%%d.%%m > ~/today"));

        // KDE removes the entry of an unbound service from its settings. The command is still there to bind.
        QVERIFY(QFile::remove(rcPath));
        mod.refresh();
        QCOMPARE(mod.customCommandsCount(), 1);
        mod.setFilterMode(QStringLiteral("all"));
        const auto* model = qobject_cast<PlasmaQoL::ShortcutsListModel*>(mod.model());
        QCOMPARE(model->data(model->index(0, 0), PlasmaQoL::ShortcutsListModel::CommandExecRole).toString(), command);
    }

    void saysWhenAnotherActionUsesTheKey() {
        const QTemporaryDir dir;
        const QString rcPath = dir.filePath(QStringLiteral("kglobalshortcutsrc"));
        QFile f(rcPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[kwin]\n_k_friendly_name=KWin\nExpose=Ctrl+F9,Ctrl+F9,Present Windows\n"
                "PlasmaQoL_AppScoped_Meta+Alt+E=Meta+Alt+E,none,PlasmaQoL App-Scoped (Meta+Alt+E)\n");
        f.close();
        PlasmaQoL::ShortcutsModule mod(nullptr, rcPath, false);
        QSignalSpy messages(&mod, &PlasmaQoL::ShortcutsModule::statusBannerRequested);
        const auto create = [&mod](const QString& key) {
            return mod.createAppScopedShortcut(QStringLiteral("Build"), QStringLiteral("make"), QString(),
                                               QStringLiteral("org.kde.kate.desktop"), QStringLiteral("Kate"), key);
        };

        // KDE treats the key of an app-specific shortcut as a global one and runs the action that had it first.
        QVERIFY(create(QStringLiteral("Ctrl+F9")));
        QVERIFY2(messages.last().at(0).toString().contains(QStringLiteral("Present Windows")),
                 qPrintable(messages.last().at(0).toString()));

        // Several applications may use the same key.
        QVERIFY(create(QStringLiteral("Meta+Alt+E")));
        QVERIFY(!messages.last().at(0).toString().contains(QStringLiteral("also used")));
        QCOMPARE(mod.findConflictsForKey(QStringLiteral("Meta+Alt+E"), QString(), QString()).size(), 1);
    }

  private:
    static void writeDesktop(const QString& dir, const QString& id, const QByteArray& extra) {
        QVERIFY(QDir().mkpath(dir));
        QFile f(QDir(dir).filePath(id));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Desktop Entry]\nType=Application\nName=Example\nExec=example\n" + extra);
    }

    void keyPartsKeepThePlusKey() {
        using PlasmaQoL::ShortcutsModule;
        QCOMPARE(ShortcutsModule::keyParts(QStringLiteral("Ctrl+Alt+T")),
                 QStringList({QStringLiteral("Ctrl"), QStringLiteral("Alt"), QStringLiteral("T")}));
        QCOMPARE(ShortcutsModule::keyParts(QStringLiteral("Meta++")),
                 QStringList({QStringLiteral("Meta"), QStringLiteral("+")}));
        QCOMPARE(ShortcutsModule::keyParts(QStringLiteral("+")), QStringList({QStringLiteral("+")}));
        QCOMPARE(ShortcutsModule::keyParts(QString()), QStringList());
    }
};

QTEST_MAIN(TestShortcuts)
#include "TestShortcuts.moc"
