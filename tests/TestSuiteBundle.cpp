// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "DesktopGridModule.h"
#include "KRunnerProvider.h"
#include "ReadinessDoctor.h"
#include "ShortcutsModule.h"
#include "StartMenuModule.h"
#include "SuiteBundleManager.h"
#include "TerminalKeysModule.h"
#include "TitleBarsModule.h"
#include "WidgetsModule.h"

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
