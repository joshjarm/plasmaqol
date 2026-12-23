// SPDX-License-Identifier: GPL-3.0-or-later

#include "LocalShortcutsIO.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QXmlStreamReader>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

QString humanizeActionId(const QString& actionId) {
    QString out = actionId;
    out.replace(QLatin1Char('_'), QLatin1Char(' '));
    out.replace(QLatin1Char('-'), QLatin1Char(' '));
    const QStringList parts = out.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QStringList titled;
    titled.reserve(parts.size());
    for (QString p : parts) {
        if (!p.isEmpty()) {
            p[0] = p[0].toUpper();
        }
        titled.append(p);
    }
    return titled.isEmpty() ? actionId : titled.join(QLatin1Char(' '));
}

QString friendlyKdeAppName(const QString& appId) {
    if (appId == QLatin1StringView("dolphin")) {
        return QStringLiteral("Dolphin");
    }
    if (appId == QLatin1StringView("konsole")) {
        return QStringLiteral("Konsole");
    }
    if (appId == QLatin1StringView("kate")) {
        return QStringLiteral("Kate");
    }
    if (appId == QLatin1StringView("kwrite")) {
        return QStringLiteral("KWrite");
    }
    if (appId == QLatin1StringView("gwenview")) {
        return QStringLiteral("Gwenview");
    }
    if (appId == QLatin1StringView("okular")) {
        return QStringLiteral("Okular");
    }
    if (appId == QLatin1StringView("krdc")) {
        return QStringLiteral("KRDC");
    }
    if (appId == QLatin1StringView("ark")) {
        return QStringLiteral("Ark");
    }
    QString name = appId;
    if (!name.isEmpty()) {
        name[0] = name[0].toUpper();
    }
    return name;
}

QString iconForKdeApp(const QString& appId) {
    if (appId == QLatin1StringView("dolphin")) {
        return QStringLiteral("system-file-manager");
    }
    if (appId == QLatin1StringView("konsole")) {
        return QStringLiteral("utilities-terminal");
    }
    if (appId == QLatin1StringView("kate")) {
        return QStringLiteral("kate");
    }
    if (appId == QLatin1StringView("kwrite")) {
        return QStringLiteral("kwrite");
    }
    if (appId == QLatin1StringView("gwenview")) {
        return QStringLiteral("gwenview");
    }
    if (appId == QLatin1StringView("okular")) {
        return QStringLiteral("okular");
    }
    if (appId == QLatin1StringView("krdc")) {
        return QStringLiteral("krdc");
    }
    return QStringLiteral("application-x-executable");
}

} // namespace

QString LocalShortcutsIO::defaultKXmlGuiDir() {
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(data).filePath(QStringLiteral("kxmlgui5"));
}

QString LocalShortcutsIO::defaultAppShortcutsJsonPath() {
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return QDir(cfg).filePath(QStringLiteral("plasmaqol/app-shortcuts.json"));
}

QString LocalShortcutsIO::defaultKWinScriptsDir() {
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(data).filePath(QStringLiteral("kwin/scripts"));
}

QVector<KXmlGuiShortcutAction> LocalShortcutsIO::scanKXmlGuiShortcuts(const QString& kxmlguiDir) {
    QVector<KXmlGuiShortcutAction> out;
    if (kxmlguiDir.isEmpty()) {
        return out;
    }
    const QDir root(kxmlguiDir);
    if (!root.exists()) {
        return out;
    }

    const QStringList appDirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString& appId : appDirs) {
        const QDir appDir(root.filePath(appId));
        const QStringList rcFiles =
            appDir.entryList({QStringLiteral("*.rc")}, QDir::Files | QDir::Readable, QDir::Name);
        QSet<QString> seenActions;

        for (const QString& rcName : rcFiles) {
            const QString rcPath = appDir.filePath(rcName);
            QFile f(rcPath);
            if (!f.open(QIODevice::ReadOnly)) {
                continue;
            }

            QStringList discoveredIds;
            QHash<QString, QString> overrides;
            bool inActionProps = false;

            QXmlStreamReader xml(&f);
            while (!xml.atEnd()) {
                const auto tok = xml.readNext();
                if (tok == QXmlStreamReader::StartElement) {
                    if (xml.name() == QLatin1StringView("ActionProperties")) {
                        inActionProps = true;
                    } else if (xml.name() == QLatin1StringView("Action")) {
                        const QString actName = xml.attributes().value(QStringLiteral("name")).toString().trimmed();
                        if (actName.isEmpty() || actName.startsWith(QLatin1StringView("options_"))) {
                            continue;
                        }
                        if (!discoveredIds.contains(actName)) {
                            discoveredIds.append(actName);
                        }
                        if (inActionProps && xml.attributes().hasAttribute(QStringLiteral("shortcut"))) {
                            const QString sc = xml.attributes().value(QStringLiteral("shortcut")).toString().trimmed();
                            overrides.insert(actName, sc);
                        }
                    }
                } else if (tok == QXmlStreamReader::EndElement && xml.name() == QLatin1StringView("ActionProperties")) {
                    inActionProps = false;
                }
            }

            const QString friendlyApp = friendlyKdeAppName(appId);
            const QString appIcon = iconForKdeApp(appId);

            for (const QString& actId : discoveredIds) {
                if (seenActions.contains(actId)) {
                    continue;
                }
                seenActions.insert(actId);
                const bool hasOv = overrides.contains(actId);
                out.push_back(KXmlGuiShortcutAction{
                    .appId = appId,
                    .appName = friendlyApp,
                    .appIcon = appIcon,
                    .rcFilePath = rcPath,
                    .actionId = actId,
                    .actionName = humanizeActionId(actId),
                    .shortcut = hasOv ? overrides.value(actId) : QString(),
                    .hasOverride = hasOv,
                });
            }
        }
    }

    std::ranges::sort(out, [](const KXmlGuiShortcutAction& a, const KXmlGuiShortcutAction& b) {
        const int cmpApp = QString::compare(a.appName, b.appName, Qt::CaseInsensitive);
        if (cmpApp != 0) {
            return cmpApp < 0;
        }
        if (a.hasOverride != b.hasOverride) {
            return a.hasOverride;
        }
        return QString::compare(a.actionName, b.actionName, Qt::CaseInsensitive) < 0;
    });

    return out;
}

bool LocalShortcutsIO::writeKXmlGuiShortcut(const QString& rcFilePath, const QString& actionId,
                                            const QString& newShortcut, QString* errorOut) {
    if (rcFilePath.isEmpty() || actionId.trimmed().isEmpty() || !QFileInfo::exists(rcFilePath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Local KDE UI config file %1 was not found.", rcFilePath);
        }
        return false;
    }

    QFile in(rcFilePath);
    if (!in.open(QIODevice::ReadOnly)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not read %1: %2", rcFilePath, in.errorString());
        }
        return false;
    }
    QString content = QString::fromUtf8(in.readAll());
    in.close();

    const QString escapedId = actionId.trimmed().toHtmlEscaped();
    const QString escapedShortcut = newShortcut.trimmed().toHtmlEscaped();
    const QString actionTag =
        escapedShortcut.isEmpty()
            ? QString()
            : QStringLiteral("  <Action name=\"%1\" shortcut=\"%2\"/>").arg(escapedId, escapedShortcut);

    // Ensure an expanded <ActionProperties scheme="Default">...</ActionProperties> block exists
    static const QRegularExpression kSelfClosingProps(QStringLiteral(R"(<ActionProperties([^>]*)\s*/>)"));
    const QRegularExpressionMatch selfCloseMatch = kSelfClosingProps.match(content);
    if (selfCloseMatch.hasMatch()) {
        const QString attrs = selfCloseMatch.captured(1);
        content.replace(selfCloseMatch.capturedStart(), selfCloseMatch.capturedLength(),
                        QStringLiteral("<ActionProperties%1>\n </ActionProperties>").arg(attrs));
    }

    qsizetype propsStart = content.indexOf(QStringLiteral("<ActionProperties"));
    qsizetype propsEnd = content.indexOf(QStringLiteral("</ActionProperties>"));

    if (propsStart < 0 || propsEnd < 0 || propsEnd <= propsStart) {
        const qsizetype guiEnd = content.lastIndexOf(QStringLiteral("</gui>"));
        const QString block =
            actionTag.isEmpty()
                ? QStringLiteral(" <ActionProperties scheme=\"Default\"/>\n")
                : QStringLiteral(" <ActionProperties scheme=\"Default\">\n%1\n </ActionProperties>\n").arg(actionTag);
        if (guiEnd >= 0) {
            content.insert(guiEnd, block);
        } else {
            content.append(block);
        }
    } else {
        const qsizetype openEnd = content.indexOf(QLatin1Char('>'), propsStart);
        QString inner = content.mid(openEnd + 1, propsEnd - (openEnd + 1));

        // Update or remove an existing <Action name="actionId" .../> inside ActionProperties
        const QRegularExpression actRx(
            QStringLiteral(R"([ \t]*<Action\b[^>]*\bname="%1"[^>]*/>\s*)").arg(QRegularExpression::escape(escapedId)));
        const QRegularExpressionMatch existingMatch = actRx.match(inner);
        if (existingMatch.hasMatch()) {
            QString existingTag = existingMatch.captured(0);
            if (escapedShortcut.isEmpty()) {
                // Remove only the shortcut attribute if other attributes like priority="0" exist
                static const QRegularExpression kShortcutAttr(QStringLiteral(R"(\s+shortcut="[^"]*")"));
                if (existingTag.contains(QStringLiteral("priority="))) {
                    existingTag.remove(kShortcutAttr);
                    inner.replace(existingMatch.capturedStart(), existingMatch.capturedLength(), existingTag);
                } else {
                    inner.remove(existingMatch.capturedStart(), existingMatch.capturedLength());
                }
            } else {
                static const QRegularExpression kShortcutAttr(QStringLiteral(R"(shortcut="[^"]*")"));
                if (existingTag.contains(kShortcutAttr)) {
                    existingTag.replace(kShortcutAttr, QStringLiteral("shortcut=\"%1\"").arg(escapedShortcut));
                } else {
                    existingTag.replace(QStringLiteral("/>"),
                                        QStringLiteral(" shortcut=\"%1\"/>").arg(escapedShortcut));
                }
                inner.replace(existingMatch.capturedStart(), existingMatch.capturedLength(), existingTag);
            }
        } else if (!actionTag.isEmpty()) {
            if (!inner.endsWith(QLatin1Char('\n'))) {
                inner.append(QLatin1Char('\n'));
            }
            inner.append(actionTag + QLatin1Char('\n'));
        }

        content.replace(openEnd + 1, propsEnd - (openEnd + 1), inner);
    }

    QSaveFile out(rcFilePath);
    if (!out.open(QIODevice::WriteOnly)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write %1: %2", rcFilePath, out.errorString());
        }
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (out.write(bytes) != bytes.size() || !out.commit()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Incomplete write to %1.", rcFilePath);
        }
        return false;
    }
    return true;
}

bool LocalShortcutsIO::createKXmlGuiFile(const QString& rcFilePath, const QString& appId, QString* errorOut) {
    if (QFileInfo::exists(rcFilePath)) {
        return true;
    }
    // Version 0 is older than any file an app ships, so KDE keeps the app's menus and takes only the shortcuts.
    const QByteArray bytes = QStringLiteral("<!DOCTYPE gui>\n"
                                            "<gui name=\"%1\" version=\"0\">\n"
                                            " <ActionProperties scheme=\"Default\"/>\n"
                                            "</gui>\n")
                                 .arg(appId.toHtmlEscaped())
                                 .toUtf8();
    QSaveFile out(rcFilePath);
    if (!QDir().mkpath(QFileInfo(rcFilePath).absolutePath()) || !out.open(QIODevice::WriteOnly) ||
        out.write(bytes) != bytes.size() || !out.commit()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write %1: %2", rcFilePath, out.errorString());
        }
        return false;
    }
    return true;
}

QJsonArray LocalShortcutsIO::appScopedShortcutsToJson(const QVector<AppScopedShortcut>& shortcuts) {
    QJsonArray arr;
    for (const AppScopedShortcut& s : shortcuts) {
        arr.append(QJsonObject{
            {QStringLiteral("id"), s.id},
            {QStringLiteral("name"), s.name},
            {QStringLiteral("command"), s.command},
            {QStringLiteral("iconName"), s.iconName},
            {QStringLiteral("targetDesktopId"), s.targetDesktopId},
            {QStringLiteral("targetAppName"), s.targetAppName},
            {QStringLiteral("targetWindowClass"), s.targetWindowClass},
            {QStringLiteral("targetWmClass"), s.targetWmClass},
            {QStringLiteral("keySequence"), s.keySequence},
            {QStringLiteral("runnerDesktopId"), s.runnerDesktopId},
        });
    }
    return arr;
}

QVector<AppScopedShortcut> LocalShortcutsIO::appScopedShortcutsFromJson(const QJsonArray& arr) {
    QVector<AppScopedShortcut> out;
    for (const auto& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        AppScopedShortcut s;
        s.id = obj.value(QStringLiteral("id")).toString().trimmed();
        s.name = obj.value(QStringLiteral("name")).toString().trimmed();
        s.command = obj.value(QStringLiteral("command")).toString().trimmed();
        s.iconName = obj.value(QStringLiteral("iconName")).toString(QStringLiteral("utilities-terminal")).trimmed();
        s.targetDesktopId = obj.value(QStringLiteral("targetDesktopId")).toString().trimmed();
        s.targetAppName = obj.value(QStringLiteral("targetAppName")).toString().trimmed();
        s.targetWindowClass = obj.value(QStringLiteral("targetWindowClass")).toString().trimmed().toLower();
        s.targetWmClass = obj.value(QStringLiteral("targetWmClass")).toString().trimmed();
        s.keySequence = obj.value(QStringLiteral("keySequence")).toString().trimmed();
        s.runnerDesktopId = obj.value(QStringLiteral("runnerDesktopId")).toString().trimmed();
        if (!s.id.isEmpty() && !s.name.isEmpty() && !s.targetWindowClass.isEmpty()) {
            out.push_back(std::move(s));
        }
    }
    return out;
}

QVector<AppScopedShortcut> LocalShortcutsIO::loadAppScopedShortcuts(const QString& jsonPath) {
    QFile f(jsonPath);
    if (jsonPath.isEmpty() || !f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    return appScopedShortcutsFromJson(doc.object().value(QStringLiteral("shortcuts")).toArray());
}

bool LocalShortcutsIO::saveAppScopedShortcuts(const QString& jsonPath, const QVector<AppScopedShortcut>& shortcuts,
                                              QString* errorOut) {
    if (jsonPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No app-scoped shortcuts config path configured.");
        }
        return false;
    }
    const QFileInfo fi(jsonPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create config directory %1.", fi.absolutePath());
        }
        return false;
    }

    const QByteArray bytes = QJsonDocument(QJsonObject{
                                               {QStringLiteral("schemaVersion"), 1},
                                               {QStringLiteral("shortcuts"), appScopedShortcutsToJson(shortcuts)},
                                           })
                                 .toJson(QJsonDocument::Indented);
    QFile f(jsonPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(bytes) != bytes.size()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write app-scoped shortcuts: %1", f.errorString());
        }
        return false;
    }
    return true;
}

QString LocalShortcutsIO::deriveWindowClass(const QString& desktopId, const QString& appName) {
    QString base = desktopId.trimmed();
    if (base.endsWith(QLatin1StringView(".desktop"), Qt::CaseInsensitive)) {
        base.chop(8);
    }
    if (base.contains(QLatin1Char('.'))) {
        base = base.section(QLatin1Char('.'), -1);
    }
    if (base.isEmpty()) {
        base = appName.trimmed();
    }
    base = base.toLower();
    base.remove(QRegularExpression(QStringLiteral("[^a-z0-9_-]")));
    return base;
}

QString LocalShortcutsIO::kglobalaccelComponentPath(const QString& desktopId) {
    QString out = desktopId.trimmed();
    static const QRegularExpression kNonAlnum(QStringLiteral("[^A-Za-z0-9_]"));
    out.replace(kNonAlnum, QStringLiteral("_"));
    return out;
}

QString LocalShortcutsIO::generateAppScopedKWinScript(const QVector<AppScopedShortcut>& shortcuts) {
    // Group shortcuts by normalized key sequence so the same hotkey can trigger different commands per app!
    QMap<QString, QJsonArray> byKey;
    for (const AppScopedShortcut& s : shortcuts) {
        if (s.keySequence.isEmpty() || s.runnerDesktopId.isEmpty() || s.targetWindowClass.isEmpty()) {
            continue;
        }
        QString appId = s.targetDesktopId.toLower();
        if (appId.endsWith(QLatin1StringView(".desktop"))) {
            appId.chop(8);
        }
        QStringList names{appId, s.targetWindowClass.toLower(), s.targetWmClass.toLower()};
        names.removeAll(QString());
        names.removeDuplicates();
        byKey[s.keySequence].append(QJsonObject{
            {QStringLiteral("names"), QJsonArray::fromStringList(names)},
            {QStringLiteral("componentPath"), kglobalaccelComponentPath(s.runnerDesktopId)},
        });
    }

    // The action ID follows from the key, so adding or removing one shortcut never renames another.
    QJsonArray groups;
    for (auto it = byKey.cbegin(); it != byKey.cend(); ++it) {
        groups.append(QJsonObject{
            {QStringLiteral("key"), it.key()},
            {QStringLiteral("rules"), it.value()},
        });
    }

    const QString groupsJson = QString::fromUtf8(QJsonDocument(groups).toJson(QJsonDocument::Compact));
    return QStringLiteral(R"JS(// Managed by PlasmaQoL App-Specific Shortcuts. Do not edit manually.
const groups = %1;

// Whole names only: "code" must not also match "codeblocks".
function belongsTo(win, names) {
    return [win.desktopFileName, win.resourceClass, win.resourceName].some(function(id) {
        return names.indexOf(String(id || '').toLowerCase()) >= 0;
    });
}

for (const group of groups) {
    registerShortcut('PlasmaQoL_AppScoped_' + group.key, 'PlasmaQoL App-Scoped (' + group.key + ')', group.key, function() {
        const win = workspace.activeWindow;
        const rule = win ? group.rules.find(function(r) { return belongsTo(win, r.names); }) : null;
        if (rule) {
            callDBus('org.kde.kglobalaccel', '/component/' + rule.componentPath,
                     'org.kde.kglobalaccel.Component', 'invokeShortcut', '_launch');
        }
    });
}
)JS")
        .arg(groupsJson);
}

bool LocalShortcutsIO::installAppScopedKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                                  const QVector<AppScopedShortcut>& shortcuts, QString* errorOut) {
    if (kwinScriptsDir.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No KWin scripts directory configured.");
        }
        return false;
    }

    const QString scriptRoot = QDir(kwinScriptsDir).filePath(QString::fromLatin1(kAppShortcutsScriptPluginId));
    const QString codeDir = QDir(scriptRoot).filePath(QStringLiteral("contents/code"));
    if (!QDir().mkpath(codeDir)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create KWin script directory %1.", codeDir);
        }
        return false;
    }

    const QJsonObject meta{
        {QStringLiteral("KPackageStructure"), QStringLiteral("KWin/Script")},
        {QStringLiteral("X-Plasma-API"), QStringLiteral("javascript")},
        {QStringLiteral("X-Plasma-MainScript"), QStringLiteral("code/main.js")},
        {QStringLiteral("KPlugin"),
         QJsonObject{
             {QStringLiteral("Id"), QString::fromLatin1(kAppShortcutsScriptPluginId)},
             {QStringLiteral("Name"), QStringLiteral("PlasmaQoL App-Specific Shortcuts")},
             {QStringLiteral("Description"),
              QStringLiteral("Runs app-scoped commands only when the target app is focused")},
             {QStringLiteral("Version"), QStringLiteral("1.0")},
         }},
    };

    QFile metaFile(QDir(scriptRoot).filePath(QStringLiteral("metadata.json")));
    if (!metaFile.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
        metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Indented)) < 0) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write KWin script metadata.json.");
        }
        return false;
    }

    const QByteArray jsBytes = generateAppScopedKWinScript(shortcuts).toUtf8();
    QFile jsFile(QDir(codeDir).filePath(QStringLiteral("main.js")));
    if (!jsFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || jsFile.write(jsBytes) != jsBytes.size()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write KWin script main.js.");
        }
        return false;
    }

    if (!kwinRcPath.isEmpty()) {
        KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
        KConfigGroup plugins = cfg.group(QStringLiteral("Plugins"));
        plugins.writeEntry(QString::fromLatin1(kAppShortcutsScriptPluginId) + QStringLiteral("Enabled"),
                           !shortcuts.isEmpty());
        cfg.sync();
    }
    return true;
}

bool LocalShortcutsIO::isPlainEditingKey(const QString& keySequence) {
    const QString s = keySequence.trimmed();
    if (s.isEmpty()) {
        return false;
    }
    if (s.contains(QLatin1StringView("Meta+"), Qt::CaseInsensitive) ||
        s.contains(QLatin1StringView("Alt+"), Qt::CaseInsensitive)) {
        return false;
    }
    // Single key (without F1-F24) or simple Ctrl+<single char> like Ctrl+C, Ctrl+V, Ctrl+B
    static const QRegularExpression kFunctionKey(QStringLiteral("^F([1-9]|1[0-9]|2[0-4])$"),
                                                 QRegularExpression::CaseInsensitiveOption);
    if (kFunctionKey.match(s).hasMatch()) {
        return false;
    }
    static const QRegularExpression kPlainCtrl(QStringLiteral("^Ctrl\\+[A-Za-z0-9]$"),
                                               QRegularExpression::CaseInsensitiveOption);
    return kPlainCtrl.match(s).hasMatch() || !s.contains(QLatin1Char('+'));
}

} // namespace PlasmaQoL
