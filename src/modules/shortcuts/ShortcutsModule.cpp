// SPDX-License-Identifier: GPL-3.0-or-later

#include "ShortcutsModule.h"

#include <algorithm>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QKeySequence>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "KWinSession.h"
#include "KeyCapture.h"
#include "ModuleRegistry.h"

struct PlasmaQoLKeySequenceTuple {
    QList<int> keys;
};

Q_DECLARE_METATYPE(PlasmaQoLKeySequenceTuple)
Q_DECLARE_METATYPE(QList<PlasmaQoLKeySequenceTuple>)

const QDBusArgument& operator>>(const QDBusArgument& arg, PlasmaQoLKeySequenceTuple& tuple) {
    arg.beginStructure();
    arg >> tuple.keys;
    arg.endStructure();
    return arg; // NOLINT(bugprone-return-const-ref-from-parameter)
}

QDBusArgument& operator<<(QDBusArgument& arg, const PlasmaQoLKeySequenceTuple& tuple) {
    arg.beginStructure();
    arg << tuple.keys;
    arg.endStructure();
    return arg;
}

namespace {

QString normalizeLocalPath(const QString& pathOrUrl) {
    QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith(QLatin1StringView("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

QStringList defaultSystemAppDirs(const QString& userAppsDir) {
    QStringList dirs;
    const QString home = QDir::homePath();
    const QStringList candidates = {
        QDir(home).filePath(QStringLiteral(".local/share/flatpak/exports/share/applications")),
        QStringLiteral("/var/lib/flatpak/exports/share/applications"),
        QStringLiteral("/usr/local/share/applications"),
        QStringLiteral("/usr/share/applications"),
    };
    const QString cleanUser = QDir::cleanPath(userAppsDir);
    for (const QString& c : candidates) {
        const QString clean = QDir::cleanPath(c);
        if (clean != cleanUser && !dirs.contains(clean)) {
            dirs.append(clean);
        }
    }
    return dirs;
}

QString sanitizeCommandSlug(const QString& name) {
    QString slug = name.trimmed().toLower();
    static const QRegularExpression kBad(QStringLiteral("[^a-z0-9]+"));
    slug.replace(kBad, QStringLiteral("-"));
    slug.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (slug.isEmpty()) {
        slug = QStringLiteral("command");
    }
    if (slug.size() > 36) {
        slug.truncate(36);
    }
    return slug;
}

bool isCommandDesktopFile(const QString& desktopPath) {
    if (desktopPath.isEmpty() || !QFileInfo::exists(desktopPath)) {
        return false;
    }
    const KConfig cfg(desktopPath, KConfig::SimpleConfig);
    const KConfigGroup grp = cfg.group(QStringLiteral("Desktop Entry"));
    return grp.readEntry(QStringLiteral("X-KDE-GlobalAccel-CommandShortcut"), false);
}

/// In Exec= lines "%" starts a field code such as %f, so a literal one is written twice.
QString commandToExec(QString command) {
    return command.replace(QLatin1Char('%'), QStringLiteral("%%"));
}

QString execToCommand(QString exec) {
    return exec.replace(QStringLiteral("%%"), QStringLiteral("%"));
}

/// Default keys a .desktop file ships for one of its actions (X-KDE-Shortcuts=Meta+E,...).
QStringList desktopDefaultKeys(const QString& desktopPath, const QString& actionId) {
    if (desktopPath.isEmpty()) {
        return {};
    }
    const KConfig cfg(desktopPath, KConfig::SimpleConfig);
    const QString groupName = actionId == QLatin1StringView("_launch") ? QStringLiteral("Desktop Entry")
                                                                       : QStringLiteral("Desktop Action ") + actionId;
    QStringList keys;
    for (const QString& key : cfg.group(groupName).readEntry(QStringLiteral("X-KDE-Shortcuts"), QStringList())) {
        const QString normalized = PlasmaQoL::ShortcutConfigIO::normalizeKeySequence(key);
        if (!normalized.isEmpty()) {
            keys.append(normalized);
        }
    }
    return keys;
}

QString desktopActionFriendlyName(const QString& desktopPath, const QString& actionId) {
    if (desktopPath.isEmpty() || !QFileInfo::exists(desktopPath) || actionId.isEmpty()) {
        return {};
    }
    const KConfig cfg(desktopPath, KConfig::SimpleConfig);
    const QString groupName = QStringLiteral("Desktop Action ") + actionId;
    if (!cfg.hasGroup(groupName)) {
        return {};
    }
    return cfg.group(groupName).readEntry(QStringLiteral("Name"), QString()).trimmed();
}

} // namespace

namespace PlasmaQoL {

ShortcutsModule::ShortcutsModule(ModuleRegistry* registry, QString configPath, bool useDbus, QString userAppsDir,
                                 QString kxmlguiDir, QString appShortcutsJsonPath, QString kwinScriptsDir,
                                 QObject* parent)
    : QObject(parent), m_registry(registry), m_configPath(std::move(configPath)), m_useDbus(useDbus),
      m_userAppsDir(std::move(userAppsDir)), m_kxmlguiDir(std::move(kxmlguiDir)),
      m_appShortcutsJsonPath(std::move(appShortcutsJsonPath)), m_kwinScriptsDir(std::move(kwinScriptsDir)),
      m_model(this) {
    qDBusRegisterMetaType<PlasmaQoLKeySequenceTuple>();
    qDBusRegisterMetaType<QList<PlasmaQoLKeySequenceTuple>>();

    if (m_configPath.isEmpty()) {
        const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        m_configPath = QDir(cfgDir).filePath(QStringLiteral("kglobalshortcutsrc"));
    }
    const QString cfgBaseDir = QFileInfo(m_configPath).absolutePath();
    if (m_userAppsDir.isEmpty()) {
        if (m_useDbus) {
            const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
            m_userAppsDir = QDir(dataHome).filePath(QStringLiteral("applications"));
        } else {
            m_userAppsDir = QDir(cfgBaseDir).filePath(QStringLiteral("applications"));
        }
    }
    // KDE's shortcut service loads every .desktop file in this folder at login, bound to a key or not.
    m_runnersDir = QFileInfo(m_userAppsDir).dir().filePath(QStringLiteral("kglobalaccel"));
    if (m_useDbus) {
        m_systemAppsDirs = defaultSystemAppDirs(m_userAppsDir);
        if (m_kxmlguiDir.isEmpty()) {
            m_kxmlguiDir = LocalShortcutsIO::defaultKXmlGuiDir();
        }
        if (m_appShortcutsJsonPath.isEmpty()) {
            m_appShortcutsJsonPath = LocalShortcutsIO::defaultAppShortcutsJsonPath();
        }
        if (m_kwinScriptsDir.isEmpty()) {
            m_kwinScriptsDir = LocalShortcutsIO::defaultKWinScriptsDir();
        }
        const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        m_kwinRcPath = QDir(cfgDir).filePath(QStringLiteral("kwinrc"));
    } else {
        if (m_appShortcutsJsonPath.isEmpty()) {
            m_appShortcutsJsonPath = QDir(cfgBaseDir).filePath(QStringLiteral("app-shortcuts.json"));
        }
        if (m_kwinScriptsDir.isEmpty()) {
            m_kwinScriptsDir = QDir(cfgBaseDir).filePath(QStringLiteral("kwin-scripts"));
        }
        m_kwinRcPath = QDir(cfgBaseDir).filePath(QStringLiteral("kwinrc"));
    }

    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(200);
    connect(&m_reloadTimer, &QTimer::timeout, this, &ShortcutsModule::refresh);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfigFile();
        m_reloadTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &ShortcutsModule::onConfigDirChanged);

    watchConfigFile();
    refresh();
}

void ShortcutsModule::watchConfigFile() {
    const QFileInfo info(m_configPath);
    const QString parentDir = info.absolutePath();
    if (!parentDir.isEmpty() && QDir(parentDir).exists() && !m_watcher.directories().contains(parentDir)) {
        m_watcher.addPath(parentDir);
    }
    if (info.exists() && !m_watcher.files().contains(m_configPath)) {
        m_watcher.addPath(m_configPath);
    }
}

void ShortcutsModule::onConfigDirChanged() {
    // The folder is ~/.config, where every application saves its settings. React only to our own file.
    watchConfigFile();
    if (QFileInfo(m_configPath).lastModified() != m_configStamp) {
        m_reloadTimer.start();
    }
}

QString ShortcutsModule::serviceDesktopPath(const QString& desktopId) const {
    for (const DesktopAppEntry& app : m_installedApps) {
        if (app.desktopId == desktopId) {
            return app.effectivePath;
        }
    }
    QString own = QDir(m_runnersDir).filePath(desktopId);
    if (QFileInfo::exists(own)) {
        return own;
    }
    return m_useDbus ? QStandardPaths::locate(QStandardPaths::GenericDataLocation,
                                              QStringLiteral("kglobalaccel/") + desktopId)
                     : QString();
}

void ShortcutsModule::addUnboundCommands() {
    // KDE drops a command from kglobalshortcutsrc once it has no key, but it still exists and can be bound again.
    for (const DesktopAppEntry& app : m_installedApps) {
        if (!app.desktopId.startsWith(QLatin1StringView("net.local.")) ||
            findAction(app.desktopId, QStringLiteral("_launch")) != nullptr ||
            !isCommandDesktopFile(app.effectivePath)) {
            continue;
        }
        ShortcutAction act;
        act.componentId = app.desktopId;
        act.componentName = app.name;
        act.actionId = QStringLiteral("_launch");
        act.actionName = app.name;
        act.isServiceShortcut = true;
        m_allActions.append(act);
    }
}

void ShortcutsModule::setFilterMode(const QString& mode) {
    if (m_filterMode == mode) {
        return;
    }
    m_filterMode = mode;
    applyFilters();
    Q_EMIT filterChanged();
}

void ShortcutsModule::setComponentFilter(const QString& compId) {
    if (m_componentFilter == compId) {
        return;
    }
    m_componentFilter = compId;
    if (compId != QLatin1StringView("kwin")) {
        m_subCategoryFilter = QStringLiteral("all");
    }
    applyFilters();
    Q_EMIT filterChanged();
}

void ShortcutsModule::setSubCategoryFilter(const QString& subCat) {
    if (m_subCategoryFilter == subCat) {
        return;
    }
    m_subCategoryFilter = subCat;
    applyFilters();
    Q_EMIT filterChanged();
}

void ShortcutsModule::setSearchQuery(const QString& query) {
    if (m_searchQuery == query) {
        return;
    }
    m_searchQuery = query;
    applyFilters();
    Q_EMIT filterChanged();
}

void ShortcutsModule::enrichServiceActions() {
    // Reading every .desktop file takes a while, so do it only after an application folder changed.
    QList<QDateTime> stamps{QFileInfo(m_userAppsDir).lastModified()};
    for (const QString& dir : m_systemAppsDirs) {
        stamps.append(QFileInfo(dir).lastModified());
    }
    if (stamps != m_appDirStamps) {
        m_installedApps = DesktopEntryIO::scanDirectories(m_userAppsDir, m_systemAppsDirs);
        m_appDirStamps = stamps;
    }
    addUnboundCommands();

    // Filter out internal app-scoped command runners so App-Specific shortcuts stay strictly separated from Global!
    m_allActions.removeIf([](const ShortcutAction& act) {
        return act.componentId.startsWith(QLatin1StringView("net.local.plasmaqol-scoped-"));
    });

    QHash<QString, const DesktopAppEntry*> byId;
    byId.reserve(m_installedApps.size());
    for (const DesktopAppEntry& app : m_installedApps) {
        byId.insert(app.desktopId, &app);
    }

    for (ShortcutAction& act : m_allActions) {
        if (!act.isServiceShortcut) {
            continue;
        }
        act.defaultKeys = desktopDefaultKeys(serviceDesktopPath(act.componentId), act.actionId);
        const DesktopAppEntry* app = byId.value(act.componentId, nullptr);
        if (app != nullptr) {
            act.componentName = app->name;
            if (!app->iconName.isEmpty()) {
                act.iconName = app->iconName;
            }
            act.isCommandShortcut = isCommandDesktopFile(app->effectivePath);
            if (act.isCommandShortcut) {
                act.commandExec = execToCommand(app->execLine);
                if (act.actionId == QLatin1StringView("_launch")) {
                    act.actionName = app->name;
                }
            } else if (act.actionId == QLatin1StringView("_launch")) {
                act.actionName = i18n("Launch %1", app->name);
            } else {
                const QString friendlyAct = desktopActionFriendlyName(app->effectivePath, act.actionId);
                if (!friendlyAct.isEmpty()) {
                    act.actionName = friendlyAct;
                }
            }
        }
        act.groupCategory = ShortcutConfigIO::classifyGroup(act);
        if (act.iconName.isEmpty()) {
            act.iconName = ShortcutConfigIO::iconForComponent(act.componentId, act.isCommandShortcut, true);
        }
    }

    std::ranges::sort(m_allActions, [](const ShortcutAction& a, const ShortcutAction& b) {
        const int cmpComp = QString::compare(a.componentName, b.componentName, Qt::CaseInsensitive);
        if (cmpComp != 0) {
            return cmpComp < 0;
        }
        return QString::compare(a.actionName, b.actionName, Qt::CaseInsensitive) < 0;
    });
    ShortcutConfigIO::computeConflicts(m_allActions);
}

void ShortcutsModule::rebuildSidebarGroups() {
    struct CompMeta {
        QString id;
        QString name;
        QString icon;
        QString group;
        bool isCommand = false;
        bool isService = false;
        int assigned = 0;
        int total = 0;
        int conflicts = 0;
    };

    QHash<QString, CompMeta> byComp;
    for (const ShortcutAction& act : m_allActions) {
        CompMeta& m = byComp[act.componentId];
        if (m.id.isEmpty()) {
            m.id = act.componentId;
            m.name = act.componentName;
            m.icon = act.iconName;
            m.group = act.groupCategory;
            m.isCommand = act.isCommandShortcut;
            m.isService = act.isServiceShortcut;
        }
        m.total += 1;
        if (act.isAssigned()) {
            m.assigned += 1;
        }
        if (act.hasConflict) {
            m.conflicts += 1;
        }
    }

    struct GroupSpec {
        QString id;
        QString title;
        QString icon;
    };
    const QVector<GroupSpec> groupOrder = {
        {.id = QStringLiteral("commands"),
         .title = i18n("CUSTOM COMMANDS"),
         .icon = QStringLiteral("utilities-terminal")},
        {.id = QStringLiteral("windows"),
         .title = i18n("WINDOW MANAGEMENT"),
         .icon = QStringLiteral("preferences-system-windows")},
        {.id = QStringLiteral("plasma"), .title = i18n("PLASMA DESKTOP"), .icon = QStringLiteral("plasma")},
        {.id = QStringLiteral("media"),
         .title = i18n("AUDIO, MEDIA & POWER"),
         .icon = QStringLiteral("audio-volume-high")},
        {.id = QStringLiteral("apps"), .title = i18n("APPLICATIONS"), .icon = QStringLiteral("applications-other")},
        {.id = QStringLiteral("other"), .title = i18n("OTHER SERVICES"), .icon = QStringLiteral("preferences-other")},
    };

    QVariantList groupsOut;
    for (const GroupSpec& gs : groupOrder) {
        QVector<CompMeta> members;
        for (auto it = byComp.cbegin(); it != byComp.cend(); ++it) {
            if (it.value().group == gs.id) {
                members.push_back(it.value());
            }
        }
        if (members.isEmpty()) {
            continue;
        }
        std::ranges::sort(members, [](const CompMeta& a, const CompMeta& b) {
            return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
        });

        QVariantList items;
        for (const CompMeta& m : members) {
            items.append(QVariantMap{
                {QStringLiteral("id"), m.id},
                {QStringLiteral("name"), m.name},
                {QStringLiteral("icon"), m.icon.isEmpty() ? gs.icon : m.icon},
                {QStringLiteral("assignedCount"), m.assigned},
                {QStringLiteral("totalCount"), m.total},
                {QStringLiteral("conflictCount"), m.conflicts},
                {QStringLiteral("isCommand"), m.isCommand},
                {QStringLiteral("isService"), m.isService},
            });
        }
        groupsOut.append(QVariantMap{
            {QStringLiteral("groupId"), gs.id},
            {QStringLiteral("title"), gs.title},
            {QStringLiteral("icon"), gs.icon},
            {QStringLiteral("items"), items},
        });
    }
    m_sidebarGroups = std::move(groupsOut);
}

void ShortcutsModule::refresh() {
    m_configStamp = QFileInfo(m_configPath).lastModified();
    m_allActions = ShortcutConfigIO::parseFile(m_configPath);
    enrichServiceActions();

    int assigned = 0;
    int custom = 0;
    int conflicts = 0;
    int commands = 0;
    QMap<QString, QString> compNames;

    for (const ShortcutAction& act : m_allActions) {
        if (act.isAssigned()) {
            ++assigned;
        }
        if (act.isCustom) {
            ++custom;
        }
        if (act.hasConflict) {
            ++conflicts;
        }
        if (act.isCommandShortcut) {
            ++commands;
        }
        compNames.insert(act.componentId, act.componentName);
    }

    m_assignedCount = assigned;
    m_customCount = custom;
    m_conflictCount = conflicts;
    m_customCommandsCount = commands;

    QVector<QPair<QString, QString>> sortedComps;
    sortedComps.reserve(compNames.size());
    for (auto it = compNames.cbegin(); it != compNames.cend(); ++it) {
        sortedComps.push_back({it.key(), it.value()});
    }
    std::ranges::sort(sortedComps, [](const auto& a, const auto& b) {
        return QString::compare(a.second, b.second, Qt::CaseInsensitive) < 0;
    });

    m_components.clear();
    m_components.append(QVariantMap{
        {QStringLiteral("id"), QStringLiteral("__all__")},
        {QStringLiteral("name"), i18n("All components (%1)", sortedComps.size())},
    });
    for (const auto& [id, name] : sortedComps) {
        m_components.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), name},
        });
    }

    rebuildSidebarGroups();
    refreshLocalShortcuts();

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("shortcuts"), m_conflictCount > 0 ? m_conflictCount : m_assignedCount);
    }

    applyFilters();
    Q_EMIT countsChanged();
}

void ShortcutsModule::refreshLocalShortcuts() {
    m_kxmlguiActions = LocalShortcutsIO::scanKXmlGuiShortcuts(m_kxmlguiDir);
    m_appScopedShortcuts = LocalShortcutsIO::loadAppScopedShortcuts(m_appShortcutsJsonPath);

    struct LocalAppSummary {
        QString id;
        QString name;
        QString icon;
        QString targetDesktopId;
        QString kdeAppId;
        QString matchKey;
        int nativeCount = 0;
        int nativeOverrides = 0;
        int scopedCount = 0;
    };

    QHash<QString, LocalAppSummary> byKey;
    for (const KXmlGuiShortcutAction& a : m_kxmlguiActions) {
        const QString key = a.appId.toLower();
        LocalAppSummary& s = byKey[key];
        if (s.id.isEmpty()) {
            s.id = QStringLiteral("local:") + key;
            s.name = a.appName;
            s.icon = a.appIcon;
            s.kdeAppId = a.appId;
            s.matchKey = key;
        }
        s.nativeCount += 1;
        if (a.hasOverride && !a.shortcut.isEmpty()) {
            s.nativeOverrides += 1;
        }
    }

    for (const AppScopedShortcut& sc : m_appScopedShortcuts) {
        const QString key = sc.targetWindowClass.toLower();
        LocalAppSummary& s = byKey[key];
        if (s.id.isEmpty()) {
            s.id = QStringLiteral("local:") + key;
            s.name = sc.targetAppName.isEmpty() ? sc.targetWindowClass : sc.targetAppName;
            s.icon = sc.iconName;
            s.targetDesktopId = sc.targetDesktopId;
            s.matchKey = key;
            for (const DesktopAppEntry& app : m_installedApps) {
                if (app.desktopId == sc.targetDesktopId && !app.iconName.isEmpty()) {
                    s.icon = app.iconName;
                    break;
                }
            }
        }
        if (s.targetDesktopId.isEmpty()) {
            s.targetDesktopId = sc.targetDesktopId;
        }
        s.scopedCount += 1;
    }

    QVector<LocalAppSummary> sorted;
    sorted.reserve(byKey.size());
    int totalLocal = 0;
    for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
        sorted.push_back(it.value());
        totalLocal += it.value().nativeOverrides + it.value().scopedCount;
    }
    std::ranges::sort(sorted, [](const LocalAppSummary& a, const LocalAppSummary& b) {
        const int aActive = a.scopedCount + a.nativeOverrides;
        const int bActive = b.scopedCount + b.nativeOverrides;
        if ((aActive > 0) != (bActive > 0)) {
            return aActive > 0;
        }
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });

    QVariantList out;
    out.reserve(sorted.size());
    for (const LocalAppSummary& s : sorted) {
        out.append(QVariantMap{
            {QStringLiteral("id"), s.id},
            {QStringLiteral("matchKey"), s.matchKey},
            {QStringLiteral("kdeAppId"), s.kdeAppId},
            {QStringLiteral("targetDesktopId"), s.targetDesktopId},
            {QStringLiteral("name"), s.name},
            {QStringLiteral("icon"), s.icon.isEmpty() ? QStringLiteral("application-x-executable") : s.icon},
            {QStringLiteral("nativeCount"), s.nativeCount},
            {QStringLiteral("nativeOverridesCount"), s.nativeOverrides},
            {QStringLiteral("scopedCount"), s.scopedCount},
            {QStringLiteral("isKdeNative"), !s.kdeAppId.isEmpty()},
        });
    }

    m_localApps = std::move(out);
    m_totalAppSpecificCount = totalLocal;
    Q_EMIT localShortcutsChanged();
}

void ShortcutsModule::reloadAppScopedKWinScript() const {
    if (!m_useDbus) {
        return;
    }
    const QString pluginId = QString::fromLatin1(LocalShortcutsIO::kAppShortcutsScriptPluginId);
    const QString file = QDir(m_kwinScriptsDir).filePath(pluginId + QStringLiteral("/contents/code/main.js"));
    KWinSession::reloadScript(pluginId, m_appScopedShortcuts.isEmpty() ? QString() : file,
                              QStringLiteral("PlasmaQoL_AppScoped_"));
}

void ShortcutsModule::applyFilters() {
    m_model.setFilteredEntries(m_allActions, m_filterMode, m_componentFilter, m_searchQuery, m_subCategoryFilter);
}

QString ShortcutsModule::formatKeyEvent(int key, int modifiers) const {
    return portableKeySequence(key, modifiers);
}

QStringList ShortcutsModule::findConflictsForKey(const QString& keySequence, const QString& ignoreComponentId,
                                                 const QString& ignoreActionId) const {
    const QString norm = ShortcutConfigIO::normalizeKeySequence(keySequence);
    if (norm.isEmpty()) {
        return {};
    }

    QStringList conflicts;
    for (const ShortcutAction& act : m_allActions) {
        if (act.componentId == ignoreComponentId && act.actionId == ignoreActionId) {
            continue;
        }
        if (act.activeKeys.contains(norm, Qt::CaseInsensitive)) {
            conflicts.append(i18n("%1 · %2", act.componentName, act.actionName));
        }
    }
    return conflicts;
}

const ShortcutAction* ShortcutsModule::findAction(const QString& componentId, const QString& actionId) const {
    for (const ShortcutAction& act : m_allActions) {
        if (act.componentId == componentId && act.actionId == actionId) {
            return &act;
        }
    }
    return nullptr;
}

bool ShortcutsModule::applyViaDbus(const ShortcutAction& act, const QStringList& newKeys, bool registerFirst,
                                   QString* errorOut) const {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not connect to session D-Bus (org.kde.kglobalaccel).");
        }
        return false;
    }

    const QStringList actionTuple = {act.componentId, act.actionId, act.componentName, act.actionName};

    if (registerFirst) {
        QDBusMessage reg =
            QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                                           QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("doRegister"));
        reg << actionTuple;
        bus.call(reg, QDBus::Block, 3000);
    }

    QList<PlasmaQoLKeySequenceTuple> keyTuples;
    for (const QString& k : newKeys) {
        const QKeySequence seq = QKeySequence::fromString(k, QKeySequence::PortableText);
        if (seq.isEmpty()) {
            continue;
        }
        PlasmaQoLKeySequenceTuple tuple;
        tuple.keys = {
            seq.count() > 0 ? seq[0].toCombined() : 0,
            seq.count() > 1 ? seq[1].toCombined() : 0,
            seq.count() > 2 ? seq[2].toCombined() : 0,
            seq.count() > 3 ? seq[3].toCombined() : 0,
        };
        keyTuples.append(tuple);
    }

    if (registerFirst) {
        // SetPresent (0x2) | NoAutoloading (0x4) = 6 activates newly registered .desktop services immediately in Plasma
        // 6
        QDBusMessage setMsg =
            QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                                           QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("setShortcutKeys"));
        setMsg << actionTuple << QVariant::fromValue(keyTuples) << static_cast<uint>(6);
        bus.call(setMsg, QDBus::Block, 3000);
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"), QStringLiteral("org.kde.KGlobalAccel"),
        QStringLiteral("setForeignShortcutKeys"));
    msg << actionTuple << QVariant::fromValue(keyTuples);

    const QDBusMessage reply = bus.call(msg, QDBus::Block, 3000);
    if (reply.type() == QDBusMessage::ErrorMessage) {
        if (errorOut != nullptr) {
            *errorOut = reply.errorMessage();
        }
        return false;
    }
    return true;
}

bool ShortcutsModule::writeServiceShortcutOffline(const QString& desktopId, const QString& actionId,
                                                  const QStringList& newKeys) const {
    const QFileInfo fi(m_configPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        return false;
    }
    KConfig cfg(m_configPath, KConfig::SimpleConfig);
    KConfigGroup servicesGrp = cfg.group(QStringLiteral("services"));
    KConfigGroup grp = servicesGrp.group(desktopId);
    const QString activeStr = newKeys.isEmpty() ? QStringLiteral("none") : newKeys.join(QLatin1Char('\t'));
    grp.writeEntry(actionId, activeStr);
    cfg.sync();
    return cfg.accessMode() != KConfigBase::NoAccess;
}

bool ShortcutsModule::setShortcut(const QString& componentId, const QString& actionId, const QStringList& newKeys) {
    const ShortcutAction* act = findAction(componentId, actionId);
    if (act == nullptr) {
        Q_EMIT statusBannerRequested(i18n("Shortcut action not found."), true);
        return false;
    }

    QStringList normalized;
    for (const QString& k : newKeys) {
        const QString norm = ShortcutConfigIO::normalizeKeySequence(k);
        if (!norm.isEmpty()) {
            normalized.append(norm);
        }
    }
    normalized.removeDuplicates();

    if (m_useDbus) {
        QString dbusErr;
        if (!applyViaDbus(*act, normalized, false, &dbusErr)) {
            Q_EMIT statusBannerRequested(i18n("Could not update shortcut via KGlobalAccel: %1", dbusErr), true);
            return false;
        }
    } else if (act->isServiceShortcut) {
        writeServiceShortcutOffline(act->componentId, act->actionId, normalized);
    } else {
        // Direct file update for offline unit testing
        KConfig cfg(m_configPath, KConfig::SimpleConfig);
        KConfigGroup grp = cfg.group(act->componentId);
        const QString activeStr = normalized.isEmpty() ? QStringLiteral("none") : normalized.join(QLatin1Char('\t'));
        const QString defStr =
            act->defaultKeys.isEmpty() ? QStringLiteral("none") : act->defaultKeys.join(QLatin1Char('\t'));
        grp.writeEntry(act->actionId, QStringList{activeStr, defStr, act->actionName});
        cfg.sync();
    }

    if (!m_batchSuppressRefresh) {
        const QString label = normalized.isEmpty() ? i18n("cleared") : normalized.join(QStringLiteral(", "));
        Q_EMIT statusBannerRequested(i18n("Updated \"%1\" to %2.", act->actionName, label), false);
        refresh();
    }
    return true;
}

bool ShortcutsModule::resetShortcutToDefault(const QString& componentId, const QString& actionId) {
    const ShortcutAction* act = findAction(componentId, actionId);
    if (act == nullptr) {
        return false;
    }
    return setShortcut(componentId, actionId, act->defaultKeys);
}

bool ShortcutsModule::clearShortcut(const QString& componentId, const QString& actionId) {
    return setShortcut(componentId, actionId, {});
}

QVariantList ShortcutsModule::searchAvailableApps(const QString& query) const {
    const QString q = query.trimmed();
    QVariantList out;
    for (const DesktopAppEntry& app : m_installedApps) {
        if (app.hidden) {
            continue;
        }
        if (!q.isEmpty() && !app.name.contains(q, Qt::CaseInsensitive) &&
            !app.comment.contains(q, Qt::CaseInsensitive) && !app.desktopId.contains(q, Qt::CaseInsensitive)) {
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("desktopId"), app.desktopId},
            {QStringLiteral("name"), app.name},
            {QStringLiteral("comment"), app.comment},
            {QStringLiteral("iconName"),
             app.iconName.isEmpty() ? QStringLiteral("application-x-executable") : app.iconName},
            {QStringLiteral("primaryCategory"), app.primaryCategory},
        });
        if (out.size() >= 60) {
            break;
        }
    }
    return out;
}

bool ShortcutsModule::createCommandShortcut(const QString& name, const QString& command, const QString& iconName,
                                            const QString& keySequence) {
    const QString cleanName = name.trimmed();
    const QString cleanCmd = command.trimmed();
    const QString cleanKey = ShortcutConfigIO::normalizeKeySequence(keySequence);
    if (cleanName.isEmpty() || cleanCmd.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Enter both a shortcut name and a command to run."), true);
        return false;
    }

    if (!QDir().mkpath(m_userAppsDir)) {
        Q_EMIT statusBannerRequested(i18n("Could not create applications folder %1.", m_userAppsDir), true);
        return false;
    }

    const QString shortId = QUuid::createUuid().toString(QUuid::Id128).left(6);
    const QString desktopId =
        QStringLiteral("net.local.plasmaqol-%1-%2.desktop").arg(sanitizeCommandSlug(cleanName), shortId);
    const QString desktopPath = QDir(m_userAppsDir).filePath(desktopId);
    const QString cleanIcon = iconName.trimmed().isEmpty() ? QStringLiteral("utilities-terminal") : iconName.trimmed();

    KConfig desktopCfg(desktopPath, KConfig::SimpleConfig);
    KConfigGroup grp = desktopCfg.group(QStringLiteral("Desktop Entry"));
    grp.writeEntry(QStringLiteral("Type"), QStringLiteral("Application"));
    grp.writeEntry(QStringLiteral("Name"), cleanName);
    grp.writeEntry(QStringLiteral("Exec"), commandToExec(cleanCmd));
    grp.writeEntry(QStringLiteral("Icon"), cleanIcon);
    grp.writeEntry(QStringLiteral("NoDisplay"), true);
    grp.writeEntry(QStringLiteral("X-KDE-GlobalAccel-CommandShortcut"), true);
    if (!desktopCfg.sync()) {
        Q_EMIT statusBannerRequested(i18n("Could not write %1.", desktopPath), true);
        return false;
    }

    ShortcutAction act;
    act.componentId = desktopId;
    act.componentName = cleanName;
    act.actionId = QStringLiteral("_launch");
    act.actionName = cleanName;
    act.isServiceShortcut = true;
    act.isCommandShortcut = true;
    const QStringList keys = cleanKey.isEmpty() ? QStringList{} : QStringList{cleanKey};

    // Saved first, so the shortcut is listed right away and also works after the next login.
    if (!writeServiceShortcutOffline(desktopId, QStringLiteral("_launch"), keys)) {
        Q_EMIT statusBannerRequested(i18n("Could not save the shortcut to %1.", m_configPath), true);
        return false;
    }
    if (m_useDbus) {
        const QString sycoca = QStandardPaths::findExecutable(QStringLiteral("kbuildsycoca6"));
        if (sycoca.isEmpty()) {
            bindWhenServiceIsKnown(act, keys, 1);
        } else {
            auto* process = new QProcess(this);
            connect(process, &QProcess::finished, process, &QObject::deleteLater);
            connect(process, &QProcess::finished, this, [this, act, keys] { bindWhenServiceIsKnown(act, keys, 20); });
            process->start(sycoca, {});
        }
    }

    Q_EMIT statusBannerRequested(cleanKey.isEmpty()
                                     ? i18n("Created custom command \"%1\".", cleanName)
                                     : i18n("Created custom command \"%1\" bound to %2.", cleanName, cleanKey),
                                 false);
    refresh();
    return true;
}

void ShortcutsModule::bindWhenServiceIsKnown(const ShortcutAction& act, const QStringList& keys, int attemptsLeft) {
    if (!QFileInfo::exists(QDir(m_userAppsDir).filePath(act.componentId))) {
        return; // Deleted again in the meantime.
    }
    QString err;
    const bool sent = applyViaDbus(act, keys, true, &err);

    // Both calls above succeed even for services KDE doesn't know yet, so ask for the component itself.
    QDBusMessage lookup =
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                                       QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("getComponent"));
    lookup << act.componentId;
    if (sent && QDBusConnection::sessionBus().call(lookup, QDBus::Block, 3000).type() == QDBusMessage::ReplyMessage) {
        refresh();
        return;
    }
    if (attemptsLeft > 1) {
        QTimer::singleShot(250, this,
                           [this, act, keys, attemptsLeft] { bindWhenServiceIsKnown(act, keys, attemptsLeft - 1); });
        return;
    }
    Q_EMIT statusBannerRequested(
        i18n("Saved \"%1\", but KDE has not picked it up yet. It works after you log in again.", act.actionName), true);
}

bool ShortcutsModule::createAppShortcut(const QString& desktopId, const QString& keySequence) {
    const QString cleanId = desktopId.trimmed();
    const QString cleanKey = ShortcutConfigIO::normalizeKeySequence(keySequence);
    if (cleanId.isEmpty() || !cleanId.endsWith(QLatin1StringView(".desktop")) || cleanId.contains(QLatin1Char('/'))) {
        Q_EMIT statusBannerRequested(i18n("Select a valid application to bind."), true);
        return false;
    }
    if (cleanKey.isEmpty()) {
        // Binding nothing would silently clear the key the application already has.
        Q_EMIT statusBannerRequested(i18n("Record a key combination for the application first."), true);
        return false;
    }

    QString friendlyName = cleanId;
    for (const DesktopAppEntry& app : m_installedApps) {
        if (app.desktopId == cleanId) {
            friendlyName = app.name;
            break;
        }
    }

    ShortcutAction act;
    act.componentId = cleanId;
    act.componentName = friendlyName;
    act.actionId = QStringLiteral("_launch");
    act.actionName = i18n("Launch %1", friendlyName);
    act.isServiceShortcut = true;
    const QStringList keys{cleanKey};

    if (m_useDbus) {
        QString err;
        if (!applyViaDbus(act, keys, true, &err)) {
            Q_EMIT statusBannerRequested(i18n("Could not register application shortcut: %1", err), true);
            return false;
        }
    }
    if (!writeServiceShortcutOffline(cleanId, QStringLiteral("_launch"), keys)) {
        Q_EMIT statusBannerRequested(i18n("Could not save the shortcut to %1.", m_configPath), true);
        return false;
    }

    Q_EMIT statusBannerRequested(i18n("Bound \"%1\" to %2.", friendlyName, cleanKey), false);
    refresh();
    return true;
}

bool ShortcutsModule::deleteCustomShortcut(const QString& componentId, const QString& actionId) {
    const ShortcutAction* act = findAction(componentId, actionId);
    if (act == nullptr || !act->isServiceShortcut) {
        Q_EMIT statusBannerRequested(i18n("Only custom command or application launcher shortcuts can be removed."),
                                     true);
        return false;
    }

    const QString name = act->actionName;
    const bool wasCommand = act->isCommandShortcut;

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            QDBusMessage msg =
                QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                                               QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("unregister"));
            msg << componentId << actionId;
            bus.call(msg, QDBus::Block, 3000);
        }
    }

    // Remove entry from [services][componentId] in kglobalshortcutsrc
    KConfig cfg(m_configPath, KConfig::SimpleConfig);
    KConfigGroup servicesGrp = cfg.group(QStringLiteral("services"));
    if (servicesGrp.hasGroup(componentId)) {
        KConfigGroup compGrp = servicesGrp.group(componentId);
        compGrp.deleteEntry(actionId);
        if (compGrp.keyList().isEmpty()) {
            servicesGrp.deleteGroup(componentId);
        }
        cfg.sync();
    }

    // Remove the generated .desktop file ONLY if it is a user-owned command shortcut
    if (wasCommand && !componentId.contains(QLatin1Char('/')) && !componentId.contains(QLatin1StringView(".."))) {
        const QString desktopPath = QDir(m_userAppsDir).filePath(componentId);
        if (QFileInfo::exists(desktopPath) && isCommandDesktopFile(desktopPath)) {
            QFile::remove(desktopPath);
        }
    }

    Q_EMIT statusBannerRequested(i18n("Removed shortcut \"%1\".", name), false);
    refresh();
    return true;
}

QVariantList ShortcutsModule::kxmlGuiActionsForApp(const QString& appId, const QString& query,
                                                   bool overridesOnly) const {
    const QString q = query.trimmed();
    QVariantList out;
    for (const KXmlGuiShortcutAction& a : m_kxmlguiActions) {
        if (!appId.isEmpty() && QString::compare(a.appId, appId, Qt::CaseInsensitive) != 0) {
            continue;
        }
        if (overridesOnly && (!a.hasOverride || a.shortcut.isEmpty())) {
            continue;
        }
        if (!q.isEmpty() && !a.actionName.contains(q, Qt::CaseInsensitive) &&
            !a.actionId.contains(q, Qt::CaseInsensitive) && !a.shortcut.contains(q, Qt::CaseInsensitive)) {
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("appId"), a.appId},
            {QStringLiteral("appName"), a.appName},
            {QStringLiteral("appIcon"), a.appIcon},
            {QStringLiteral("rcFilePath"), a.rcFilePath},
            {QStringLiteral("actionId"), a.actionId},
            {QStringLiteral("actionName"), a.actionName},
            {QStringLiteral("shortcut"), a.shortcut},
            {QStringLiteral("hasOverride"), a.hasOverride && !a.shortcut.isEmpty()},
        });
    }
    return out;
}

QVariantList ShortcutsModule::appScopedShortcutsForApp(const QString& appKey, const QString& query) const {
    const QString q = query.trimmed();
    QVariantList out;
    for (const AppScopedShortcut& s : m_appScopedShortcuts) {
        if (!appKey.isEmpty() && appKey != QLatin1StringView("__all__") &&
            QString::compare(s.targetWindowClass, appKey, Qt::CaseInsensitive) != 0) {
            continue;
        }
        if (!q.isEmpty() && !s.name.contains(q, Qt::CaseInsensitive) && !s.command.contains(q, Qt::CaseInsensitive) &&
            !s.targetAppName.contains(q, Qt::CaseInsensitive) && !s.keySequence.contains(q, Qt::CaseInsensitive)) {
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("id"), s.id},
            {QStringLiteral("name"), s.name},
            {QStringLiteral("command"), s.command},
            {QStringLiteral("iconName"), s.iconName},
            {QStringLiteral("targetDesktopId"), s.targetDesktopId},
            {QStringLiteral("targetAppName"), s.targetAppName},
            {QStringLiteral("targetWindowClass"), s.targetWindowClass},
            {QStringLiteral("keySequence"), s.keySequence},
        });
    }
    return out;
}

bool ShortcutsModule::setKXmlGuiShortcut(const QString& rcFilePath, const QString& actionId,
                                         const QString& keySequence) {
    const QString cleanKey = ShortcutConfigIO::normalizeKeySequence(keySequence);
    QString err;
    if (!LocalShortcutsIO::writeKXmlGuiShortcut(rcFilePath, actionId, cleanKey, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    refreshLocalShortcuts();
    Q_EMIT statusBannerRequested(
        cleanKey.isEmpty()
            ? i18n("Reset local in-app shortcut for \"%1\" (reopen the app to apply).", actionId)
            : i18n("Updated local in-app shortcut for \"%1\" to %2 (reopen the app to apply).", actionId, cleanKey),
        false);
    return true;
}

bool ShortcutsModule::createAppScopedShortcut(const QString& name, const QString& command, const QString& iconName,
                                              const QString& targetDesktopId, const QString& targetAppName,
                                              const QString& keySequence) {
    const QString cleanName = name.trimmed();
    const QString cleanCmd = command.trimmed();
    const QString cleanKey = ShortcutConfigIO::normalizeKeySequence(keySequence);
    const QString winClass = LocalShortcutsIO::deriveWindowClass(targetDesktopId, targetAppName);

    if (cleanName.isEmpty() || cleanCmd.isEmpty() || winClass.isEmpty() || cleanKey.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Enter a name, command, target app, and key combination."), true);
        return false;
    }
    if (!QDir().mkpath(m_runnersDir)) {
        Q_EMIT statusBannerRequested(i18n("Could not create folder %1.", m_runnersDir), true);
        return false;
    }

    const QString id = QUuid::createUuid().toString(QUuid::Id128).left(8);
    const QString runnerDesktopId =
        QStringLiteral("net.local.plasmaqol-scoped-%1-%2.desktop").arg(sanitizeCommandSlug(cleanName), id);
    const QString runnerPath = QDir(m_runnersDir).filePath(runnerDesktopId);
    const QString cleanIcon = iconName.trimmed().isEmpty() ? QStringLiteral("utilities-terminal") : iconName.trimmed();

    KConfig desktopCfg(runnerPath, KConfig::SimpleConfig);
    KConfigGroup grp = desktopCfg.group(QStringLiteral("Desktop Entry"));
    grp.writeEntry(QStringLiteral("Type"), QStringLiteral("Application"));
    grp.writeEntry(QStringLiteral("Name"), cleanName);
    grp.writeEntry(QStringLiteral("Exec"), commandToExec(cleanCmd));
    grp.writeEntry(QStringLiteral("Icon"), cleanIcon);
    grp.writeEntry(QStringLiteral("X-KDE-GlobalAccel-CommandShortcut"), true); // no NoDisplay: KDE would skip it
    if (!desktopCfg.sync()) {
        Q_EMIT statusBannerRequested(i18n("Could not write %1.", runnerPath), true);
        return false;
    }

    if (m_useDbus) {
        // Register the runner .desktop in kglobalaccel with NO global key so KWin's callDBus can invoke _launch
        ShortcutAction runnerAct;
        runnerAct.componentId = runnerDesktopId;
        runnerAct.componentName = cleanName;
        runnerAct.actionId = QStringLiteral("_launch");
        runnerAct.actionName = cleanName;
        runnerAct.isServiceShortcut = true;
        applyViaDbus(runnerAct, {}, true, nullptr);
    }

    AppScopedShortcut rule;
    rule.id = id;
    rule.name = cleanName;
    rule.command = cleanCmd;
    rule.iconName = cleanIcon;
    rule.targetDesktopId = targetDesktopId.trimmed();
    rule.targetAppName = targetAppName.trimmed().isEmpty() ? winClass : targetAppName.trimmed();
    rule.targetWindowClass = winClass;
    const QString targetPath = serviceDesktopPath(rule.targetDesktopId);
    if (!targetPath.isEmpty()) {
        const KConfig targetCfg(targetPath, KConfig::SimpleConfig);
        rule.targetWmClass =
            targetCfg.group(QStringLiteral("Desktop Entry")).readEntry(QStringLiteral("StartupWMClass"), QString());
    }
    rule.keySequence = cleanKey;
    rule.runnerDesktopId = runnerDesktopId;

    m_appScopedShortcuts.push_back(std::move(rule));

    QString err;
    if (!LocalShortcutsIO::saveAppScopedShortcuts(m_appShortcutsJsonPath, m_appScopedShortcuts, &err) ||
        !LocalShortcutsIO::installAppScopedKWinScript(m_kwinScriptsDir, m_kwinRcPath, m_appScopedShortcuts, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reloadAppScopedKWinScript();
    refreshLocalShortcuts();
    Q_EMIT statusBannerRequested(i18n("Created app-specific shortcut \"%1\" (%2) active only inside %3.", cleanName,
                                      cleanKey, targetAppName.trimmed().isEmpty() ? winClass : targetAppName.trimmed()),
                                 false);
    return true;
}

bool ShortcutsModule::updateAppScopedShortcutKey(const QString& shortcutId, const QString& newKeySequence) {
    const QString cleanKey = ShortcutConfigIO::normalizeKeySequence(newKeySequence);
    if (cleanKey.isEmpty()) {
        return false;
    }
    bool found = false;
    for (AppScopedShortcut& s : m_appScopedShortcuts) {
        if (s.id == shortcutId) {
            s.keySequence = cleanKey;
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }
    QString err;
    if (!LocalShortcutsIO::saveAppScopedShortcuts(m_appShortcutsJsonPath, m_appScopedShortcuts, &err) ||
        !LocalShortcutsIO::installAppScopedKWinScript(m_kwinScriptsDir, m_kwinRcPath, m_appScopedShortcuts, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    reloadAppScopedKWinScript();
    refreshLocalShortcuts();
    Q_EMIT statusBannerRequested(i18n("Updated app-specific shortcut to %1.", cleanKey), false);
    return true;
}

bool ShortcutsModule::deleteAppScopedShortcut(const QString& shortcutId) {
    QString runnerId;
    QString removedName;
    const qsizetype removed = m_appScopedShortcuts.removeIf([&](const AppScopedShortcut& s) {
        if (s.id == shortcutId) {
            runnerId = s.runnerDesktopId;
            removedName = s.name;
            return true;
        }
        return false;
    });
    if (removed == 0) {
        return false;
    }

    if (!runnerId.isEmpty() && !runnerId.contains(QLatin1Char('/')) && !runnerId.contains(QLatin1StringView(".."))) {
        if (m_useDbus) {
            QDBusConnection bus = QDBusConnection::sessionBus();
            if (bus.isConnected()) {
                QDBusMessage msg = QDBusMessage::createMethodCall(
                    QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                    QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("unregister"));
                msg << runnerId << QStringLiteral("_launch");
                bus.call(msg, QDBus::Block, 2000);
            }
        }
        const QString runnerPath = QDir(m_runnersDir).filePath(runnerId);
        if (QFileInfo::exists(runnerPath) && isCommandDesktopFile(runnerPath)) {
            QFile::remove(runnerPath);
        }
    }

    QString err;
    if (!LocalShortcutsIO::saveAppScopedShortcuts(m_appShortcutsJsonPath, m_appScopedShortcuts, &err) ||
        !LocalShortcutsIO::installAppScopedKWinScript(m_kwinScriptsDir, m_kwinRcPath, m_appScopedShortcuts, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reloadAppScopedKWinScript();
    refreshLocalShortcuts();
    Q_EMIT statusBannerRequested(i18n("Removed app-specific shortcut \"%1\".", removedName), false);
    return true;
}

bool ShortcutsModule::isPlainEditingKey(const QString& keySequence) const {
    return LocalShortcutsIO::isPlainEditingKey(keySequence);
}

QVariantList ShortcutsModule::kwinActionsMatching(const QStringList& actionPatterns) const {
    QVariantList out;
    for (const QString& pat : actionPatterns) {
        const bool isPrefix = pat.endsWith(QLatin1Char('*'));
        const QString prefix = isPrefix ? pat.left(pat.size() - 1) : pat;
        for (const ShortcutAction& act : m_allActions) {
            if (act.componentId != QLatin1StringView("kwin")) {
                continue;
            }
            const bool matched = isPrefix ? act.actionId.startsWith(prefix) : (act.actionId == pat);
            if (!matched) {
                continue;
            }
            out.append(QVariantMap{
                {QStringLiteral("componentId"), act.componentId},
                {QStringLiteral("actionId"), act.actionId},
                {QStringLiteral("actionName"), act.actionName},
                {QStringLiteral("activeKeys"), act.activeKeys},
                {QStringLiteral("defaultKeys"), act.defaultKeys},
                {QStringLiteral("displayKeys"),
                 act.activeKeys.isEmpty() ? i18n("Unassigned") : act.activeKeys.join(QStringLiteral(", "))},
            });
        }
    }
    return out;
}

QVariantMap ShortcutsModule::exportShortcutsToFile(const QString& filePathOrUrl, bool customizedOnly) const {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    const QByteArray payload = ShortcutConfigIO::exportToJson(m_allActions, customizedOnly);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not write export file: %1", f.errorString())}};
    }

    const int exportedCount = customizedOnly ? m_customCount : totalCount();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("count"), exportedCount},
        {QStringLiteral("path"), path},
    };
}

QVariantMap ShortcutsModule::importShortcutsFromFile(const QString& filePathOrUrl) {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No import file selected.")}};
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read file: %1", f.errorString())}};
    }

    const ShortcutImportResult parsed = ShortcutConfigIO::parseImportJson(f.readAll());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    int applied = 0;
    int skipped = 0;
    m_batchSuppressRefresh = true;
    for (const ShortcutImportEntry& entry : parsed.entries) {
        const ShortcutAction* existing = findAction(entry.componentId, entry.actionId);
        if (existing == nullptr) {
            ++skipped;
            continue;
        }
        if (existing->activeKeys == entry.activeKeys) {
            continue;
        }
        if (setShortcut(entry.componentId, entry.actionId, entry.activeKeys)) {
            ++applied;
        }
    }
    m_batchSuppressRefresh = false;

    refresh();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("applied"), applied},
        {QStringLiteral("skipped"), skipped},
    };
}

} // namespace PlasmaQoL
