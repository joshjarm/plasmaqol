// SPDX-License-Identifier: GPL-3.0-or-later

#include "SuiteBundleManager.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QHostInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUrl>

#include <KLocalizedString>

#include "DesktopGridModule.h"
#include "RemoteDesktopModule.h"
#include "SharesModule.h"
#include "ShortcutsModule.h"
#include "StartMenuModule.h"
#include "TerminalKeysModule.h"
#include "TitleBarsModule.h"
#include "WidgetsModule.h"

namespace PlasmaQoL {

namespace {

bool readJsonObjectFile(const QString& path, QJsonObject& objOut) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return false;
    }
    objOut = doc.object();
    return true;
}

bool writeJsonObjectFile(const QString& path, const QJsonObject& obj) {
    QFile f(path);
    const QByteArray bytes = QJsonDocument(obj).toJson(QJsonDocument::Indented);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
}

int countEntries(const QJsonObject& modObj, const QStringList& sections) {
    qsizetype count = 0;
    for (const QString& section : sections) {
        count += modObj.value(section).toArray().size();
    }
    return static_cast<int>(count);
}

int countModuleItems(const QString& moduleId, const QJsonObject& modObj) {
    if (moduleId == QLatin1StringView("remotedesktop")) {
        return 1; // One setting: what viewers see
    }
    static const QHash<QString, QStringList> kSections = {
        {QStringLiteral("shares"), {QStringLiteral("shares")}},
        {QStringLiteral("desktopgrid"),
         {QStringLiteral("profiles"), QStringLiteral("customSnapLayouts"), QStringLiteral("appliedSnapLayouts"),
          QStringLiteral("resizePresets")}},
        {QStringLiteral("shortcuts"),
         {QStringLiteral("shortcuts"), QStringLiteral("customCommands"), QStringLiteral("appSpecificShortcuts"),
          QStringLiteral("inAppShortcuts")}},
        {QStringLiteral("startmenu"),
         {QStringLiteral("overrides"), QStringLiteral("favorites"), QStringLiteral("customCategories"),
          QStringLiteral("renamedCategories")}},
        {QStringLiteral("titlebars"), {QStringLiteral("rules")}},
        {QStringLiteral("terminalkeys"), {QStringLiteral("profiles")}},
        {QStringLiteral("widgets"), {QStringLiteral("widgets")}},
    };
    return countEntries(modObj, kSections.value(moduleId));
}

QString moduleDisplayName(const QString& moduleId) {
    if (moduleId == QLatin1StringView("shares")) {
        return i18n("Network Shares");
    }
    if (moduleId == QLatin1StringView("desktopgrid")) {
        return i18n("Desktop Overview & Tiling");
    }
    if (moduleId == QLatin1StringView("shortcuts")) {
        return i18n("Shortcuts Hub");
    }
    if (moduleId == QLatin1StringView("startmenu")) {
        return i18n("Start Menu Organizer");
    }
    if (moduleId == QLatin1StringView("titlebars")) {
        return i18n("Title Bars & Decorations");
    }
    if (moduleId == QLatin1StringView("terminalkeys")) {
        return i18n("Terminal & Keys");
    }
    if (moduleId == QLatin1StringView("widgets")) {
        return i18n("Companion Plasma Widgets");
    }
    if (moduleId == QLatin1StringView("remotedesktop")) {
        return i18n("Remote Desktop");
    }
    return moduleId;
}

} // namespace

SuiteBundleManager::SuiteBundleManager(SuiteModules modules, QObject* parent) : QObject(parent), m_modules(modules) {}

QString SuiteBundleManager::normalizeLocalPath(const QString& filePathOrUrl) {
    QString trimmed = filePathOrUrl.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    const QUrl url(trimmed);
    if (url.isLocalFile()) {
        return url.toLocalFile();
    }
    return trimmed;
}

QVariantMap SuiteBundleManager::exportBundleToFile(const QString& filePathOrUrl,
                                                   const QStringList& includedModules) const {
    const QString destPath = normalizeLocalPath(filePathOrUrl);
    if (destPath.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not create temporary workspace.")}};
    }

    const auto shouldInclude = [&includedModules](const QString& id) {
        return includedModules.isEmpty() || includedModules.contains(id);
    };

    QJsonObject modulesObj;
    int exportedModuleCount = 0;

    auto captureSnapshot = [&](const QString& id, const QJsonObject& obj) {
        modulesObj.insert(id, obj);
        ++exportedModuleCount;
    };
    auto captureModule = [&](const QString& id, const QVariantMap& res, const QString& tmpFile) {
        if (!res.value(QStringLiteral("ok")).toBool()) {
            return;
        }
        QJsonObject obj;
        if (readJsonObjectFile(tmpFile, obj)) {
            captureSnapshot(id, obj);
        }
    };

    if (shouldInclude(QStringLiteral("shares")) && m_modules.shares != nullptr) {
        const QString p = tempDir.filePath(QStringLiteral("shares.json"));
        captureModule(QStringLiteral("shares"), m_modules.shares->exportManagedSharesToFile(p), p);
    }
    if (shouldInclude(QStringLiteral("desktopgrid")) && m_modules.desktopGrid != nullptr) {
        captureSnapshot(QStringLiteral("desktopgrid"), m_modules.desktopGrid->snapshot());
    }
    if (shouldInclude(QStringLiteral("shortcuts")) && m_modules.shortcuts != nullptr) {
        captureSnapshot(QStringLiteral("shortcuts"), m_modules.shortcuts->snapshot());
    }
    if (shouldInclude(QStringLiteral("startmenu")) && m_modules.startMenu != nullptr) {
        captureSnapshot(QStringLiteral("startmenu"), m_modules.startMenu->snapshot());
    }
    if (shouldInclude(QStringLiteral("titlebars")) && m_modules.titleBars != nullptr) {
        const QString p = tempDir.filePath(QStringLiteral("titlebars.json"));
        captureModule(QStringLiteral("titlebars"), m_modules.titleBars->exportToFile(p), p);
    }
    if (shouldInclude(QStringLiteral("terminalkeys")) && m_modules.terminalKeys != nullptr) {
        const QString p = tempDir.filePath(QStringLiteral("terminalkeys.json"));
        captureModule(QStringLiteral("terminalkeys"), m_modules.terminalKeys->exportToFile(p), p);
    }
    if (shouldInclude(QStringLiteral("widgets")) && m_modules.widgets != nullptr) {
        const QString p = tempDir.filePath(QStringLiteral("widgets.json"));
        captureModule(QStringLiteral("widgets"), m_modules.widgets->exportToFile(p), p);
    }
    if (shouldInclude(QStringLiteral("remotedesktop")) && m_modules.remoteDesktop != nullptr) {
        captureSnapshot(QStringLiteral("remotedesktop"), m_modules.remoteDesktop->snapshot());
    }

    const QJsonObject bundle{
        {QStringLiteral("format"), QString::fromLatin1(kFormatId)},
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("exportedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("hostname"), QHostInfo::localHostName()},
        {QStringLiteral("modules"), modulesObj},
    };

    if (!writeJsonObjectFile(destPath, bundle)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not write snapshot file: %1", destPath)}};
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), destPath},
        {QStringLiteral("moduleCount"), exportedModuleCount},
    };
}

QVariantMap SuiteBundleManager::previewBundleFile(const QString& filePathOrUrl) const {
    const QString srcPath = normalizeLocalPath(filePathOrUrl);
    if (srcPath.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No snapshot file selected.")}};
    }

    QJsonObject root;
    if (!readJsonObjectFile(srcPath, root)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read or parse snapshot file: %1", srcPath)}};
    }

    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId) ||
        root.value(QStringLiteral("schemaVersion")).toInt(0) != kSchemaVersion ||
        !root.value(QStringLiteral("modules")).isObject()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("File is not a valid PlasmaQoL suite snapshot bundle.")}};
    }

    const QJsonObject modulesObj = root.value(QStringLiteral("modules")).toObject();
    static const QStringList kOrderedIds = {
        QStringLiteral("shares"),    QStringLiteral("desktopgrid"),   QStringLiteral("shortcuts"),
        QStringLiteral("startmenu"), QStringLiteral("titlebars"),     QStringLiteral("terminalkeys"),
        QStringLiteral("widgets"),   QStringLiteral("remotedesktop"),
    };

    QVariantList moduleList;
    for (const QString& id : kOrderedIds) {
        if (!modulesObj.contains(id) || !modulesObj.value(id).isObject()) {
            continue;
        }
        const QJsonObject modObj = modulesObj.value(id).toObject();
        const int count = countModuleItems(id, modObj);
        moduleList.append(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("name"), moduleDisplayName(id)},
            {QStringLiteral("itemCount"), count},
            {QStringLiteral("commandCount"),
             countEntries(modObj, {QStringLiteral("customCommands"), QStringLiteral("appSpecificShortcuts")})},
            {QStringLiteral("requiresPrivilege"), id == QLatin1StringView("shares")},
            {QStringLiteral("selected"), id != QLatin1StringView("shares")},
        });
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), srcPath},
        {QStringLiteral("exportedAtUtc"), root.value(QStringLiteral("exportedAtUtc")).toString()},
        {QStringLiteral("hostname"), root.value(QStringLiteral("hostname")).toString()},
        {QStringLiteral("modules"), moduleList},
    };
}

QVariantMap SuiteBundleManager::importBundleFromFile(const QString& filePathOrUrl, const QStringList& selectedModules) {
    const QString srcPath = normalizeLocalPath(filePathOrUrl);
    if (srcPath.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No snapshot file selected.")}};
    }

    QJsonObject root;
    if (!readJsonObjectFile(srcPath, root)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read or parse snapshot file: %1", srcPath)}};
    }

    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId) ||
        root.value(QStringLiteral("schemaVersion")).toInt(0) != kSchemaVersion ||
        !root.value(QStringLiteral("modules")).isObject()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("File is not a valid PlasmaQoL suite snapshot bundle.")}};
    }

    QTemporaryDir tempDir;
    if (!tempDir.isValid()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not create temporary workspace.")}};
    }

    const QJsonObject modulesObj = root.value(QStringLiteral("modules")).toObject();
    const auto shouldImport = [&selectedModules, &modulesObj](const QString& id) {
        return modulesObj.value(id).isObject() && (selectedModules.isEmpty() || selectedModules.contains(id));
    };

    int restoredModules = 0;
    int skipped = 0;
    int commands = 0;
    QStringList errors;
    QStringList restoredNames;

    auto recordResult = [&](const QString& id, const QVariantMap& res) {
        skipped += res.value(QStringLiteral("skipped")).toInt();
        commands += res.value(QStringLiteral("commands")).toInt();
        if (res.value(QStringLiteral("ok")).toBool()) {
            ++restoredModules;
            restoredNames.append(moduleDisplayName(id));
        } else {
            errors.append(i18n("%1: %2", moduleDisplayName(id), res.value(QStringLiteral("error")).toString()));
        }
    };
    auto restoreModule = [&](const QString& id, auto* module) {
        if (module != nullptr && shouldImport(id)) {
            recordResult(id, module->restoreSnapshot(modulesObj.value(id).toObject()));
        }
    };
    auto runModuleImport = [&](const QString& id, const auto& importFn) {
        if (!shouldImport(id)) {
            return;
        }
        const QString tmpPath = tempDir.filePath(id + QStringLiteral(".json"));
        if (!writeJsonObjectFile(tmpPath, modulesObj.value(id).toObject())) {
            errors.append(i18n("%1: failed to stage import data", moduleDisplayName(id)));
            return;
        }
        recordResult(id, importFn(tmpPath));
    };

    restoreModule(QStringLiteral("desktopgrid"), m_modules.desktopGrid);
    restoreModule(QStringLiteral("shortcuts"), m_modules.shortcuts);
    restoreModule(QStringLiteral("startmenu"), m_modules.startMenu);
    restoreModule(QStringLiteral("remotedesktop"), m_modules.remoteDesktop);
    if (m_modules.titleBars != nullptr) {
        runModuleImport(QStringLiteral("titlebars"),
                        [this](const QString& p) { return m_modules.titleBars->importFromFile(p); });
    }
    if (m_modules.terminalKeys != nullptr) {
        runModuleImport(QStringLiteral("terminalkeys"),
                        [this](const QString& p) { return m_modules.terminalKeys->importFromFile(p); });
    }
    if (m_modules.widgets != nullptr) {
        runModuleImport(QStringLiteral("widgets"),
                        [this](const QString& p) { return m_modules.widgets->importFromFile(p); });
    }

    const int sharesInBundle =
        modulesObj.value(QStringLiteral("shares")).isObject()
            ? countModuleItems(QStringLiteral("shares"), modulesObj.value(QStringLiteral("shares")).toObject())
            : 0;

    const bool ok = errors.isEmpty();
    if (ok && restoredModules > 0) {
        Q_EMIT statusBannerRequested(i18np("Restored 1 module from snapshot (%2).",
                                           "Restored %1 modules from snapshot (%2).", restoredModules,
                                           restoredNames.join(QStringLiteral(", "))),
                                     false);
    } else if (!errors.isEmpty()) {
        Q_EMIT statusBannerRequested(errors.join(QStringLiteral(" · ")), true);
    }

    return {
        {QStringLiteral("ok"), ok},
        {QStringLiteral("restoredModules"), restoredModules},
        {QStringLiteral("restoredNames"), restoredNames},
        {QStringLiteral("sharesInBundle"), sharesInBundle},
        {QStringLiteral("skipped"), skipped},
        {QStringLiteral("commands"), commands},
        {QStringLiteral("errors"), errors},
    };
}

} // namespace PlasmaQoL
