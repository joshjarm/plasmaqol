// SPDX-License-Identifier: GPL-3.0-or-later

#include "ActivitiesModule.h"

#include <algorithm>
#include <utility>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QHash>
#include <QIcon>
#include <QJsonArray>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <KLocalizedString>

#include "KWinSession.h"
#include "ModuleRegistry.h"

namespace PlasmaQoL {

namespace {

constexpr int kTimeoutMs = 1500;
constexpr int kPickTimeoutMs = 30000;
constexpr QLatin1StringView kService("org.kde.ActivityManager");
constexpr QLatin1StringView kPath("/ActivityManager/Activities");
constexpr QLatin1StringView kInterface("org.kde.ActivityManager.Activities");

QDBusMessage callActivityManager(const QString& method) {
    return QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall(kService, kPath, kInterface, method),
                                              QDBus::Block, kTimeoutMs);
}

/// "Level 3 - Factorio" and "notes.txt — Kate" end with the app's name.
QString appNameFromTitle(const QString& title) {
    static const QRegularExpression kSeparator(QStringLiteral("\\s[-–—]\\s"));
    return title.split(kSeparator).constLast().trimmed();
}

} // namespace

ActivitiesModule::ActivitiesModule(ModuleRegistry* registry, QString kwinRulesPath, QString userAppsDir,
                                   QStringList systemAppsDirs, bool useDbus, QObject* parent)
    : QObject(parent), m_registry(registry), m_kwinRulesPath(std::move(kwinRulesPath)),
      m_userAppsDir(std::move(userAppsDir)), m_systemAppsDirs(std::move(systemAppsDirs)), m_useDbus(useDbus) {
    if (m_kwinRulesPath.isEmpty()) {
        m_kwinRulesPath = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
                              .filePath(QStringLiteral("kwinrulesrc"));
    }
    if (m_userAppsDir.isEmpty()) {
        m_userAppsDir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
                            .filePath(QStringLiteral("applications"));
        m_systemAppsDirs = DesktopEntryIO::systemAppDirs(m_userAppsDir);
    }
    loadRules();

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        for (const char* signal :
             {"ActivityAdded", "ActivityNameChanged", "ActivityIconChanged", "CurrentActivityChanged"}) {
            bus.connect(kService, kPath, kInterface, QLatin1StringView(signal), this, SLOT(loadActivities()));
        }
        bus.connect(kService, kPath, kInterface, QStringLiteral("ActivityRemoved"), this,
                    SLOT(onActivityRemoved(QString)));
    }
}

QVariantList ActivitiesModule::activities() const {
    QVariantList list;
    for (const Activity& activity : m_activities) {
        QVariantList apps;
        for (const ActivityRule& rule : m_rules) {
            if (!rule.activities.contains(activity.id)) {
                continue;
            }
            QStringList others;
            for (const Activity& other : m_activities) {
                if (other.id != activity.id && rule.activities.contains(other.id)) {
                    others.append(other.name);
                }
            }
            const App* app = findApp(rule.appId);
            apps.append(QVariantMap{
                {QStringLiteral("id"), rule.appId},
                {QStringLiteral("name"), app != nullptr ? app->name : rule.name},
                {QStringLiteral("icon"), app != nullptr ? app->icon : QString()},
                {QStringLiteral("others"), others},
            });
        }
        list.append(QVariantMap{
            {QStringLiteral("id"), activity.id},
            {QStringLiteral("name"), activity.name},
            {QStringLiteral("icon"), activity.icon},
            {QStringLiteral("current"), activity.id == m_currentActivity},
            {QStringLiteral("apps"), apps},
        });
    }
    return list;
}

QVariantList ActivitiesModule::apps() const {
    QVariantList list;
    for (const App& app : m_apps) {
        const auto rule = std::ranges::find(m_rules, app.id, &ActivityRule::appId);
        if (app.hidden && rule == m_rules.cend()) {
            continue;
        }
        list.append(QVariantMap{
            {QStringLiteral("id"), app.id},
            {QStringLiteral("name"), app.name},
            {QStringLiteral("icon"), app.icon},
            {QStringLiteral("category"), app.category},
            {QStringLiteral("activities"), rule != m_rules.cend() ? rule->activities : QStringList()},
        });
    }
    return list;
}

void ActivitiesModule::refresh() {
    loadRules();
    loadApps();
    loadActivities();
    forgetDeletedActivities();
}

void ActivitiesModule::forgetDeletedActivities() {
    // KWin keeps the windows of a deleted activity in all activities and refuses to move them.
    if (m_activities.isEmpty()) {
        return; // The activity service is not running, so nothing is known about them.
    }
    QVector<ActivityRule> rules = m_rules;
    for (ActivityRule& rule : rules) {
        rule.activities.removeIf([this](const QString& id) { return findActivity(id) == nullptr; });
    }
    if (rules != m_rules) {
        saveRules(std::move(rules));
    }
}

void ActivitiesModule::loadApps() {
    const QVector<DesktopAppEntry> launchers = DesktopEntryIO::scanDirectories(m_userAppsDir, m_systemAppsDirs);
    QHash<QString, int> launchersOfProgram;
    for (const DesktopAppEntry& launcher : launchers) {
        launchersOfProgram[ActivityRuleIO::programOf(launcher.execLine)] += launcher.hidden ? 0 : 1;
    }

    m_apps = m_pickedApps;
    for (const DesktopAppEntry& launcher : launchers) {
        const QString id = launcher.desktopId.chopped(8); // ".desktop"
        if (findApp(id) != nullptr) {
            continue;
        }
        const bool ownProgram = launchersOfProgram.value(ActivityRuleIO::programOf(launcher.execLine)) <= 1;
        m_apps.append({
            .id = id,
            .name = launcher.name,
            .icon = launcher.iconName,
            .category = launcher.primaryCategory,
            .windowPattern = ActivityRuleIO::patternFor(ActivityRuleIO::windowClasses(launcher, ownProgram)),
            .hidden = launcher.hidden,
        });
    }
    for (const ActivityRule& rule : std::as_const(m_rules)) {
        if (findApp(rule.appId) == nullptr) {
            m_apps.append(
                {.id = rule.appId, .name = rule.name, .icon = {}, .category = {}, .windowPattern = rule.windowPattern});
        }
    }
    std::ranges::sort(m_apps,
                      [](const App& a, const App& b) { return QString::localeAwareCompare(a.name, b.name) < 0; });
}

void ActivitiesModule::loadRules() {
    m_rules = ActivityRuleIO::readRules(m_kwinRulesPath);
    std::ranges::sort(m_rules, [](const ActivityRule& a, const ActivityRule& b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("activities"), static_cast<int>(m_rules.size()));
    }
}

void ActivitiesModule::loadActivities() {
    if (!m_useDbus) {
        Q_EMIT stateChanged();
        return;
    }
    QVector<Activity> found;
    const QDBusMessage reply = callActivityManager(QStringLiteral("ListActivitiesWithInformation"));
    if (reply.type() == QDBusMessage::ReplyMessage && reply.signature() == QLatin1StringView("a(ssssi)")) {
        const auto list = reply.arguments().constFirst().value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            Activity activity;
            QString description;
            int state = 0;
            list.beginStructure();
            list >> activity.id >> activity.name >> description >> activity.icon >> state;
            list.endStructure();
            found.append(activity);
        }
        list.endArray();
    }
    setActivities(std::move(found),
                  callActivityManager(QStringLiteral("CurrentActivity")).arguments().value(0).toString());
}

void ActivitiesModule::setActivities(QVector<Activity> activities, const QString& currentId) {
    m_activities = std::move(activities);
    m_currentActivity = currentId;
    std::ranges::sort(m_activities, [](const Activity& a, const Activity& b) {
        return QString::localeAwareCompare(a.name, b.name) < 0;
    });
    Q_EMIT stateChanged();
}

void ActivitiesModule::onActivityRemoved(const QString& activityId) {
    loadRules();
    loadActivities();
    // The service may still list it while it announces the removal.
    m_activities.removeIf([&activityId](const Activity& activity) { return activity.id == activityId; });
    forgetDeletedActivities();
    Q_EMIT stateChanged();
}

bool ActivitiesModule::saveRules(QVector<ActivityRule> rules) {
    rules.removeIf([](const ActivityRule& rule) { return rule.activities.isEmpty(); });
    QString error;
    const bool saved = ActivityRuleIO::writeRules(m_kwinRulesPath, rules, &error);
    if (!saved) {
        Q_EMIT statusBannerRequested(error, true);
    } else if (m_useDbus && !KWinSession::reconfigure()) {
        Q_EMIT statusBannerRequested(i18n("Saved, but KWin could not be told. It applies after you log in again."),
                                     true);
    }
    loadRules();
    Q_EMIT stateChanged();
    return saved;
}

bool ActivitiesModule::setApps(const QString& activityId, const QStringList& appIds) {
    if (findActivity(activityId) == nullptr) {
        Q_EMIT statusBannerRequested(i18n("That activity no longer exists."), true);
        return false;
    }
    loadRules();
    QVector<ActivityRule> rules = m_rules;
    for (ActivityRule& rule : rules) {
        rule.activities.removeAll(activityId);
        if (appIds.contains(rule.appId)) {
            rule.activities.append(activityId);
        }
    }
    for (const QString& appId : appIds) {
        const App* app = findApp(appId);
        if (app == nullptr) {
            continue;
        }
        const auto rule = std::ranges::find(rules, appId, &ActivityRule::appId);
        if (rule == rules.end()) {
            rules.append(
                {.appId = appId, .name = app->name, .windowPattern = app->windowPattern, .activities = {activityId}});
        } else if (std::ranges::find(m_pickedApps, appId, &App::id) != m_pickedApps.cend()) {
            rule->windowPattern = app->windowPattern;
        }
    }
    return saveRules(std::move(rules));
}

void ActivitiesModule::removeApp(const QString& activityId, const QString& appId) {
    QStringList remaining;
    for (const ActivityRule& rule : std::as_const(m_rules)) {
        if (rule.appId != appId && rule.activities.contains(activityId)) {
            remaining.append(rule.appId);
        }
    }
    setApps(activityId, remaining);
}

void ActivitiesModule::pickWindow() {
    if (!m_useDbus || m_pickingWindow) {
        return;
    }
    m_pickingWindow = true;
    Q_EMIT pickingWindowChanged();

    const QDBusPendingCall call = QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
                                       QStringLiteral("org.kde.KWin"), QStringLiteral("queryWindowInfo")),
        kPickTimeoutMs);
    connect(new QDBusPendingCallWatcher(call, this), &QDBusPendingCallWatcher::finished, this,
            [this](QDBusPendingCallWatcher* watcher) {
                watcher->deleteLater();
                m_pickingWindow = false;
                Q_EMIT pickingWindowChanged();
                const QDBusPendingReply<QVariantMap> reply = *watcher;
                // An error means that the user pressed Escape.
                if (const QString appId = reply.isError() ? QString() : addWindow(reply.value()); !appId.isEmpty()) {
                    Q_EMIT windowPicked(appId);
                }
            });
}

QString ActivitiesModule::addWindow(const QVariantMap& windowInfo) {
    const QString windowClass = windowInfo.value(QStringLiteral("resourceClass")).toString();
    if (windowClass.isEmpty() || windowClass == QLatin1StringView("plasmashell")) {
        Q_EMIT statusBannerRequested(i18n("That is not an app's window."), true);
        return {};
    }

    const App* known = findApp(windowInfo.value(QStringLiteral("desktopFile")).toString());
    if (known == nullptr) {
        const auto match = std::ranges::find_if(
            m_apps, [&windowClass](const App& app) { return ActivityRuleIO::matches(app.windowPattern, windowClass); });
        known = match != m_apps.cend() ? &*match : nullptr;
    }
    if (known != nullptr && ActivityRuleIO::matches(known->windowPattern, windowClass)) {
        return known->id;
    }

    App app;
    if (known != nullptr) {
        app = *known;
        // The rule may know windows that were picked earlier.
        const auto rule = std::ranges::find(m_rules, app.id, &ActivityRule::appId);
        app.windowPattern = ActivityRuleIO::withWindowClass(
            rule != m_rules.cend() ? rule->windowPattern : app.windowPattern, windowClass);
    } else {
        const QString name = appNameFromTitle(windowInfo.value(QStringLiteral("caption")).toString());
        app = {.id = windowClass,
               .name = name.isEmpty() ? windowClass : name,
               .icon = {},
               .category = {},
               .windowPattern = ActivityRuleIO::patternFor({windowClass})};
    }
    m_pickedApps.removeIf([&app](const App& picked) { return picked.id == app.id; });
    m_pickedApps.append(app);
    loadApps();
    Q_EMIT stateChanged();
    return app.id;
}

QString ActivitiesModule::availableIcon(const QString& name) const {
    const bool found = !name.isEmpty() && (QDir::isAbsolutePath(name) || QIcon::hasThemeIcon(name));
    return found ? name : QStringLiteral("application-x-executable");
}

void ActivitiesModule::openActivitySettings() {
    if (!QProcess::startDetached(QStringLiteral("systemsettings"), {QStringLiteral("kcm_activities")})) {
        Q_EMIT statusBannerRequested(i18n("Could not open System Settings."), true);
    }
}

const ActivitiesModule::App* ActivitiesModule::findApp(const QString& appId) const {
    const auto app = std::ranges::find(m_apps, appId, &App::id);
    return app != m_apps.cend() ? &*app : nullptr;
}

const Activity* ActivitiesModule::findActivity(const QString& activityId) const {
    const auto activity = std::ranges::find(m_activities, activityId, &Activity::id);
    return activity != m_activities.cend() ? &*activity : nullptr;
}

QJsonObject ActivitiesModule::snapshot() {
    loadRules();
    loadActivities();
    QJsonArray apps;
    for (const ActivityRule& rule : std::as_const(m_rules)) {
        QJsonArray activities;
        for (const QString& id : rule.activities) {
            // Activities have other ids on another PC, so their names are needed to find them again.
            const Activity* activity = findActivity(id);
            activities.append(QJsonObject{{QStringLiteral("id"), id},
                                          {QStringLiteral("name"), activity != nullptr ? activity->name : QString()}});
        }
        apps.append(QJsonObject{{QStringLiteral("id"), rule.appId},
                                {QStringLiteral("name"), rule.name},
                                {QStringLiteral("windows"), rule.windowPattern},
                                {QStringLiteral("activities"), activities}});
    }
    return {{QStringLiteral("apps"), apps}};
}

QVariantMap ActivitiesModule::restoreSnapshot(const QJsonObject& snapshot) {
    loadRules();
    loadActivities();
    QVector<ActivityRule> rules = m_rules;
    int skipped = 0;
    const QJsonArray apps = snapshot.value(QStringLiteral("apps")).toArray();
    for (const auto& value : apps) {
        const QJsonObject app = value.toObject();
        ActivityRule restored{.appId = app.value(QStringLiteral("id")).toString(),
                              .name = app.value(QStringLiteral("name")).toString(),
                              .windowPattern = app.value(QStringLiteral("windows")).toString(),
                              .activities = {}};
        const QJsonArray activities = app.value(QStringLiteral("activities")).toArray();
        for (const auto& entry : activities) {
            const Activity* activity = findActivity(entry.toObject().value(QStringLiteral("id")).toString());
            if (activity == nullptr) {
                const auto named = std::ranges::find(
                    m_activities, entry.toObject().value(QStringLiteral("name")).toString(), &Activity::name);
                activity = named != m_activities.cend() ? &*named : nullptr;
            }
            if (activity != nullptr && !restored.activities.contains(activity->id)) {
                restored.activities.append(activity->id);
            }
        }
        if (restored.activities.isEmpty() || restored.appId.isEmpty() || restored.windowPattern.isEmpty() ||
            !QRegularExpression(restored.windowPattern).isValid()) {
            ++skipped;
            continue;
        }
        rules.removeIf([&restored](const ActivityRule& rule) { return rule.appId == restored.appId; });
        rules.append(restored);
    }
    if (!saveRules(std::move(rules))) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("Could not save the window rules.")}};
    }
    return {{QStringLiteral("ok"), true}, {QStringLiteral("skipped"), skipped}};
}

} // namespace PlasmaQoL
