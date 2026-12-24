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

namespace PlasmaQoL {

namespace {

QString buildMetadataJson(const QString& id, const QString& name, const QString& description, const QString& iconName,
                          const QString& category, const QString& version) {
    QJsonObject author;
    author.insert(QStringLiteral("Name"), QStringLiteral("Joshua J"));

    QJsonObject plugin;
    plugin.insert(QStringLiteral("Authors"), QJsonArray{author});
    plugin.insert(QStringLiteral("Category"), category);
    plugin.insert(QStringLiteral("Description"), description);
    plugin.insert(QStringLiteral("EnabledByDefault"), true);
    plugin.insert(QStringLiteral("Icon"), iconName);
    plugin.insert(QStringLiteral("Id"), id);
    plugin.insert(QStringLiteral("License"), QStringLiteral("GPL-3.0-or-later"));
    plugin.insert(QStringLiteral("Name"), name);
    plugin.insert(QStringLiteral("Version"), version);
    plugin.insert(QStringLiteral("Website"), QStringLiteral("https://github.com/joshjarm/plasmaqol"));

    QJsonObject root;
    root.insert(QStringLiteral("KPackageStructure"), QStringLiteral("Plasma/Applet"));
    root.insert(QStringLiteral("KPlugin"), plugin);
    root.insert(QStringLiteral("X-Plasma-API-Minimum-Version"), QStringLiteral("6.0"));
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

QString sharesWidgetQml() {
    return QStringLiteral(R"(// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.kirigami as Kirigami

PlasmoidItem {
    id: root

    property var shares: []
    property bool loading: false

    switchWidth: Kirigami.Units.gridUnit * 12
    switchHeight: Kirigami.Units.gridUnit * 10
    toolTipMainText: i18n("PlasmaQoL Network Shares")
    toolTipSubText: i18np("1 managed share", "%1 managed shares", shares.length)

    Plasma5Support.DataSource {
        id: execSource
        engine: "executable"
        connectedSources: []
        onNewData: function(source, data) {
            if (source === root.scanCmd) {
                var out = (data["stdout"] || "").trim()
                try {
                    root.shares = out.length > 0 ? JSON.parse(out) : []
                } catch (e) {
                    root.shares = []
                }
                root.loading = false
            }
            disconnectSource(source)
        }
    }

    readonly property string scanCmd: "python3 -c 'import glob,json,os; "
        + "m=open(\"/proc/self/mountinfo\").read(); "
        + "res=[]; "
        + "[res.append({\"name\":d.get(\"displayName\",d.get(\"shareName\",\"Share\")),"
        + "\"mountPoint\":d.get(\"mountPoint\",\"\"),"
        + "\"mounted\":(\" \"+d.get(\"mountPoint\",\"\")+\" \") in m and (\" - cifs \" in m or \" - smb3 \" in m)}) "
        + "for p in sorted(glob.glob(\"/etc/plasmaqol/shares.d/*.json\")) "
        + "for d in [json.load(open(p))]]; print(json.dumps(res))'"

    function refreshShares() {
        loading = true
        execSource.connectSource(scanCmd)
    }

    Component.onCompleted: refreshShares()

    fullRepresentation: ColumnLayout {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 18
        Layout.preferredHeight: Kirigami.Units.gridUnit * 16
        spacing: Kirigami.Units.smallSpacing

        PlasmaExtras.PlasmoidHeading {
            RowLayout {
                anchors.fill: parent
                PlasmaExtras.Heading {
                    level: 3
                    text: i18n("Network Shares")
                    Layout.fillWidth: true
                }
                PlasmaComponents.ToolButton {
                    icon.name: "view-refresh"
                    onClicked: root.refreshShares()
                }
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            model: root.shares
            spacing: Kirigami.Units.smallSpacing

            delegate: PlasmaComponents.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                text: modelData.name
                icon.name: modelData.mounted ? "folder-remote" : "network-server-symbolic"
                onClicked: Qt.openUrlExternally("file://" + modelData.mountPoint)
            }

            PlasmaExtras.PlaceholderMessage {
                anchors.centerIn: parent
                width: parent.width - Kirigami.Units.largeSpacing * 2
                visible: root.shares.length === 0 && !root.loading
                text: i18n("No managed shares yet")
                iconName: "network-server-symbolic"
            }
        }

        PlasmaComponents.Button {
            Layout.fillWidth: true
            text: i18n("Open PlasmaQoL Shares")
            icon.name: "configure"
            onClicked: execSource.connectSource("plasmaqol --section shares")
        }
    }
}
)");
}

QString desktopGridWidgetQml() {
    return QStringLiteral(R"QML(// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.kirigami as Kirigami

PlasmoidItem {
    id: root

    property string dockEdge: "top"
    property var desktopList: []
    readonly property bool isVertical: dockEdge === "left" || dockEdge === "right"
        || Plasmoid.formFactor === PlasmaCore.Types.Vertical

    switchWidth: Kirigami.Units.gridUnit * 10
    switchHeight: Kirigami.Units.gridUnit * 8
    toolTipMainText: i18n("PlasmaQoL Virtual Desktop Strip")
    toolTipSubText: i18n("Dockable Top/Bottom/Left/Right virtual desktop switcher, Overview, Quick Tiling & Resize")

    Plasma5Support.DataSource {
        id: execSource
        engine: "executable"
        connectedSources: []
        onNewData: function(source, data) {
            var out = (data["stdout"] || "").trim()
            if (source.indexOf("desktop-bar-load") >= 0 && out.length > 0) {
                try {
                    var parsed = JSON.parse(out)
                    if (parsed.edge) root.dockEdge = parsed.edge
                    if (parsed.desktops) root.desktopList = parsed.desktops
                } catch (e) {}
            }
            disconnectSource(source)
        }
    }

    function refreshDesktops() {
        var cmd = "python3 -c \"import json,os,configparser; "
            + "bp=os.path.expanduser('~/.config/plasmaqol/desktop-bar.json'); "
            + "edge=json.load(open(bp)).get('edge','top') if os.path.exists(bp) else 'top'; "
            + "cp=configparser.RawConfigParser(); cp.optionxform=str; cp.read(os.path.expanduser('~/.config/kwinrc')); "
            + "n=int(cp.get('Desktops','Number',fallback='1')) if cp.has_section('Desktops') else 1; "
            + "ds=[{'num':i,'id':cp.get('Desktops',f'Id_{i}',fallback=''),'name':cp.get('Desktops',f'Name_{i}',fallback=f'Desktop {i}')} for i in range(1,n+1)]; "
            + "print(json.dumps({'edge':edge,'desktops':ds}))\" # desktop-bar-load"
        execSource.connectSource(cmd)
    }

    Component.onCompleted: refreshDesktops()

    fullRepresentation: ColumnLayout {
        Layout.preferredWidth: root.isVertical ? Kirigami.Units.gridUnit * 12 : Kirigami.Units.gridUnit * 22
        Layout.preferredHeight: root.isVertical ? Kirigami.Units.gridUnit * 18 : Kirigami.Units.gridUnit * 12
        spacing: Kirigami.Units.smallSpacing

        PlasmaExtras.PlasmoidHeading {
            RowLayout {
                anchors.fill: parent
                PlasmaExtras.Heading {
                    Layout.fillWidth: true
                    level: 3
                    text: i18n("Virtual Desktops (%1)", root.dockEdge)
                }
                PlasmaComponents.ToolButton {
                    icon.name: "view-refresh"
                    onClicked: root.refreshDesktops()
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.isVertical ? 1 : Math.max(1, root.desktopList.length)
            columnSpacing: 4
            rowSpacing: 4

            Repeater {
                model: root.desktopList
                delegate: PlasmaComponents.Button {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData.num + ". " + modelData.name
                    onClicked: {
                        var safeId = String(modelData.id || "").replace(/[^A-Za-z0-9_-]/g, "")
                        if (safeId.length > 0) {
                            execSource.connectSource(
                                "qdbus-qt6 org.kde.KWin /VirtualDesktopManager org.freedesktop.DBus.Properties.Set org.kde.KWin.VirtualDesktopManager current "
                                + safeId)
                        } else {
                            var num = parseInt(modelData.num, 10) || 1
                            execSource.connectSource(
                                "qdbus-qt6 org.kde.kglobalaccel /component/kwin invokeShortcut 'Switch to Desktop " + num + "'")
                        }
                    }
                }
            }
        }

        PlasmaComponents.Button {
            Layout.fillWidth: true
            text: i18n("Open Overview")
            icon.name: "view-grid-symbolic"
            // The PlasmaQoL overview if it is in use, otherwise Plasma's
            onClicked: execSource.connectSource(
                "if [ \"$(qdbus-qt6 org.kde.KWin /Effects isEffectLoaded plasmaqol-overview)\" = true ]; "
                + "then a='PlasmaQoL Overview'; else a=Overview; fi; "
                + "qdbus-qt6 org.kde.kglobalaccel /component/kwin invokeShortcut \"$a\"")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            PlasmaComponents.Button {
                Layout.fillWidth: true
                text: i18n("Customize")
                onClicked: execSource.connectSource("plasmaqol --section desktop-grid")
            }
            PlasmaComponents.Button {
                Layout.fillWidth: true
                text: i18n("Snap Zones")
                onClicked: execSource.connectSource("plasmaqol --section quick-tiling")
            }
            PlasmaComponents.Button {
                Layout.fillWidth: true
                text: i18n("Easy Resize")
                onClicked: execSource.connectSource("plasmaqol --section easy-resize")
            }
        }

        Item { Layout.fillHeight: true }
    }
}
)QML");
}

QString hubLauncherWidgetQml() {
    return QStringLiteral(R"(// SPDX-License-Identifier: GPL-3.0-or-later
import QtQuick
import QtQuick.Layouts
import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.plasma5support as Plasma5Support
import org.kde.kirigami as Kirigami

PlasmoidItem {
    id: root

    switchWidth: Kirigami.Units.gridUnit * 11
    switchHeight: Kirigami.Units.gridUnit * 10
    toolTipMainText: i18n("PlasmaQoL Quick Launcher")
    toolTipSubText: i18n("Jump straight to any PlasmaQoL module")

    Plasma5Support.DataSource {
        id: execSource
        engine: "executable"
        connectedSources: []
        onNewData: function(source) { disconnectSource(source) }
    }

    readonly property var modules: [
        { id: "shares", label: i18n("Network Shares"), icon: "network-server-symbolic" },
        { id: "desktop-grid", label: i18n("Desktop Overview"), icon: "view-grid-symbolic" },
        { id: "quick-tiling", label: i18n("Quick Tiling & Snap Zones"), icon: "view-split-left-right" },
        { id: "easy-resize", label: i18n("Easy Window Resize"), icon: "transform-scale-symbolic" },
        { id: "start-menu", label: i18n("Start Menu"), icon: "view-list-details-symbolic" },
        { id: "shortcuts", label: i18n("Shortcuts"), icon: "input-keyboard-symbolic" },
        { id: "title-bars", label: i18n("Title Bars"), icon: "window-symbolic" },
        { id: "terminal-keys", label: i18n("Terminal & Keys"), icon: "utilities-terminal-symbolic" },
        { id: "widgets", label: i18n("Widgets"), icon: "plasma-symbolic" }
    ]

    fullRepresentation: ColumnLayout {
        Layout.preferredWidth: Kirigami.Units.gridUnit * 16
        Layout.preferredHeight: Kirigami.Units.gridUnit * 18
        spacing: Kirigami.Units.smallSpacing

        PlasmaExtras.PlasmoidHeading {
            PlasmaExtras.Heading {
                level: 3
                text: i18n("PlasmaQoL Suite")
            }
        }

        Repeater {
            model: root.modules
            delegate: PlasmaComponents.ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                text: modelData.label
                icon.name: modelData.icon
                onClicked: execSource.connectSource("plasmaqol --section " + modelData.id)
            }
        }

        Item { Layout.fillHeight: true }
    }
}
)");
}

QVector<CompanionWidgetSpec> builtInSpecs() {
    QVector<CompanionWidgetSpec> list;

    CompanionWidgetSpec shares;
    shares.id = QStringLiteral("io.github.joshjarm.plasmaqol.shares.widget");
    shares.name = i18n("PlasmaQoL Network Shares");
    shares.description =
        i18n("Panel popup listing your managed SMB/CIFS shares with live mount status and one-click Dolphin open.");
    shares.iconName = QStringLiteral("network-server-symbolic");
    shares.category = QStringLiteral("System Information");
    shares.version = QStringLiteral(PLASMAQOL_VERSION);
    shares.targetModule = QStringLiteral("shares");
    shares.metadataJson =
        buildMetadataJson(shares.id, shares.name, shares.description, shares.iconName, shares.category, shares.version);
    shares.mainQml = sharesWidgetQml();
    list.push_back(std::move(shares));

    CompanionWidgetSpec grid;
    grid.id = QStringLiteral("io.github.joshjarm.plasmaqol.grid.widget");
    grid.name = i18n("PlasmaQoL Desktop Grid");
    grid.description =
        i18n("Compact panel trigger for Plasma Overview, virtual desktops, and per-app Title Bar rules.");
    grid.iconName = QStringLiteral("view-grid-symbolic");
    grid.category = QStringLiteral("Windows and Tasks");
    grid.version = QStringLiteral(PLASMAQOL_VERSION);
    grid.targetModule = QStringLiteral("desktop-grid");
    grid.metadataJson =
        buildMetadataJson(grid.id, grid.name, grid.description, grid.iconName, grid.category, grid.version);
    grid.mainQml = desktopGridWidgetQml();
    list.push_back(std::move(grid));

    CompanionWidgetSpec hub;
    hub.id = QStringLiteral("io.github.joshjarm.plasmaqol.hub.widget");
    hub.name = i18n("PlasmaQoL Quick Launcher");
    hub.description = i18n("Panel launcher providing instant one-click access to every PlasmaQoL page.");
    hub.iconName = QStringLiteral("plasma-symbolic");
    hub.category = QStringLiteral("Application Launchers");
    hub.version = QStringLiteral(PLASMAQOL_VERSION);
    hub.targetModule = QStringLiteral("shares");
    hub.metadataJson = buildMetadataJson(hub.id, hub.name, hub.description, hub.iconName, hub.category, hub.version);
    hub.mainQml = hubLauncherWidgetQml();
    list.push_back(std::move(hub));

    return list;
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
    if (pluginId.isEmpty() || pluginId.contains(QLatin1StringView(".."))) {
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
                spec.installedVersion = info.version;
                spec.updateAvailable = (info.version != spec.version);
                spec.installPath = pkgDir;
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

    const QString pkgDir = QDir(userPlasmoidsDir).filePath(spec.id);
    const QString uiDir = QDir(pkgDir).filePath(QStringLiteral("contents/ui"));
    if (!QDir().mkpath(uiDir)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create widget directory %1.", uiDir);
        }
        return false;
    }

    auto writeText = [errorOut](const QString& path, const QString& text) -> bool {
        QFile f(path);
        const QByteArray bytes = text.toUtf8();
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(bytes) != bytes.size()) {
            if (errorOut != nullptr) {
                *errorOut = i18n("Could not write %1: %2", path, f.errorString());
            }
            return false;
        }
        return true;
    };

    if (!writeText(QDir(pkgDir).filePath(QStringLiteral("metadata.json")), spec.metadataJson)) {
        return false;
    }
    if (!writeText(QDir(uiDir).filePath(QStringLiteral("main.qml")), spec.mainQml)) {
        return false;
    }
    return true;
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
