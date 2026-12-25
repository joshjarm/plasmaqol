// SPDX-License-Identifier: GPL-3.0-or-later

#include "WidgetsCatalog.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <KLocalizedString>

#include "FileUtils.h"

namespace PlasmaQoL {

namespace {

QString buildMetadataJson(const CompanionWidgetSpec& spec) {
    QJsonObject author;
    author.insert(QStringLiteral("Name"), QStringLiteral("Joshua J"));

    QJsonObject plugin;
    plugin.insert(QStringLiteral("Authors"), QJsonArray{author});
    plugin.insert(QStringLiteral("Category"), spec.category);
    plugin.insert(QStringLiteral("Description"), spec.description);
    plugin.insert(QStringLiteral("EnabledByDefault"), true);
    plugin.insert(QStringLiteral("Icon"), spec.iconName);
    plugin.insert(QStringLiteral("Id"), spec.id);
    plugin.insert(QStringLiteral("License"), QStringLiteral("GPL-3.0-or-later"));
    plugin.insert(QStringLiteral("Name"), spec.name);
    plugin.insert(QStringLiteral("Version"), spec.version);
    plugin.insert(QStringLiteral("Website"), QStringLiteral("https://github.com/joshjarm/plasmaqol"));

    QJsonObject root;
    root.insert(QStringLiteral("KPackageStructure"), QStringLiteral("Plasma/Applet"));
    root.insert(QStringLiteral("KPlugin"), plugin);
    root.insert(QStringLiteral("X-Plasma-API-Minimum-Version"), QStringLiteral("6.0"));
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

CompanionWidgetSpec companion(const QString& folder, const QString& name, const QString& description,
                              const QString& iconName, const QString& category) {
    QFile mainQml(QStringLiteral(":/plasmaqol/plasmoids/%1/contents/ui/main.qml").arg(folder));
    const bool opened = mainQml.open(QIODevice::ReadOnly);
    Q_ASSERT(opened);

    CompanionWidgetSpec spec;
    spec.id = QStringLiteral("io.github.joshjarm.plasmaqol.%1.widget").arg(folder);
    spec.name = name;
    spec.description = description;
    spec.iconName = iconName;
    spec.category = category;
    spec.version = QStringLiteral(PLASMAQOL_VERSION);
    spec.metadataJson = buildMetadataJson(spec);
    spec.mainQml = opened ? QString::fromUtf8(mainQml.readAll()) : QString();
    return spec;
}

QVector<CompanionWidgetSpec> builtInSpecs() {
    return {
        companion(QStringLiteral("shares"), i18n("PlasmaQoL Network Shares"),
                  i18n("Panel popup that lists your managed network shares, shows which ones are connected and opens "
                       "them in Dolphin."),
                  QStringLiteral("network-server-symbolic"), QStringLiteral("System Information")),
        companion(QStringLiteral("grid"), i18n("PlasmaQoL Desktop Grid"),
                  i18n("Panel popup for your virtual desktops, the overview and the window layout pages."),
                  QStringLiteral("view-grid-symbolic"), QStringLiteral("Windows and Tasks")),
        companion(QStringLiteral("hub"), i18n("PlasmaQoL Quick Launcher"),
                  i18n("Panel launcher providing instant one-click access to every PlasmaQoL page."),
                  QStringLiteral("plasma-symbolic"), QStringLiteral("Application Launchers")),
    };
}

bool readInstalledMetadata(const QString& metadataPath, InstalledPlasmoidInfo& info) {
    QFile f(metadataPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return false;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject plugin = doc.object().value(QStringLiteral("KPlugin")).toObject();
    info.id = plugin.value(QStringLiteral("Id")).toString().trimmed();
    info.name = plugin.value(QStringLiteral("Name")).toString().trimmed();
    info.description = plugin.value(QStringLiteral("Description")).toString().trimmed();
    info.iconName = plugin.value(QStringLiteral("Icon")).toString(QStringLiteral("plasma-symbolic")).trimmed();
    info.version = plugin.value(QStringLiteral("Version")).toString(QStringLiteral("0.0.0")).trimmed();
    info.category = plugin.value(QStringLiteral("Category")).toString(QStringLiteral("Utilities")).trimmed();
    return !info.id.isEmpty();
}

} // namespace

bool WidgetsCatalog::isValidPluginId(const QString& pluginId) {
    // Without a letter in front, "." would be the folder of all widgets.
    if (pluginId.isEmpty() || !pluginId.front().isLetterOrNumber() || pluginId.contains(QLatin1StringView(".."))) {
        return false;
    }
    return std::ranges::all_of(pluginId, [](const QChar ch) {
        return ch.isLetterOrNumber() || ch == QLatin1Char('.') || ch == QLatin1Char('-') || ch == QLatin1Char('_');
    });
}

QVector<CompanionWidgetSpec> WidgetsCatalog::loadCompanionCatalog(const QString& userPlasmoidsDir) {
    QVector<CompanionWidgetSpec> catalog = builtInSpecs();
    if (userPlasmoidsDir.isEmpty()) {
        return catalog;
    }

    const QDir root(userPlasmoidsDir);
    for (CompanionWidgetSpec& spec : catalog) {
        const QString pkgDir = root.filePath(spec.id);
        const QString metaPath = QDir(pkgDir).filePath(QStringLiteral("metadata.json"));
        const QString qmlPath = QDir(pkgDir).filePath(QStringLiteral("contents/ui/main.qml"));
        if (QFileInfo::exists(metaPath) && QFileInfo::exists(qmlPath)) {
            InstalledPlasmoidInfo info;
            if (readInstalledMetadata(metaPath, info)) {
                spec.installed = true;
                spec.updateAvailable = (info.version != spec.version);
            }
        }
    }

    return catalog;
}

QVector<InstalledPlasmoidInfo> WidgetsCatalog::scanInstalledPlasmoids(const QString& userPlasmoidsDir) {
    QVector<InstalledPlasmoidInfo> out;
    if (userPlasmoidsDir.isEmpty()) {
        return out;
    }
    const QDir root(userPlasmoidsDir);
    if (!root.exists()) {
        return out;
    }

    QSet<QString> companionIds;
    for (const CompanionWidgetSpec& spec : builtInSpecs()) {
        companionIds.insert(spec.id);
    }

    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& sub : dirs) {
        const QString pkgDir = root.filePath(sub);
        const QString metaPath = QDir(pkgDir).filePath(QStringLiteral("metadata.json"));
        if (!QFileInfo::exists(metaPath)) {
            continue;
        }
        InstalledPlasmoidInfo info;
        if (readInstalledMetadata(metaPath, info)) {
            info.path = pkgDir;
            info.isCompanion = companionIds.contains(info.id);
            if (info.name.isEmpty()) {
                info.name = info.id;
            }
            out.push_back(std::move(info));
        }
    }

    std::ranges::sort(out, [](const InstalledPlasmoidInfo& a, const InstalledPlasmoidInfo& b) {
        if (a.isCompanion != b.isCompanion) {
            return a.isCompanion;
        }
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return out;
}

bool WidgetsCatalog::installCompanion(const QString& userPlasmoidsDir, const CompanionWidgetSpec& spec,
                                      QString* errorOut) {
    if (userPlasmoidsDir.isEmpty() || !isValidPluginId(spec.id)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid Plasma widget plugin ID or install path.");
        }
        return false;
    }

    const QDir package(QDir(userPlasmoidsDir).filePath(spec.id));
    return writeWholeFile(package.filePath(QStringLiteral("contents/ui/main.qml")), spec.mainQml.toUtf8(), errorOut) &&
           writeWholeFile(package.filePath(QStringLiteral("metadata.json")), spec.metadataJson.toUtf8(), errorOut);
}

bool WidgetsCatalog::uninstallPlasmoid(const QString& userPlasmoidsDir, const QString& pluginId, QString* errorOut) {
    if (userPlasmoidsDir.isEmpty() || !isValidPluginId(pluginId)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid Plasma widget plugin ID.");
        }
        return false;
    }

    const QString pkgDir = QDir(userPlasmoidsDir).filePath(pluginId);
    QDir dir(pkgDir);
    if (!dir.exists()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Widget is not installed in %1.", userPlasmoidsDir);
        }
        return false;
    }

    if (!dir.removeRecursively()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not remove widget directory %1.", pkgDir);
        }
        return false;
    }
    return true;
}

QByteArray WidgetsCatalog::exportToJson(const QVector<CompanionWidgetSpec>& catalog) {
    QJsonArray enabledIds;
    for (const CompanionWidgetSpec& spec : catalog) {
        if (spec.installed) {
            enabledIds.append(spec.id);
        }
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kFormatId));
    root.insert(QStringLiteral("version"), kSchemaVersion);
    root.insert(QStringLiteral("enabledWidgets"), enabledIds);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

WidgetsImportResult WidgetsCatalog::parseImportJson(const QByteArray& jsonBytes) {
    WidgetsImportResult result;
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        result.errorMessage = i18n("Invalid JSON file: %1", parseErr.errorString());
        return result;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        result.errorMessage = i18n("This file is not a PlasmaQoL Widgets export.");
        return result;
    }
    if (root.value(QStringLiteral("version")).toInt() != kSchemaVersion) {
        result.errorMessage = i18n("Unsupported Widgets export version.");
        return result;
    }

    const QJsonArray arr = root.value(QStringLiteral("enabledWidgets")).toArray();
    for (const auto& val : arr) {
        const QString id = val.toString().trimmed();
        if (isValidPluginId(id) && !result.enabledWidgetIds.contains(id)) {
            result.enabledWidgetIds.append(id);
        }
    }

    result.ok = true;
    return result;
}

} // namespace PlasmaQoL
