// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "ModuleRegistry.h"
#include "WidgetsCatalog.h"
#include "WidgetsModule.h"

class TestWidgets : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void installsVerifiesUninstallsAndRoundTripsJson() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString plasmoidsDir = root.filePath(QStringLiteral("plasmoids"));

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::WidgetsModule mod(&registry, plasmoidsDir, false);

        QCOMPARE(mod.companionCount(), 3);
        QCOMPARE(mod.installedCompanionCount(), 0);
        QCOMPARE(mod.totalUserPlasmoidCount(), 0);
        QCOMPARE(registry.moduleById(QStringLiteral("widgets")).value(QStringLiteral("isReady")).toBool(), true);

        // Plugin ID validation rejects path traversal and invalid chars
        QVERIFY(
            PlasmaQoL::WidgetsCatalog::isValidPluginId(QStringLiteral("io.github.joshjarm.plasmaqol.shares.widget")));
        QVERIFY(!PlasmaQoL::WidgetsCatalog::isValidPluginId(QStringLiteral("../evil")));
        QVERIFY(!PlasmaQoL::WidgetsCatalog::isValidPluginId(QStringLiteral("a/b")));
        QVERIFY(!PlasmaQoL::WidgetsCatalog::isValidPluginId(QString()));

        // Install single companion widget -> creates valid Plasma 6 metadata.json + contents/ui/main.qml
        const QString sharesId = QStringLiteral("io.github.joshjarm.plasmaqol.shares.widget");
        QVERIFY(mod.installWidget(sharesId));
        QCOMPARE(mod.installedCompanionCount(), 1);
        QCOMPARE(mod.totalUserPlasmoidCount(), 1);
        QCOMPARE(registry.moduleById(QStringLiteral("widgets")).value(QStringLiteral("badgeCount")).toInt(), 1);

        const QString metaPath = QDir(plasmoidsDir).filePath(sharesId + QStringLiteral("/metadata.json"));
        const QString qmlPath = QDir(plasmoidsDir).filePath(sharesId + QStringLiteral("/contents/ui/main.qml"));
        QVERIFY(QFileInfo::exists(metaPath));
        QVERIFY(QFileInfo::exists(qmlPath));

        {
            QFile f(metaPath);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            QVERIFY(doc.isObject());
            QCOMPARE(doc.object().value(QStringLiteral("KPackageStructure")).toString(),
                     QStringLiteral("Plasma/Applet"));
            QCOMPARE(doc.object().value(QStringLiteral("X-Plasma-API-Minimum-Version")).toString(),
                     QStringLiteral("6.0"));
            QCOMPARE(doc.object().value(QStringLiteral("KPlugin")).toObject().value(QStringLiteral("Id")).toString(),
                     sharesId);
        }

        // Install all companion widgets
        QVERIFY(mod.installAllCompanions());
        QCOMPARE(mod.installedCompanionCount(), 3);
        QCOMPARE(mod.totalUserPlasmoidCount(), 3);

        // Export selection to JSON
        const QString exportPath = root.filePath(QStringLiteral("widgets.json"));
        const QVariantMap expRes = mod.exportToFile(exportPath);
        QVERIFY(expRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(expRes.value(QStringLiteral("count")).toInt(), 3);

        // Uninstall single widget & verify directory removed
        QVERIFY(mod.uninstallWidget(sharesId));
        QVERIFY(!QFileInfo::exists(metaPath));
        QCOMPARE(mod.installedCompanionCount(), 2);

        // Uninstall all remaining companion widgets
        QVERIFY(mod.uninstallAllCompanions());
        QCOMPARE(mod.installedCompanionCount(), 0);
        QCOMPARE(mod.totalUserPlasmoidCount(), 0);

        // Import JSON -> reinstalls all 3 companion widgets!
        const QVariantMap impRes = mod.importFromFile(exportPath);
        QVERIFY(impRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(impRes.value(QStringLiteral("installed")).toInt(), 3);
        QCOMPARE(mod.installedCompanionCount(), 3);

        // Reject invalid export format
        const PlasmaQoL::WidgetsImportResult bad =
            PlasmaQoL::WidgetsCatalog::parseImportJson(QByteArrayLiteral(R"({"format":"wrong","version":1})"));
        QVERIFY(!bad.ok);
    }
};

QTEST_MAIN(TestWidgets)
#include "TestWidgets.moc"
