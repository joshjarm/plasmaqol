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
#include <QKeyCombination>
#include <QKeySequence>
#include <QMap>
#include <QStandardPaths>
#include <QUrl>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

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

bool isPureModifierKey(int key) {
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta ||
           key == Qt::Key_AltGr || key == Qt::Key_Super_L || key == Qt::Key_Super_R || key == Qt::Key_Hyper_L ||
           key == Qt::Key_Hyper_R || key == Qt::Key_unknown;
}

} // namespace

namespace PlasmaQoL {

ShortcutsModule::ShortcutsModule(ModuleRegistry* registry, QString configPath, bool useDbus, QObject* parent)
    : QObject(parent), m_registry(registry), m_configPath(std::move(configPath)), m_useDbus(useDbus), m_model(this) {
    qDBusRegisterMetaType<PlasmaQoLKeySequenceTuple>();
    qDBusRegisterMetaType<QList<PlasmaQoLKeySequenceTuple>>();

    if (m_configPath.isEmpty()) {
        const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
        m_configPath = QDir(cfgDir).filePath(QStringLiteral("kglobalshortcutsrc"));
    }

    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(200);
    connect(&m_reloadTimer, &QTimer::timeout, this, &ShortcutsModule::refresh);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfigFile();
        m_reloadTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchConfigFile();
        m_reloadTimer.start();
    });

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

void ShortcutsModule::refresh() {
    m_allActions = ShortcutConfigIO::parseFile(m_configPath);

    int assigned = 0;
    int custom = 0;
    int conflicts = 0;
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
        compNames.insert(act.componentId, act.componentName);
    }

    m_assignedCount = assigned;
    m_customCount = custom;
    m_conflictCount = conflicts;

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

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("shortcuts"), m_conflictCount > 0 ? m_conflictCount : m_assignedCount);
    }

    applyFilters();
    Q_EMIT countsChanged();
}

void ShortcutsModule::applyFilters() {
    m_model.setFilteredEntries(m_allActions, m_filterMode, m_componentFilter, m_searchQuery);
}

QString ShortcutsModule::formatKeyEvent(int key, int modifiers) const {
    if (isPureModifierKey(key)) {
        return {};
    }
    const auto mods = static_cast<Qt::KeyboardModifiers>(modifiers) &
                      (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const QKeyCombination combo(mods, static_cast<Qt::Key>(key));
    const QKeySequence seq(combo);
    return seq.toString(QKeySequence::PortableText);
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

bool ShortcutsModule::applyViaDbus(const ShortcutAction& act, const QStringList& newKeys, QString* errorOut) const {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not connect to session D-Bus (org.kde.kglobalaccel).");
        }
        return false;
    }

    const QStringList actionTuple = {act.componentId, act.actionId, act.componentName, act.actionName};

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
        if (!applyViaDbus(*act, normalized, &dbusErr)) {
            Q_EMIT statusBannerRequested(i18n("Could not update shortcut via KGlobalAccel: %1", dbusErr), true);
            return false;
        }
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
    if (applied > 0) {
        Q_EMIT statusBannerRequested(i18np("Imported 1 shortcut.", "Imported %1 shortcuts.", applied), false);
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("applied"), applied},
        {QStringLiteral("skipped"), skipped},
    };
}

} // namespace PlasmaQoL
