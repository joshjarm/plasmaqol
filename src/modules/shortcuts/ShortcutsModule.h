// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "DesktopEntryItem.h"
#include "LocalShortcutsIO.h"
#include "SettingsWatcher.h"
#include "ShortcutEntry.h"
#include "ShortcutsListModel.h"

namespace PlasmaQoL {

class ModuleRegistry;

class ShortcutsModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* model READ model CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int assignedCount READ assignedCount NOTIFY countsChanged)
    Q_PROPERTY(int customCount READ customCount NOTIFY countsChanged)
    Q_PROPERTY(int conflictCount READ conflictCount NOTIFY countsChanged)
    Q_PROPERTY(QVariantList components READ components NOTIFY countsChanged)
    Q_PROPERTY(QVariantList sidebarGroups READ sidebarGroups NOTIFY countsChanged)
    Q_PROPERTY(QVariantList localApps READ localApps NOTIFY localShortcutsChanged)
    Q_PROPERTY(QString filterMode READ filterMode WRITE setFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QString componentFilter READ componentFilter WRITE setComponentFilter NOTIFY filterChanged)
    Q_PROPERTY(QString subCategoryFilter READ subCategoryFilter WRITE setSubCategoryFilter NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)

  public:
    explicit ShortcutsModule(ModuleRegistry* registry = nullptr, QString configPath = QString(), bool useDbus = true,
                             QString userAppsDir = QString(), QString kxmlguiDir = QString(),
                             QString appShortcutsJsonPath = QString(), QString kwinScriptsDir = QString(),
                             QObject* parent = nullptr);

    QObject* model() { return &m_model; }

    int totalCount() const { return static_cast<int>(m_allActions.size()); }
    int assignedCount() const { return m_assignedCount; }
    int customCount() const { return m_customCount; }
    int conflictCount() const { return m_conflictCount; }
    int customCommandsCount() const { return m_customCommandsCount; }
    QVariantList components() const { return m_components; }
    QVariantList sidebarGroups() const { return m_sidebarGroups; }
    QVariantList localApps() const { return m_localApps; }

    QString filterMode() const { return m_filterMode; }
    void setFilterMode(const QString& mode);

    QString componentFilter() const { return m_componentFilter; }
    void setComponentFilter(const QString& compId);

    QString subCategoryFilter() const { return m_subCategoryFilter; }
    void setSubCategoryFilter(const QString& subCat);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString& query);

    Q_INVOKABLE void refresh();

    /// Convert a Qt key + modifiers from QML Keys.onPressed into a normalized portable key sequence.
    Q_INVOKABLE QString formatKeyEvent(int key, int modifiers) const;

    /// Check if assigning keySequence to componentId/actionId would collide with any existing shortcut.
    Q_INVOKABLE QStringList findConflictsForKey(const QString& keySequence, const QString& ignoreComponentId,
                                                const QString& ignoreActionId) const;
    /// The same for a shortcut that works in one application only: KDE treats its key as a global one.
    Q_INVOKABLE QStringList findConflictsForAppShortcut(const QString& keySequence) const;

    /// Update a shortcut live via org.kde.KGlobalAccel D-Bus (and persist to kglobalshortcutsrc).
    Q_INVOKABLE bool setShortcut(const QString& componentId, const QString& actionId, const QStringList& newKeys);
    Q_INVOKABLE bool resetShortcutToDefault(const QString& componentId, const QString& actionId);
    Q_INVOKABLE bool clearShortcut(const QString& componentId, const QString& actionId);

    /// Create & manage brand-new global shortcuts (Custom Command/Script OR Application Launcher).
    Q_INVOKABLE QVariantList searchAvailableApps(const QString& query) const;
    Q_INVOKABLE bool createCommandShortcut(const QString& name, const QString& command, const QString& iconName,
                                           const QString& keySequence);
    Q_INVOKABLE bool createAppShortcut(const QString& desktopId, const QString& keySequence);
    Q_INVOKABLE bool deleteCustomShortcut(const QString& componentId, const QString& actionId);

    /// App-Specific shortcuts (Native KDE kxmlgui5 local overrides + App-Scoped Commands for any app).
    Q_INVOKABLE QVariantList kxmlGuiActionsForApp(const QString& appId, const QString& query = QString(),
                                                  bool overridesOnly = false) const;
    Q_INVOKABLE QVariantList appScopedShortcutsForApp(const QString& appKey, const QString& query = QString()) const;
    Q_INVOKABLE bool setKXmlGuiShortcut(const QString& rcFilePath, const QString& actionId, const QString& keySequence);
    Q_INVOKABLE bool createAppScopedShortcut(const QString& name, const QString& command, const QString& iconName,
                                             const QString& targetDesktopId, const QString& targetAppName,
                                             const QString& keySequence);
    Q_INVOKABLE bool updateAppScopedShortcutKey(const QString& shortcutId, const QString& newKeySequence);
    Q_INVOKABLE bool deleteAppScopedShortcut(const QString& shortcutId);
    Q_INVOKABLE bool isPlainEditingKey(const QString& keySequence) const;

    /// The single keys of "Ctrl+Alt+T", to draw them as separate caps.
    Q_INVOKABLE static QStringList keyParts(const QString& sequence);

    /// Look up KWin actions by exact action IDs (or prefix match when ending with '*').
    Q_INVOKABLE QVariantList kwinActionsMatching(const QStringList& actionPatterns) const;

    /// Export/Import shortcuts JSON profiles.
    Q_INVOKABLE QVariantMap exportShortcutsToFile(const QString& filePathOrUrl, bool customizedOnly = false) const;
    Q_INVOKABLE QVariantMap importShortcutsFromFile(const QString& filePathOrUrl);

    /// Everything a suite snapshot keeps for this module: customized global shortcuts, custom commands, app-specific
    /// shortcuts and in-app shortcuts of KDE applications.
    QJsonObject snapshot() const;
    /// Sections missing from `snapshot` (written by an older version) change nothing. `skipped` counts entries that
    /// have no place on this PC, `commands` the custom commands that were saved.
    QVariantMap restoreSnapshot(const QJsonObject& snapshot);

  Q_SIGNALS:
    void countsChanged();
    void localShortcutsChanged();
    void filterChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    void applyFilters();
    void enrichServiceActions();
    void rebuildSidebarGroups();
    void refreshLocalShortcuts();
    /// Tell the user that a key was saved, and which other actions use it.
    void reportSaved(const QString& message, const QStringList& conflicts);
    void reloadAppScopedKWinScript() const;
    void addUnboundCommands();
    /// Read the application folders again on the next refresh. Their timestamps are too coarse to notice a change
    /// that directly follows another one.
    void forgetInstalledApps() { m_appDirStamps.clear(); }

    struct ImportCounts {
        int applied = 0;
        int skipped = 0;
    };
    ImportCounts applyImportedKeys(const QVector<ShortcutImportEntry>& entries);
    QString appName(const QString& desktopId) const;
    QString startupWmClass(const QString& desktopId) const;
    /// Give an installed application's launch action (or one of its other actions) a global key.
    bool bindAppAction(const QString& desktopId, const QString& actionId, const QStringList& keys, QString* errorOut);

    /// Each returns the number of entries that could not be restored.
    int restoreCommands(const QJsonArray& commands, QStringList& errors);
    int restoreAppScopedShortcuts(const QJsonArray& shortcuts, QStringList& errors);
    int restoreInAppShortcuts(const QJsonArray& shortcuts, QStringList& errors);

    /// Write the .desktop file that runs an app-specific command and make it known to KDE's shortcut service.
    bool installAppScopedRunner(const AppScopedShortcut& shortcut, QString* errorOut) const;
    /// Save the app-specific shortcuts and regenerate the KWin script that listens for them.
    bool saveAppScopedShortcuts();

    struct ServiceBinding {
        ShortcutAction action;
        QStringList keys;
    };
    /// Bind new .desktop files once KDE's application database lists them.
    void bindNewServices(const QVector<ServiceBinding>& bindings);
    /// Keep trying until KDE's shortcut service has seen a new .desktop file, then bind the keys.
    void bindWhenServiceIsKnown(const ShortcutAction& act, const QStringList& keys, int attemptsLeft);
    /// The .desktop file behind a service shortcut, from the application folders or KDE's own kglobalaccel folder.
    QString serviceDesktopPath(const QString& desktopId) const;
    const ShortcutAction* findAction(const QString& componentId, const QString& actionId) const;
    bool applyViaDbus(const ShortcutAction& act, const QStringList& newKeys, bool registerFirst,
                      QString* errorOut) const;
    bool writeServiceShortcutOffline(const QString& desktopId, const QString& actionId,
                                     const QStringList& newKeys) const;

    ModuleRegistry* m_registry = nullptr;
    QString m_configPath;
    bool m_useDbus = true;
    QString m_userAppsDir;
    QString m_runnersDir;
    QString m_kxmlguiDir;
    QString m_appShortcutsJsonPath;
    QString m_kwinScriptsDir;
    QString m_kwinRcPath;
    QStringList m_systemAppsDirs;
    SettingsWatcher m_watcher;
    QList<QDateTime> m_appDirStamps;

    QVector<DesktopAppEntry> m_installedApps;
    QVector<ShortcutAction> m_allActions;
    QVector<KXmlGuiShortcutAction> m_kxmlguiActions;
    QVector<AppScopedShortcut> m_appScopedShortcuts;
    QVariantList m_localApps;
    ShortcutsListModel m_model;
    QVariantList m_components;
    QVariantList m_sidebarGroups;
    int m_assignedCount = 0;
    int m_customCount = 0;
    int m_conflictCount = 0;
    int m_customCommandsCount = 0;

    QString m_filterMode = QStringLiteral("assigned");
    QString m_componentFilter = QStringLiteral("__all__");
    QString m_subCategoryFilter = QStringLiteral("all");
    QString m_searchQuery;
    bool m_batchSuppressRefresh = false;
};

} // namespace PlasmaQoL
