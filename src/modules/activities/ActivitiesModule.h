// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "ActivityRule.h"

namespace PlasmaQoL {

class ModuleRegistry;

struct Activity {
    QString id;
    QString name;
    QString icon;
};

/// Puts apps into Plasma's activities. Creating and naming the activities stays in System Settings.
class ActivitiesModule : public QObject {
    Q_OBJECT

    /// By name: id, name, icon, current and the apps in it (id, name, icon, others: names of its other activities).
    Q_PROPERTY(QVariantList activities READ activities NOTIFY stateChanged)
    Q_PROPERTY(bool pickingWindow READ pickingWindow NOTIFY pickingWindowChanged)

  public:
    explicit ActivitiesModule(ModuleRegistry* registry, QString kwinRulesPath = QString(),
                              QString userAppsDir = QString(), QStringList systemAppsDirs = {}, bool useDbus = true,
                              QObject* parent = nullptr);

    QVariantList activities() const;
    bool pickingWindow() const { return m_pickingWindow; }

    void setActivities(QVector<Activity> activities, const QString& currentId);

    Q_INVOKABLE void refresh();
    /// Every app that can be put in an activity: id, name, icon, category and the ids of its activities.
    Q_INVOKABLE QVariantList apps() const;
    /// Makes these the apps of an activity.
    Q_INVOKABLE bool setApps(const QString& activityId, const QStringList& appIds);
    Q_INVOKABLE void removeApp(const QString& activityId, const QString& appId);
    /// Lets the user click a window to find an app that has no launcher or whose windows are not recognized.
    Q_INVOKABLE void pickWindow();
    Q_INVOKABLE void openActivitySettings();
    /// The icon, or a general one if the theme lacks it. Slow for hundreds of icons, so only for those on screen.
    Q_INVOKABLE QString availableIcon(const QString& name) const;

    /// Remember the app a window belongs to, given KWin's description of the window. Returns the app's id.
    QString addWindow(const QVariantMap& windowInfo);

    QJsonObject snapshot();
    QVariantMap restoreSnapshot(const QJsonObject& snapshot);

  Q_SIGNALS:
    void stateChanged();
    void pickingWindowChanged();
    void windowPicked(const QString& appId);
    void statusBannerRequested(const QString& message, bool isError);

  private Q_SLOTS:
    void loadActivities();
    void onActivityRemoved(const QString& activityId);

  private:
    struct App {
        QString id;
        QString name;
        QString icon;
        QString category;
        QString windowPattern;
        bool hidden = false;
    };

    void loadApps();
    void loadRules();
    void forgetDeletedActivities();
    bool saveRules(QVector<ActivityRule> rules);
    const App* findApp(const QString& appId) const;
    const Activity* findActivity(const QString& activityId) const;

    ModuleRegistry* m_registry;
    QString m_kwinRulesPath;
    QString m_userAppsDir;
    QStringList m_systemAppsDirs;
    bool m_useDbus;
    bool m_pickingWindow = false;
    QVector<Activity> m_activities;
    QString m_currentActivity;
    QVector<ActivityRule> m_rules;
    QVector<App> m_apps;
    QVector<App> m_pickedApps; ///< Apps found by clicking a window, which replace the ones with the same id
};

} // namespace PlasmaQoL
