// SPDX-License-Identifier: GPL-3.0-or-later

#include <QSignalSpy>
#include <QTest>

#include <KLocalizedString>

#include "ModuleRegistry.h"

class TestModuleRegistry : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void registersDefaultSuiteModules() {
        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();

        QCOMPARE(registry.rowCount(), 10);
        QCOMPARE(registry.indexOf(QStringLiteral("shares")), 0);

        const QVariantMap shares = registry.moduleById(QStringLiteral("shares"));
        QCOMPARE(shares.value(QStringLiteral("isReady")).toBool(), true);
        QCOMPARE(shares.value(QStringLiteral("badgeCount")).toInt(), 0);

        const QVariantMap grid = registry.moduleById(QStringLiteral("desktop-grid"));
        QCOMPARE(grid.value(QStringLiteral("isReady")).toBool(), true);

        const QVariantMap tiling = registry.moduleById(QStringLiteral("quick-tiling"));
        QCOMPARE(tiling.value(QStringLiteral("isReady")).toBool(), true);

        const QVariantMap resize = registry.moduleById(QStringLiteral("easy-resize"));
        QCOMPARE(resize.value(QStringLiteral("isReady")).toBool(), true);

        const QVariantMap widgets = registry.moduleById(QStringLiteral("widgets"));
        QCOMPARE(widgets.value(QStringLiteral("isReady")).toBool(), true);

        QVERIFY(registry.moduleById(QStringLiteral("nonexistent")).isEmpty());
    }

    void updatesBadgeCountAndClampsNegative() {
        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();

        QSignalSpy spy(&registry, &QAbstractItemModel::dataChanged);
        QVERIFY(registry.setBadgeCount(QStringLiteral("shares"), 4));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(registry.moduleById(QStringLiteral("shares")).value(QStringLiteral("badgeCount")).toInt(), 4);

        QVERIFY(registry.setBadgeCount(QStringLiteral("shares"), -3));
        QCOMPARE(registry.moduleById(QStringLiteral("shares")).value(QStringLiteral("badgeCount")).toInt(), 0);

        QVERIFY(!registry.setBadgeCount(QStringLiteral("missing"), 2));
    }

    void reRegisteringUpdatesInPlace() {
        PlasmaQoL::ModuleRegistry registry;
        registry.registerModule(PlasmaQoL::ModuleInfo{
            .id = QStringLiteral("demo"),
            .name = QStringLiteral("Demo"),
            .subtitle = QStringLiteral("Initial"),
            .description = QStringLiteral("Desc"),
            .iconName = QStringLiteral("folder"),
            .status = PlasmaQoL::ModuleInfo::Status::Soon,
            .badgeCount = 0,
        });
        QCOMPARE(registry.rowCount(), 1);

        registry.registerModule(PlasmaQoL::ModuleInfo{
            .id = QStringLiteral("demo"),
            .name = QStringLiteral("Demo Updated"),
            .subtitle = QStringLiteral("Ready now"),
            .description = QStringLiteral("Desc"),
            .iconName = QStringLiteral("folder"),
            .status = PlasmaQoL::ModuleInfo::Status::Ready,
            .badgeCount = 3,
        });
        QCOMPARE(registry.rowCount(), 1);
        QCOMPARE(registry.moduleById(QStringLiteral("demo")).value(QStringLiteral("name")).toString(),
                 QStringLiteral("Demo Updated"));
        QCOMPARE(registry.moduleById(QStringLiteral("demo")).value(QStringLiteral("isReady")).toBool(), true);
    }
};

QTEST_MAIN(TestModuleRegistry)
#include "TestModuleRegistry.moc"
