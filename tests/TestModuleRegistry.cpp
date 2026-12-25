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

        QCOMPARE(registry.rowCount(), 12);
        QCOMPARE(registry.indexOf(QStringLiteral("shares")), 0);

        const QVariantMap shares = registry.moduleById(QStringLiteral("shares"));
        QVERIFY(!shares.isEmpty());
        QCOMPARE(shares.value(QStringLiteral("badgeCount")).toInt(), 0);

        const QVariantMap grid = registry.moduleById(QStringLiteral("desktop-grid"));
        QVERIFY(!grid.isEmpty());

        const QVariantMap tiling = registry.moduleById(QStringLiteral("quick-tiling"));
        QVERIFY(!tiling.isEmpty());

        const QVariantMap resize = registry.moduleById(QStringLiteral("easy-resize"));
        QVERIFY(!resize.isEmpty());

        const QVariantMap widgets = registry.moduleById(QStringLiteral("widgets"));
        QVERIFY(!widgets.isEmpty());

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
            .iconName = QStringLiteral("folder"),
            .badgeCount = 0,
        });
        QCOMPARE(registry.rowCount(), 1);

        registry.registerModule(PlasmaQoL::ModuleInfo{
            .id = QStringLiteral("demo"),
            .name = QStringLiteral("Demo Updated"),
            .iconName = QStringLiteral("folder"),
            .badgeCount = 3,
        });
        QCOMPARE(registry.rowCount(), 1);
        QCOMPARE(registry.moduleById(QStringLiteral("demo")).value(QStringLiteral("name")).toString(),
                 QStringLiteral("Demo Updated"));
    }
};

QTEST_MAIN(TestModuleRegistry)
#include "TestModuleRegistry.moc"
