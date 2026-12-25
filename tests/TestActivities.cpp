// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>

#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedQmlContext>
#include <KLocalizedString>

#include "ActivitiesModule.h"
#include "ActivityRule.h"
#include "TitleBarRule.h"

using namespace PlasmaQoL;
using namespace Qt::StringLiterals;

Q_IMPORT_QML_PLUGIN(io_github_joshjarm_plasmaqol_activitiesPlugin)

namespace {

void writeFile(const QString& path, const QByteArray& content) {
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(content);
}

/// A PC with a few launchers and two activities.
struct FakePc {
    QTemporaryDir dir;
    QString rules = dir.filePath(u"kwinrulesrc"_s);
    std::unique_ptr<ActivitiesModule> module;

    explicit FakePc(const QByteArray& rulesFile = {}, const QString& idSuffix = {}) {
        const QDir apps(dir.filePath(u"apps"_s));
        apps.mkpath(u"."_s);
        launcher("org.kde.kate", "Name=Kate\nExec=kate -b %U\nCategories=Utility;");
        launcher("firefox", "Name=Firefox\nExec=firefox %u\nStartupWMClass=org.mozilla.firefox\nCategories=Network;");
        launcher("steam", "Name=Steam\nExec=/usr/bin/steam %U\nCategories=Game;");
        launcher("Factorio", "Name=Factorio\nExec=steam steam://rungameid/427520\nCategories=Game;");
        launcher("hidden", "Name=Hidden\nExec=hidden\nNoDisplay=true");
        if (!rulesFile.isEmpty()) {
            writeFile(rules, rulesFile);
        }
        module = std::make_unique<ActivitiesModule>(nullptr, rules, apps.path(), QStringList(), false);
        module->setActivities({{.id = u"work"_s + idSuffix, .name = u"Work"_s, .icon = {}},
                               {.id = u"games"_s + idSuffix, .name = u"Gaming"_s, .icon = {}}},
                              u"work"_s + idSuffix);
        module->refresh();
    }

    void launcher(const char* id, const QByteArray& keys) const {
        writeFile(dir.filePath(u"apps/%1.desktop"_s.arg(QLatin1StringView(id))),
                  "[Desktop Entry]\nType=Application\n" + keys + '\n');
    }

    QStringList appsIn(const QString& activity) const {
        QStringList ids;
        for (const QVariant& entry : module->activities()) {
            if (entry.toMap().value(u"id"_s) == activity) {
                for (const QVariant& app : entry.toMap().value(u"apps"_s).toList()) {
                    ids.append(app.toMap().value(u"id"_s).toString());
                }
            }
        }
        return ids;
    }
};

} // namespace

class TestActivities : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain("plasmaqol"); }

    void findsTheProgramOfALauncher_data() {
        QTest::addColumn<QString>("exec");
        QTest::addColumn<QString>("program");
        QTest::newRow("plain") << u"kate -b %U"_s << u"kate"_s;
        QTest::newRow("path") << u"\"/opt/My App/app\" %f"_s << u"app"_s;
        QTest::newRow("env") << u"env A=b C=d /usr/bin/gimp"_s << u"gimp"_s;
        QTest::newRow("flatpak") << u"/usr/bin/flatpak run --branch=stable --command=vlc org.videolan.VLC"_s
                                 << u"vlc"_s;
        QTest::newRow("flatpak without command") << u"flatpak run org.videolan.VLC"_s << QString();
        QTest::newRow("script") << u"python3 /opt/tool.py"_s << QString();
        QTest::newRow("steam game") << u"steam steam://rungameid/1"_s << QString();
        QTest::newRow("empty") << QString() << QString();
    }
    void findsTheProgramOfALauncher() {
        QFETCH(const QString, exec);
        QFETCH(const QString, program);
        QCOMPARE(ActivityRuleIO::programOf(exec), program);
    }

    void recognizesTheWindowsOfAnApp() {
        const FakePc pc;
        QVERIFY(pc.module->setApps(u"games"_s, {u"org.kde.kate"_s, u"firefox"_s, u"steam"_s, u"Factorio"_s}));
        const auto appOf = [&pc](const QString& windowClass) {
            QStringList found;
            for (const ActivityRule& rule : ActivityRuleIO::readRules(pc.rules)) {
                if (ActivityRuleIO::matches(rule.windowPattern, windowClass)) {
                    found.append(rule.appId);
                }
            }
            return found.join(u' ');
        };
        QCOMPARE(appOf(u"org.kde.kate"_s), u"org.kde.kate"_s);
        QCOMPARE(appOf(u"Kate"_s), u"org.kde.kate"_s); // X11
        QCOMPARE(appOf(u"org.mozilla.firefox"_s), u"firefox"_s);
        QCOMPARE(appOf(u"steam_app_427520"_s), u"Factorio"_s);
        QCOMPARE(appOf(u"steam"_s), u"steam"_s); // Not Factorio, although Steam starts it
        QCOMPARE(appOf(u"orgXkde.kate"_s), QString());
        QCOMPARE(appOf(u"kate2"_s), QString());
    }

    void writesARuleKWinUnderstands() {
        const FakePc pc;
        QVERIFY(pc.module->setApps(u"games"_s, {u"org.kde.kate"_s}));
        QVERIFY(pc.module->setApps(u"work"_s, {u"org.kde.kate"_s}));
        const KConfig cfg(pc.rules, KConfig::SimpleConfig);
        const KConfigGroup rule = cfg.group(u"plasmaqol-activity-org.kde.kate"_s);
        QCOMPARE(rule.readEntry("Description"), u"Kate"_s);
        QCOMPARE(rule.readEntry("activity"), u"games,work"_s);
        QCOMPARE(rule.readEntry("activityrule"), u"2"_s);
        QCOMPARE(rule.readEntry("wmclass"), u"(?i)^(org\\.kde\\.kate|kate)$"_s);
        QCOMPARE(rule.readEntry("wmclassmatch"), u"3"_s);
        QCOMPARE(rule.readEntry("types"), u"33"_s);
    }

    void leavesOtherRulesAlone() {
        const FakePc pc(
            "[General]\nOrder=gone,mine\n\n[mine]\nDescription=Mine\nabove=true\naboverule=2\nwmclass=kate\n"
            "wmclassmatch=1\nunknownkey=7\n");
        QVERIFY(pc.module->setApps(u"games"_s, {u"org.kde.kate"_s, u"steam"_s}));
        {
            const KConfig cfg(pc.rules, KConfig::SimpleConfig);
            QCOMPARE(cfg.group(u"General"_s).readEntry("Order"),
                     u"gone,mine,plasmaqol-activity-org.kde.kate,plasmaqol-activity-steam"_s);
            QCOMPARE(cfg.group(u"mine"_s).readEntry("unknownkey"), u"7"_s);
        }
        // The Title Bars page leaves them out, and editing there keeps them.
        QCOMPARE(TitleBarConfigIO::readRules(pc.rules).size(), 1);

        TitleBarRule bars = TitleBarConfigIO::readRules(pc.rules).constFirst();
        bars.above = false;
        QVERIFY(TitleBarConfigIO::upsertRule(pc.rules, bars));
        QCOMPARE(ActivityRuleIO::readRules(pc.rules).size(), 2);

        QVERIFY(pc.module->setApps(u"games"_s, {}));
        const KConfig cfg(pc.rules, KConfig::SimpleConfig);
        QCOMPARE(cfg.group(u"General"_s).readEntry("Order"), u"gone,mine"_s);
        QCOMPARE(cfg.groupList().filter(u"plasmaqol"_s), QStringList());
        QVERIFY(cfg.hasGroup(u"mine"_s));
    }

    void choosesAndRemovesApps() {
        const FakePc pc;
        QSignalSpy changes(pc.module.get(), &ActivitiesModule::stateChanged);
        QVERIFY(pc.module->setApps(u"games"_s, {u"steam"_s, u"Factorio"_s, u"not-installed"_s}));
        QVERIFY(changes.count() > 0);
        QCOMPARE(pc.appsIn(u"games"_s), QStringList({u"Factorio"_s, u"steam"_s}));
        QVERIFY(pc.module->setApps(u"work"_s, {u"firefox"_s, u"steam"_s}));
        QCOMPARE(pc.appsIn(u"games"_s), QStringList({u"Factorio"_s, u"steam"_s}));
        QCOMPARE(pc.appsIn(u"work"_s), QStringList({u"firefox"_s, u"steam"_s}));

        pc.module->removeApp(u"games"_s, u"steam"_s);
        QCOMPARE(pc.appsIn(u"games"_s), QStringList({u"Factorio"_s}));
        QCOMPARE(pc.appsIn(u"work"_s), QStringList({u"firefox"_s, u"steam"_s}));
        QVERIFY(!pc.module->setApps(u"deleted"_s, {u"steam"_s}));

        QStringList names;
        for (const QVariant& app : pc.module->apps()) {
            names.append(app.toMap().value(u"name"_s).toString());
        }
        QCOMPARE(names, QStringList({u"Factorio"_s, u"Firefox"_s, u"Kate"_s, u"Steam"_s}));
    }

    void forgetsADeletedActivity() {
        const FakePc pc;
        QVERIFY(pc.module->setApps(u"games"_s, {u"steam"_s, u"firefox"_s}));
        QVERIFY(pc.module->setApps(u"work"_s, {u"firefox"_s}));
        QVERIFY(QMetaObject::invokeMethod(pc.module.get(), "onActivityRemoved", u"games"_s));
        const QVector<ActivityRule> rules = ActivityRuleIO::readRules(pc.rules);
        QCOMPARE(rules.size(), 1);
        QCOMPARE(rules.constFirst().appId, u"firefox"_s);
        QCOMPARE(rules.constFirst().activities, QStringList({u"work"_s}));
    }

    void forgetsActivitiesDeletedWhileItWasClosed() {
        const FakePc pc;
        QVERIFY(pc.module->setApps(u"games"_s, {u"steam"_s, u"firefox"_s}));
        QVERIFY(pc.module->setApps(u"work"_s, {u"firefox"_s}));

        ActivitiesModule later(nullptr, pc.rules, pc.dir.filePath(u"apps"_s), {}, false);
        later.refresh(); // The activity service does not answer
        QCOMPARE(ActivityRuleIO::readRules(pc.rules).size(), 2);

        later.setActivities({{.id = u"work"_s, .name = u"Work"_s, .icon = {}}}, u"work"_s);
        later.refresh();
        const QVector<ActivityRule> rules = ActivityRuleIO::readRules(pc.rules);
        QCOMPARE(rules.size(), 1);
        QCOMPARE(rules.constFirst().appId, u"firefox"_s);
        QCOMPARE(rules.constFirst().activities, QStringList({u"work"_s}));
    }

    void remembersEveryPickedWindow() {
        const FakePc pc;
        const auto pick = [](ActivitiesModule& module, const QString& windowClass) {
            return module.addWindow({{u"resourceClass"_s, windowClass}, {u"desktopFile"_s, u"firefox"_s}});
        };
        QCOMPARE(pick(*pc.module, u"first"_s), u"firefox"_s);
        QCOMPARE(pick(*pc.module, u"second"_s), u"firefox"_s);
        QCOMPARE(pc.module->apps().size(), 4); // Not in the list twice
        QVERIFY(pc.module->setApps(u"work"_s, {u"firefox"_s}));

        ActivitiesModule later(nullptr, pc.rules, pc.dir.filePath(u"apps"_s), {}, false);
        later.setActivities({{.id = u"work"_s, .name = u"Work"_s, .icon = {}}}, u"work"_s);
        later.refresh();
        QCOMPARE(pick(later, u"third"_s), u"firefox"_s);
        QVERIFY(later.setApps(u"work"_s, {u"firefox"_s}));
        const QString pattern = ActivityRuleIO::readRules(pc.rules).constFirst().windowPattern;
        for (const QString& name : {u"first"_s, u"second"_s, u"third"_s, u"org.mozilla.firefox"_s}) {
            QVERIFY2(ActivityRuleIO::matches(pattern, name), qPrintable(pattern));
        }
        QVERIFY(!ActivityRuleIO::matches(pattern, u"other"_s));
        QCOMPARE(ActivityRuleIO::withWindowClass(u"^mine\\)$"_s, u"new"_s), u"(?i)^(new)$"_s);
    }

    void findsAppsByTheirWindow() {
        const FakePc pc;
        const auto window = [](const char* windowClass, const char* desktopFile, const char* caption) {
            return QVariantMap{{u"resourceClass"_s, QString::fromLatin1(windowClass)},
                               {u"desktopFile"_s, QString::fromLatin1(desktopFile)},
                               {u"caption"_s, QString::fromUtf8(caption)}};
        };
        QCOMPARE(pc.module->addWindow(window("kate", "", "a")), u"org.kde.kate"_s);
        QCOMPARE(pc.module->addWindow(window("odd (class)", "firefox", "a")), u"firefox"_s);
        QCOMPARE(pc.module->addWindow(window("game.x86_64", "", "Level 3 – My-Game")), u"game.x86_64"_s);
        QVERIFY(pc.module->addWindow(window("plasmashell", "", "Panel")).isEmpty());

        QVERIFY(pc.module->setApps(u"games"_s, {u"firefox"_s, u"game.x86_64"_s}));
        const QVector<ActivityRule> rules = ActivityRuleIO::readRules(pc.rules);
        QCOMPARE(rules.size(), 2);
        QVERIFY(ActivityRuleIO::matches(rules[0].windowPattern, u"odd (class)"_s));
        QVERIFY(ActivityRuleIO::matches(rules[0].windowPattern, u"org.mozilla.firefox"_s));
        QCOMPARE(rules[1].name, u"My-Game"_s);

        // Still there after a restart, and still in the list to choose from
        ActivitiesModule later(nullptr, pc.rules, pc.dir.filePath(u"apps"_s), {}, false);
        later.setActivities(
            {{.id = u"work"_s, .name = u"Work"_s, .icon = {}}, {.id = u"games"_s, .name = u"Gaming"_s, .icon = {}}},
            u"work"_s);
        later.refresh();
        QCOMPARE(later.apps().size(), 5);
        QVERIFY(later.setApps(u"work"_s, {u"firefox"_s, u"game.x86_64"_s}));
        QVERIFY(ActivityRuleIO::matches(ActivityRuleIO::readRules(pc.rules)[0].windowPattern, u"odd (class)"_s));
    }

    void snapshotFindsActivitiesByName() {
        const FakePc oldPc;
        QVERIFY(oldPc.module->setApps(u"games"_s, {u"steam"_s}));
        QVERIFY(oldPc.module->setApps(u"work"_s, {u"org.kde.kate"_s}));
        QJsonObject saved = oldPc.module->snapshot();
        {
            // Saved while the activity service did not answer: still works on the same PC.
            ActivitiesModule alone(nullptr, oldPc.rules, oldPc.dir.filePath(u"apps"_s), {}, false);
            const QJsonObject withoutNames = alone.snapshot();
            QCOMPARE(oldPc.module->restoreSnapshot(withoutNames).value(u"skipped"_s).toInt(), 0);
        }

        const FakePc newPc({}, u"-new"_s);
        QVERIFY(newPc.module->setApps(u"work-new"_s, {u"firefox"_s}));
        const QVariantMap result = newPc.module->restoreSnapshot(saved);
        QVERIFY(result.value(u"ok"_s).toBool());
        QCOMPARE(result.value(u"skipped"_s).toInt(), 0);
        QCOMPARE(newPc.appsIn(u"games-new"_s), QStringList({u"steam"_s}));
        QCOMPARE(newPc.appsIn(u"work-new"_s), QStringList({u"firefox"_s, u"org.kde.kate"_s}));

        newPc.module->setActivities({{.id = u"other"_s, .name = u"Other"_s, .icon = {}}}, u"other"_s);
        QCOMPARE(newPc.module->restoreSnapshot(saved).value(u"skipped"_s).toInt(), 2);
        saved[u"apps"_s] = QJsonArray{5, QJsonObject{{u"id"_s, u"a]b"_s}}};
        QCOMPARE(newPc.module->restoreSnapshot(saved).value(u"skipped"_s).toInt(), 2);
    }

    void pageShowsTheActivities() {
        const FakePc pc;
        QQmlEngine engine;
        KLocalization::setupLocalizedContext(&engine);
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&warnings](const QList<QQmlError>& errors) {
            for (const QQmlError& error : errors) {
                warnings.append(error.toString());
            }
        });
        QQmlComponent component(&engine, "io.github.joshjarm.plasmaqol.activities", "ActivitiesPage");
        const std::unique_ptr<QObject> page(
            component.createWithInitialProperties({{u"controller"_s, QVariant::fromValue(pc.module.get())}}));
        QVERIFY2(page != nullptr, qPrintable(component.errorString()));
        QQuickWindow window;
        window.resize(1000, 700);
        qobject_cast<QQuickItem*>(page.get())->setParentItem(window.contentItem());
        window.show();
        QVERIFY(pc.module->setApps(u"games"_s, {u"steam"_s, u"Factorio"_s}));
        pc.module->removeApp(u"games"_s, u"steam"_s);

        QObject* dialog = nullptr;
        for (QObject* child : page->children()) {
            if (QLatin1StringView(child->metaObject()->className()).startsWith("ChooseAppsDialog"_L1)) {
                dialog = child;
            }
        }
        QVERIFY(dialog != nullptr);
        QVERIFY(QMetaObject::invokeMethod(dialog, "openFor", pc.module->activities().constFirst()));
        QTRY_VERIFY(dialog->property("opened").toBool());
        QCOMPARE(dialog->property("activityName").toString(), u"Gaming"_s);
        QCOMPARE(dialog->property("chosenCount").toInt(), 1);
        QCOMPARE(dialog->property("shownApps").toList().size(), 4);

        pc.module->setActivities({}, {});
        QCOMPARE(warnings, QStringList());
    }
};

QTEST_MAIN(TestActivities)

#include "TestActivities.moc"
