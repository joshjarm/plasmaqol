// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"
#include "ModuleRegistry.h"
#include "TitleBarRule.h"
#include "TitleBarsListModel.h"
#include "TitleBarsModule.h"

class TestTitleBars : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    // Plasma 6.8 deletes every rule that a non-empty rules= list leaves out.
    void keepsRulesInPlasma68Format() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString rulesPath = root.filePath(QStringLiteral("kwinrulesrc"));
        {
            QFile f(rulesPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(
                "[$Version]\nupdate_info=kwin.upd:example\n\n"
                "[General]\nOrder=system-rule,terminal,shadow\ncount=0\nrules=\n\n"
                "[terminal]\nDescription=Terminal\nwmclass=org.kde.konsole\nwmclassmatch=1\n"
                "decorationpolicy=none\ndecorationpolicyrule=2\nposition=10,20\npositionrule=2\n\n"
                "[shadow]\nDescription=Shadow only\nwmclass=org.kde.kate\nwmclassmatch=1\n"
                "decorationpolicy=shadow\ndecorationpolicyrule=2\n\n"
                "[unlisted]\nDescription=Unlisted\nwmclass=org.kde.okular\nwmclassmatch=1\nabove=true\naboverule=2\n");
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::TitleBarsModule mod(&registry, rulesPath, root.filePath(QStringLiteral("kwinrc")),
                                       root.filePath(QStringLiteral("breezerc")), false);
        QCOMPARE(mod.totalCount(), 3);
        QCOMPARE(mod.borderlessCount(), 1);

        const auto order = [&rulesPath] {
            const KConfig cfg(rulesPath, KConfig::SimpleConfig);
            return cfg.group(QStringLiteral("General")).readEntry(QStringLiteral("Order"), QStringList{});
        };
        const QStringList existing = {QStringLiteral("unlisted"), QStringLiteral("system-rule"),
                                      QStringLiteral("terminal"), QStringLiteral("shadow")};

        QVERIFY(mod.saveRule(QVariantMap{
            {QStringLiteral("description"), QStringLiteral("Image viewer")},
            {QStringLiteral("wmClass"), QStringLiteral("org.kde.gwenview")},
            {QStringLiteral("wmClassMatch"), 1},
            {QStringLiteral("noBorderRule"), 2},
            {QStringLiteral("noBorder"), true},
        }));
        QCOMPARE(mod.totalCount(), 4);
        QCOMPARE(order().size(), 5);
        QCOMPARE(order().first(4), existing);
        const QString added = order().last();
        {
            const KConfig cfg(rulesPath, KConfig::SimpleConfig);
            const KConfigGroup general = cfg.group(QStringLiteral("General"));
            QVERIFY(general.hasKey(QStringLiteral("rules")));
            QVERIFY(general.readEntry(QStringLiteral("rules"), QString()).isEmpty());
            QCOMPARE(general.readEntry(QStringLiteral("count"), -1), 0);
            const KConfigGroup grp = cfg.group(added);
            QCOMPARE(grp.readEntry(QStringLiteral("decorationpolicy"), QString()), QStringLiteral("none"));
            QCOMPARE(grp.readEntry(QStringLiteral("decorationpolicyrule"), 0), 2);
            QVERIFY(!grp.hasKey(QStringLiteral("noborderrule")));
        }

        // Showing the title bar again uses the new key and keeps unrelated ones.
        QVERIFY(mod.toggleNoBorder(QStringLiteral("terminal")));
        // Saving a rule with a policy PlasmaQoL has no option for keeps that policy.
        QVERIFY(mod.saveRule(QVariantMap{{QStringLiteral("id"), QStringLiteral("shadow")},
                                         {QStringLiteral("description"), QStringLiteral("Shadow, renamed")}}));
        {
            const KConfig cfg(rulesPath, KConfig::SimpleConfig);
            const KConfigGroup terminal = cfg.group(QStringLiteral("terminal"));
            QCOMPARE(terminal.readEntry(QStringLiteral("decorationpolicy"), QString()), QStringLiteral("server"));
            QCOMPARE(terminal.readEntry(QStringLiteral("position"), QString()), QStringLiteral("10,20"));
            const KConfigGroup shadow = cfg.group(QStringLiteral("shadow"));
            QCOMPARE(shadow.readEntry(QStringLiteral("Description"), QString()), QStringLiteral("Shadow, renamed"));
            QCOMPARE(shadow.readEntry(QStringLiteral("decorationpolicy"), QString()), QStringLiteral("shadow"));
            QCOMPARE(shadow.readEntry(QStringLiteral("decorationpolicyrule"), 0), 2);
        }

        QVERIFY(mod.deleteRule(added));
        QCOMPARE(order(), existing);
        QCOMPARE(mod.totalCount(), 3);
    }

    void preservesUnrelatedKeysAndManagesRulesLifecycle() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString rulesPath = root.filePath(QStringLiteral("kwinrulesrc"));
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString breezePath = root.filePath(QStringLiteral("breezerc"));

        // Seed an existing KWin rule with unrelated geometry keys that must never be clobbered.
        {
            KConfig cfg(rulesPath, KConfig::SimpleConfig);
            KConfigGroup gen = cfg.group(QStringLiteral("General"));
            gen.writeEntry(QStringLiteral("rules"), QStringList{QStringLiteral("existing-rule-1")});
            gen.writeEntry(QStringLiteral("count"), 1);

            KConfigGroup r1 = cfg.group(QStringLiteral("existing-rule-1"));
            r1.writeEntry(QStringLiteral("Description"), QStringLiteral("Position Firefox"));
            r1.writeEntry(QStringLiteral("wmclass"), QStringLiteral("firefox"));
            r1.writeEntry(QStringLiteral("wmclassmatch"), 1);
            r1.writeEntry(QStringLiteral("position"), QStringLiteral("100,200"));
            r1.writeEntry(QStringLiteral("positionrule"), 2);
            QVERIFY(cfg.sync());
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::TitleBarsModule mod(&registry, rulesPath, kwinPath, breezePath, false);

        QCOMPARE(mod.totalCount(), 1);
        QCOMPARE(mod.titleBarCount(), 0);
        QCOMPARE(mod.borderlessCount(), 0);

        // Toggle borderless on existing rule -> preserves position/positionrule!
        QVERIFY(mod.toggleNoBorder(QStringLiteral("existing-rule-1")));
        QCOMPARE(mod.titleBarCount(), 1);
        QCOMPARE(mod.borderlessCount(), 1);
        QCOMPARE(registry.moduleById(QStringLiteral("title-bars")).value(QStringLiteral("badgeCount")).toInt(), 1);

        {
            const KConfig check(rulesPath, KConfig::SimpleConfig);
            const KConfigGroup grp = check.group(QStringLiteral("existing-rule-1"));
            QCOMPARE(grp.readEntry(QStringLiteral("noborder"), false), true);
            QCOMPARE(grp.readEntry(QStringLiteral("noborderrule"), 0), 2);
            QCOMPARE(grp.readEntry(QStringLiteral("position"), QString()), QStringLiteral("100,200"));
            QCOMPARE(grp.readEntry(QStringLiteral("positionrule"), 0), 2);
        }

        // Toggle again -> flips to Force native title bar (noborder=false, noborderrule=2)
        QVERIFY(mod.toggleNoBorder(QStringLiteral("existing-rule-1")));
        QCOMPARE(mod.titleBarCount(), 1);
        QCOMPARE(mod.borderlessCount(), 0);

        // Create a new Floating PiP rule
        QVERIFY(mod.saveRule(QVariantMap{
            {QStringLiteral("description"), QStringLiteral("Floating PiP")},
            {QStringLiteral("wmClass"), QStringLiteral("firefox")},
            {QStringLiteral("wmClassMatch"), 1},
            {QStringLiteral("title"), QStringLiteral("Picture-in-Picture")},
            {QStringLiteral("titleMatch"), 2},
            {QStringLiteral("noBorderRule"), 2},
            {QStringLiteral("noBorder"), true},
            {QStringLiteral("decoColorRule"), 2},
            {QStringLiteral("decoColor"), QStringLiteral("BreezeDark")},
            {QStringLiteral("aboveRule"), 2},
            {QStringLiteral("above"), true},
            {QStringLiteral("skipTaskbarRule"), 2},
            {QStringLiteral("skipTaskbar"), true},
            {QStringLiteral("opacityActiveRule"), 2},
            {QStringLiteral("opacityActive"), 95},
            {QStringLiteral("opacityInactiveRule"), 2},
            {QStringLiteral("opacityInactive"), 80},
        }));
        QCOMPARE(mod.totalCount(), 2);
        QCOMPARE(mod.titleBarCount(), 2);
        QCOMPARE(mod.borderlessCount(), 1);

        // Filtering & search
        auto* listModel = qobject_cast<PlasmaQoL::TitleBarsListModel*>(mod.model());
        QVERIFY(listModel != nullptr);
        QCOMPARE(listModel->count(), 2);

        mod.setFilterMode(QStringLiteral("borderless"));
        QCOMPARE(listModel->count(), 1);
        QCOMPARE(listModel->data(listModel->index(0), PlasmaQoL::TitleBarsListModel::DescriptionRole).toString(),
                 QStringLiteral("Floating PiP"));

        mod.setFilterMode(QStringLiteral("all"));
        mod.setSearchQuery(QStringLiteral("BreezeDark"));
        QCOMPARE(listModel->count(), 1);
        mod.setSearchQuery(QString());
        QCOMPARE(listModel->count(), 2);

        // Duplicate & delete
        QVERIFY(mod.duplicateRule(QStringLiteral("existing-rule-1")));
        QCOMPARE(mod.totalCount(), 3);

        QVERIFY(mod.deleteRule(QStringLiteral("existing-rule-1")));
        QCOMPARE(mod.totalCount(), 2);
        {
            const KConfig check(rulesPath, KConfig::SimpleConfig);
            QVERIFY(!check.hasGroup(QStringLiteral("existing-rule-1")));
            QCOMPARE(check.group(QStringLiteral("General")).readEntry(QStringLiteral("count"), -1), 2);
        }
    }

    // System Settings can make rules that have no counterpart in the edit dialog.
    void editingKeepsTheRestOfARule() {
        const QTemporaryDir root;
        const QString rulesPath = root.filePath(QStringLiteral("kwinrulesrc"));
        QVERIFY(PlasmaQoL::writeWholeFile(rulesPath,
                                          "[General]\nOrder=player\n\n[player]\nDescription=Player\nabove=true\n"
                                          "aboverule=6\ndecorationpolicy=none\ndecorationpolicyrule=1\n"
                                          "fullscreen=false\nfullscreenrule=2\nmaximizevert=true\n"
                                          "maximizevertrule=3\nposition=10,20\npositionrule=3\nwmclass=mpv\n"
                                          "wmclasscomplete=false\nwmclassmatch=1\n",
                                          nullptr));
        const auto group = [&rulesPath](const QString& id) {
            return KConfig(rulesPath, KConfig::SimpleConfig).group(id).entryMap();
        };
        PlasmaQoL::TitleBarsModule mod(nullptr, rulesPath, root.filePath(QStringLiteral("kwinrc")),
                                       root.filePath(QStringLiteral("breezerc")), false);
        const QString id = QStringLiteral("player");
        QCOMPARE(mod.borderlessCount(), 0); // Mode 1 is "Do not affect"

        QMap<QString, QString> expected = group(id);
        QVERIFY(mod.saveRule({{QStringLiteral("id"), id}, {QStringLiteral("description"), QStringLiteral("Video")}}));
        expected[QStringLiteral("Description")] = QStringLiteral("Video");
        QCOMPARE(group(id), expected);

        QVERIFY(mod.duplicateRule(id));
        const QStringList ids = KConfig(rulesPath, KConfig::SimpleConfig)
                                    .group(QStringLiteral("General"))
                                    .readEntry(QStringLiteral("Order"), QStringList());
        QCOMPARE(ids.size(), 2);
        QCOMPARE(ids.first(), id);
        expected[QStringLiteral("Description")] = QStringLiteral("Video (copy)");
        QCOMPARE(group(ids.last()), expected);

        QVERIFY(mod.toggleNoBorder(id));
        QCOMPARE(group(id).value(QStringLiteral("decorationpolicyrule")), QStringLiteral("2"));
        QCOMPARE(mod.borderlessCount(), 1);
    }

    void persistsGlobalSettingsAndRoundTripsJsonExportImport() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString rulesPath = root.filePath(QStringLiteral("kwinrulesrc"));
        const QString kwinPath = root.filePath(QStringLiteral("kwinrc"));
        const QString breezePath = root.filePath(QStringLiteral("breezerc"));

        PlasmaQoL::TitleBarsModule mod(nullptr, rulesPath, kwinPath, breezePath, false);
        QCOMPARE(mod.borderlessMaximized(), false);
        QCOMPARE(mod.borderSize(), QStringLiteral("Normal"));
        QCOMPARE(mod.titleAlignment(), QStringLiteral("AlignCenterFullWidth"));
        QCOMPARE(mod.buttonSize(), QStringLiteral("ButtonDefault"));

        mod.setBorderlessMaximized(true);
        mod.setBorderSize(QStringLiteral("Tiny"));
        mod.setTitleAlignment(QStringLiteral("AlignLeft"));
        mod.setButtonSize(QStringLiteral("ButtonSmall"));
        mod.setDrawBorderOnMaximized(true);
        mod.setDrawBackgroundGradient(true);

        // Invalid enum values fall back safely
        QCOMPARE(PlasmaQoL::TitleBarConfigIO::sanitizeBorderSize(QStringLiteral("Bogus")), QStringLiteral("Normal"));
        QCOMPARE(PlasmaQoL::TitleBarConfigIO::sanitizeTitleAlignment(QStringLiteral("Bogus")),
                 QStringLiteral("AlignCenterFullWidth"));
        QCOMPARE(PlasmaQoL::TitleBarConfigIO::sanitizeButtonSize(QStringLiteral("Bogus")),
                 QStringLiteral("ButtonDefault"));

        QVERIFY(mod.saveRule(QVariantMap{
            {QStringLiteral("id"), QStringLiteral("konsole-borderless")},
            {QStringLiteral("description"), QStringLiteral("Borderless Konsole")},
            {QStringLiteral("wmClass"), QStringLiteral("org.kde.konsole")},
            {QStringLiteral("wmClassMatch"), 1},
            {QStringLiteral("noBorderRule"), 2},
            {QStringLiteral("noBorder"), true},
        }));

        const QString exportPath = root.filePath(QStringLiteral("titlebars-backup.json"));
        const QVariantMap expRes = mod.exportToFile(exportPath);
        QVERIFY(expRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(expRes.value(QStringLiteral("count")).toInt(), 1);

        // Import into a brand-new clean config directory
        const QString rulesPath2 = root.filePath(QStringLiteral("kwinrulesrc-2"));
        const QString kwinPath2 = root.filePath(QStringLiteral("kwinrc-2"));
        const QString breezePath2 = root.filePath(QStringLiteral("breezerc-2"));
        PlasmaQoL::TitleBarsModule mod2(nullptr, rulesPath2, kwinPath2, breezePath2, false);
        QCOMPARE(mod2.totalCount(), 0);

        const QVariantMap impRes = mod2.importFromFile(exportPath);
        QVERIFY(impRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(impRes.value(QStringLiteral("applied")).toInt(), 1);
        QCOMPARE(impRes.value(QStringLiteral("globalApplied")).toBool(), true);

        QCOMPARE(mod2.borderlessMaximized(), true);
        QCOMPARE(mod2.borderSize(), QStringLiteral("Tiny"));
        QCOMPARE(mod2.titleAlignment(), QStringLiteral("AlignLeft"));
        QCOMPARE(mod2.buttonSize(), QStringLiteral("ButtonSmall"));
        QCOMPARE(mod2.drawBorderOnMaximized(), true);
        QCOMPARE(mod2.drawBackgroundGradient(), true);
        QCOMPARE(mod2.totalCount(), 1);
        QCOMPARE(mod2.borderlessCount(), 1);

        // Reject malformed / wrong-format JSON
        const PlasmaQoL::TitleBarImportResult bad =
            PlasmaQoL::TitleBarConfigIO::parseImportJson(QByteArrayLiteral(R"({"format":"wrong","version":1})"));
        QVERIFY(!bad.ok);
    }

    void discoversColorSchemesFromSearchDirs() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString dir = root.filePath(QStringLiteral("schemes"));
        QVERIFY(QDir().mkpath(dir));

        for (const QString& name : {QStringLiteral("Vapor.colors"), QStringLiteral("BreezeDark.colors")}) {
            QFile f(QDir(dir).filePath(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[General]\nName=Test\n");
        }

        const QStringList found = PlasmaQoL::TitleBarConfigIO::discoverColorSchemes({dir});
        QCOMPARE(found, QStringList({QStringLiteral("BreezeDark"), QStringLiteral("Vapor")}));
    }
};

QTEST_MAIN(TestTitleBars)
#include "TestTitleBars.moc"
