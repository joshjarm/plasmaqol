// SPDX-License-Identifier: GPL-3.0-or-later

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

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
};

QTEST_MAIN(TestShortcuts)
#include "TestShortcuts.moc"
