// SPDX-License-Identifier: GPL-3.0-or-later

#include "DesktopGridConfig.h"

#include <algorithm>
#include <cmath>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUuid>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"
#include "KWinPackage.h"

namespace PlasmaQoL {

namespace {

enum class TileUnits {
    Designer, // fraction of the parent zone
    KWin,     // fraction of the whole screen
};

struct TileNode {
    bool vertical = false;
    double x = 0.0;
    double y = 0.0;
    double w = 1.0;
    double h = 1.0;
    QVector<TileNode> children;
};

/// Fill `node` (whose rectangle is already set) from a layout object. Nested splits in the same direction are merged
/// into their parent and single-child containers are collapsed, because KWin's tile tree cannot hold either.
bool buildTileTree(const QJsonObject& obj, TileUnits units, TileNode& node) {
    const QJsonArray tiles = obj.value(QStringLiteral("tiles")).toArray();
    if (tiles.isEmpty()) {
        return true;
    }

    const QString dir = obj.value(QStringLiteral("layoutDirection")).toString(QStringLiteral("horizontal"));
    if (dir != QLatin1StringView("horizontal") && dir != QLatin1StringView("vertical")) {
        return false;
    }
    node.vertical = dir == QLatin1StringView("vertical");
    const QString key = node.vertical ? QStringLiteral("height") : QStringLiteral("width");
    const double span = node.vertical ? node.h : node.w;
    const double unit = units == TileUnits::KWin ? span : 1.0;

    QVector<double> shares;
    double total = 0.0;
    for (const auto& tile : tiles) {
        const double raw = tile.toObject().value(key).toDouble(unit / static_cast<double>(tiles.size()));
        const double share = std::clamp(raw / unit, 0.05, 1.0);
        shares.append(share);
        total += share;
    }

    double offset = 0.0;
    for (qsizetype i = 0; i < tiles.size(); ++i) {
        const double size = shares.at(i) / total * span;
        TileNode child = node;
        child.children.clear();
        (node.vertical ? child.y : child.x) += offset;
        (node.vertical ? child.h : child.w) = size;
        offset += size;
        if (!buildTileTree(tiles.at(i).toObject(), units, child)) {
            return false;
        }
        if (!child.children.isEmpty() && child.vertical == node.vertical) {
            node.children += child.children;
        } else {
            node.children.append(child);
        }
    }

    if (node.children.size() == 1) {
        const TileNode only = node.children.constFirst();
        node.vertical = only.vertical;
        node.children = only.children;
    }
    return true;
}

bool parseTiles(const QString& tilesJson, TileUnits units, TileNode& root) {
    const QJsonDocument doc = QJsonDocument::fromJson(tilesJson.toUtf8());
    return doc.isObject() && !doc.object().value(QStringLiteral("tiles")).toArray().isEmpty() &&
           buildTileTree(doc.object(), units, root);
}

QJsonObject tileTreeToJson(const TileNode& node, TileUnits units) {
    QJsonObject out;
    if (node.children.isEmpty()) {
        return out;
    }
    const auto tidy = [](double v) { return std::round(v * 1e6) / 1e6; };
    const double span = node.vertical ? node.h : node.w;
    const double unit = units == TileUnits::KWin ? 1.0 : span;
    QJsonArray tiles;
    for (const TileNode& child : node.children) {
        QJsonObject obj = tileTreeToJson(child, units);
        const double size = node.vertical ? child.h : child.w;
        obj.insert(node.vertical ? QStringLiteral("height") : QStringLiteral("width"), tidy(size / unit));
        tiles.append(obj);
    }
    out.insert(QStringLiteral("layoutDirection"),
               node.vertical ? QStringLiteral("vertical") : QStringLiteral("horizontal"));
    out.insert(QStringLiteral("tiles"), tiles);
    return out;
}

QString convertTiles(const QString& tilesJson, TileUnits from, TileUnits to) {
    TileNode root;
    if (!parseTiles(tilesJson, from, root)) {
        return {};
    }
    if (root.children.isEmpty()) {
        root.children.append(TileNode{}); // a single full-screen zone
    }
    return QString::fromUtf8(QJsonDocument(tileTreeToJson(root, to)).toJson(QJsonDocument::Compact));
}

void collectLeafZones(const TileNode& node, QVector<SnapZoneRect>& out) {
    if (node.children.isEmpty()) {
        out.push_back(SnapZoneRect{
            .index = static_cast<int>(out.size()),
            .x = node.x,
            .y = node.y,
            .width = node.w,
            .height = node.h,
        });
        return;
    }
    for (const TileNode& child : node.children) {
        collectLeafZones(child, out);
    }
}

bool sameZones(const QVector<SnapZoneRect>& a, const QVector<SnapZoneRect>& b) {
    const auto close = [](double l, double r) { return std::abs(l - r) < 0.002; };
    return std::ranges::equal(a, b, [&close](const SnapZoneRect& l, const SnapZoneRect& r) {
        return close(l.x, r.x) && close(l.y, r.y) && close(l.width, r.width) && close(l.height, r.height);
    });
}

/// Layout table shared by both generated KWin scripts, as a JavaScript array literal.
QString assignmentsToScript(const QVector<SnapAssignment>& assignments) {
    QJsonArray layouts;
    for (const SnapAssignment& a : assignments) {
        QJsonArray zones;
        QJsonArray keys;
        for (const SnapZoneRect& z : DesktopGridIO::flattenSnapZones(a.tilesJson)) {
            zones.append(QJsonObject{
                {QStringLiteral("index"), z.index + 1},
                {QStringLiteral("x"), z.x},
                {QStringLiteral("y"), z.y},
                {QStringLiteral("w"), z.width},
                {QStringLiteral("h"), z.height},
            });
            keys.append(a.zoneShortcuts.value(z.index).trimmed());
        }
        layouts.append(QJsonObject{
            {QStringLiteral("output"), a.output},
            {QStringLiteral("desktop"), a.desktopId},
            {QStringLiteral("keys"), keys},
            {QStringLiteral("zones"), zones},
        });
    }
    return QString::fromUtf8(QJsonDocument(layouts).toJson(QJsonDocument::Compact));
}

/// JavaScript for all generated scripts that give windows a new size.
constexpr const char* kMakeResizable =
    R"JS(// KWin refuses to resize a window while it is full screen, so that state has to end first.
function makeResizable(win) {
    if (!win || win.specialWindow) {
        return false;
    }
    const wasFullScreen = win.fullScreen;
    win.fullScreen = false;
    if (!win.resizeable) {
        win.fullScreen = wasFullScreen;
        return false;
    }
    win.setMaximize(false, false);
    return true;
})JS";

/// JavaScript that finds the zones of a monitor and puts windows into them. `workspaceName` is the scripting API's
/// workspace object: "workspace" in JavaScript, "Workspace" in QML.
QString zoneFunctions(const QString& workspaceName) {
    return QLatin1StringView(kMakeResizable) + QStringLiteral(R"JS(

function desktopOn(screen) {
    return screen && %1.currentDesktopForScreen ? %1.currentDesktopForScreen(screen) : %1.currentDesktop;
}

function matchingLayouts(screen) {
    // Newest first: the layout applied last wins, exactly like KWin's own tile settings.
    const output = screen ? String(screen.name) : '';
    const current = desktopOn(screen);
    const desktop = current ? String(current.id) : '';
    return layouts.filter(function(l) {
        return (l.output === '' || l.output === output) && (l.desktop === '' || l.desktop === desktop);
    }).reverse();
}

function zoneRect(area, zone) {
    // Like KWin's own tiles: the whole gap at the edges of the screen, half of it on each side of a border.
    function start(from, length, at) {
        return Math.round(from + length * at + (at < 0.001 ? pad : pad / 2));
    }
    function end(from, length, at) {
        return Math.round(from + length * at - (at > 0.999 ? pad : pad / 2));
    }
    const x = start(area.x, area.width, zone.x);
    const y = start(area.y, area.height, zone.y);
    return {
        x: x,
        y: y,
        width: Math.max(120, end(area.x, area.width, zone.x + zone.w) - x),
        height: Math.max(120, end(area.y, area.height, zone.y + zone.h) - y),
    };
}

function placeInZone(win, zone, screen) {
    if (makeResizable(win)) {
        win.frameGeometry = zoneRect(%1.clientArea(KWin.MaximizeArea, screen, desktopOn(screen)), zone);
    }
})JS")
                                                   .arg(workspaceName);
}

QPair<QString, int> readDesktopTiling(const KConfig& cfg, const QString& desktopId) {
    if (!cfg.hasGroup(QStringLiteral("Tiling"))) {
        return {QString(), 4};
    }
    const KConfigGroup tilingRoot = cfg.group(QStringLiteral("Tiling"));
    if (!tilingRoot.hasGroup(desktopId)) {
        return {QString(), 4};
    }
    const KConfigGroup desktopGrp = tilingRoot.group(desktopId);
    const QStringList outputs = desktopGrp.groupList();
    if (outputs.isEmpty()) {
        return {QString(), 4};
    }

    // Prefer an output-specific group if present; fall back to the default empty-name group.
    QString chosenOutput = outputs.constFirst();
    for (const QString& out : outputs) {
        if (!out.isEmpty()) {
            chosenOutput = out;
            break;
        }
    }
    const KConfigGroup outGrp = desktopGrp.group(chosenOutput);
    return {
        outGrp.readEntry(QStringLiteral("tiles"), QString()),
        std::clamp(outGrp.readEntry(QStringLiteral("padding"), 4), 0, DesktopGridIO::kMaxPadding),
    };
}

} // namespace

bool SnapAssignment::hasShortcuts() const {
    return std::ranges::any_of(zoneShortcuts, [](const QString& s) { return !s.trimmed().isEmpty(); });
}

QVector<TilingPreset> DesktopGridIO::builtInTilingPresets() {
    return {
        TilingPreset{
            .id = QStringLiteral("split-50-50"),
            .name = i18n("50 / 50 Split"),
            .tilesJson = QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.5},{"width":0.5}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("ultrawide-focus"),
            .name = i18n("Ultrawide Focus (25 / 50 / 25)"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"width":0.25},{"width":0.5},{"width":0.25}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("main-and-stack"),
            .name = i18n("Coding Main + Stack"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"width":0.65},{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.35}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("three-columns"),
            .name = i18n("Three Equal Columns"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"width":0.3333},{"width":0.3334},{"width":0.3333}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("quad-2x2"),
            .name = i18n("2×2 Quadrant Grid"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.5},{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.5}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("wide-70-30"),
            .name = i18n("Wide Primary + Sidebar (70 / 30)"),
            .tilesJson = QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.7},{"width":0.3}]})"),
        },
    };
}

QString DesktopGridIO::tilesJsonForPreset(const QString& presetId) {
    for (const TilingPreset& preset : builtInTilingPresets()) {
        if (preset.id == presetId) {
            return preset.tilesJson;
        }
    }
    return {};
}

QString DesktopGridIO::detectTilingPresetId(const QString& kwinTilesJson) {
    if (kwinTilesJson.trimmed().isEmpty()) {
        return QStringLiteral("ultrawide-focus"); // KWin's own default layout
    }
    TileNode root;
    if (parseTiles(kwinTilesJson, TileUnits::KWin, root)) {
        // Compare zones instead of text: KWin rewrites the JSON with its own key order and rounding.
        QVector<SnapZoneRect> zones;
        collectLeafZones(root, zones);
        for (const TilingPreset& preset : builtInTilingPresets()) {
            if (sameZones(zones, flattenSnapZones(preset.tilesJson))) {
                return preset.id;
            }
        }
    }
    return QStringLiteral("custom");
}

QString DesktopGridIO::toKWinTiles(const QString& tilesJson) {
    return convertTiles(tilesJson, TileUnits::Designer, TileUnits::KWin);
}

QString DesktopGridIO::fromKWinTiles(const QString& kwinTilesJson) {
    return convertTiles(kwinTilesJson, TileUnits::KWin, TileUnits::Designer);
}

DesktopGridState DesktopGridIO::readKWinConfig(const QString& kwinRcPath) {
    DesktopGridState state;
    if (kwinRcPath.isEmpty() || !QFileInfo::exists(kwinRcPath)) {
        VirtualDesktopItem fallback;
        fallback.position = 0;
        fallback.id = QStringLiteral("desktop-1");
        fallback.name = i18n("Desktop 1");
        fallback.isCurrent = true;
        fallback.tilingPresetId = QStringLiteral("ultrawide-focus");
        state.desktops.push_back(fallback);
        state.currentDesktopId = fallback.id;
        state.activeTilingPresetId = fallback.tilingPresetId;
        return state;
    }

    const KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    const KConfigGroup desktopsGrp = cfg.group(QStringLiteral("Desktops"));
    const int count = std::clamp(desktopsGrp.readEntry(QStringLiteral("Number"), 1), 1, kMaxDesktops);
    state.rows = std::clamp(desktopsGrp.readEntry(QStringLiteral("Rows"), 1), 1, std::min(count, kMaxRows));

    const KConfigGroup windowsGrp = cfg.group(QStringLiteral("Windows"));
    state.wrapAround = windowsGrp.readEntry(QStringLiteral("RollOverDesktops"), false);

    state.desktops.reserve(count);
    for (int i = 1; i <= count; ++i) {
        VirtualDesktopItem item;
        item.position = i - 1;
        item.id = desktopsGrp.readEntry(QStringLiteral("Id_%1").arg(i), QStringLiteral("desktop-%1").arg(i)).trimmed();
        if (item.id.isEmpty()) {
            item.id = QStringLiteral("desktop-%1").arg(i);
        }
        item.name = desktopsGrp.readEntry(QStringLiteral("Name_%1").arg(i), i18n("Desktop %1", i)).trimmed();
        if (item.name.isEmpty()) {
            item.name = i18n("Desktop %1", i);
        }
        const auto [tilesJson, pad] = readDesktopTiling(cfg, item.id);
        item.tilingPresetId = detectTilingPresetId(tilesJson);
        item.tilesJson = fromKWinTiles(tilesJson);
        item.tilePadding = pad;
        state.desktops.push_back(std::move(item));
    }

    if (!state.desktops.isEmpty()) {
        state.desktops.first().isCurrent = true;
        state.currentDesktopId = state.desktops.first().id;
        state.tilePadding = state.desktops.first().tilePadding;
        state.activeTilingPresetId = state.desktops.first().tilingPresetId;
    }

    return state;
}

bool DesktopGridIO::writeDesktopsToKWinConfig(const QString& kwinRcPath, const DesktopGridState& state,
                                              QString* errorOut) {
    if (kwinRcPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No kwinrc path configured.");
        }
        return false;
    }
    if (state.desktops.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("At least one virtual desktop is required.");
        }
        return false;
    }

    const QFileInfo fi(kwinRcPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create configuration directory %1.", fi.absolutePath());
        }
        return false;
    }

    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    KConfigGroup desktopsGrp = cfg.group(QStringLiteral("Desktops"));
    const int oldCount = desktopsGrp.readEntry(QStringLiteral("Number"), 0);
    const int newCount = std::clamp(static_cast<int>(state.desktops.size()), 1, kMaxDesktops);
    const int rows = std::clamp(state.rows, 1, std::min(newCount, kMaxRows));

    desktopsGrp.writeEntry(QStringLiteral("Number"), newCount);
    desktopsGrp.writeEntry(QStringLiteral("Rows"), rows);

    for (int i = 0; i < newCount; ++i) {
        const VirtualDesktopItem& item = state.desktops.at(i);
        const QString id = item.id.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : item.id;
        const QString name = item.name.trimmed().isEmpty() ? i18n("Desktop %1", i + 1) : item.name.trimmed();
        desktopsGrp.writeEntry(QStringLiteral("Id_%1").arg(i + 1), id);
        desktopsGrp.writeEntry(QStringLiteral("Name_%1").arg(i + 1), name);
    }

    for (int i = newCount + 1; i <= oldCount; ++i) {
        desktopsGrp.deleteEntry(QStringLiteral("Id_%1").arg(i));
        desktopsGrp.deleteEntry(QStringLiteral("Name_%1").arg(i));
    }

    KConfigGroup windowsGrp = cfg.group(QStringLiteral("Windows"));
    windowsGrp.writeEntry(QStringLiteral("RollOverDesktops"), state.wrapAround);

    return saveSettings(cfg, errorOut);
}

bool DesktopGridIO::applyTilingLayout(const QString& kwinRcPath, const QStringList& desktopIds,
                                      const QString& tilesJson, int padding, QString* errorOut,
                                      const QString& targetOutputUuid) {
    if (kwinRcPath.isEmpty() || desktopIds.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No target desktops specified for tiling layout.");
        }
        return false;
    }

    const QString kwinTiles = toKWinTiles(tilesJson);
    if (kwinTiles.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid tiling layout JSON.");
        }
        return false;
    }

    const QFileInfo fi(kwinRcPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create configuration directory %1.", fi.absolutePath());
        }
        return false;
    }

    const int clampedPadding = std::clamp(padding, 0, kMaxPadding);

    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    KConfigGroup tilingRoot = cfg.group(QStringLiteral("Tiling"));

    for (const QString& desktopId : desktopIds) {
        if (desktopId.trimmed().isEmpty()) {
            continue;
        }
        KConfigGroup desktopGrp = tilingRoot.group(desktopId.trimmed());
        QStringList outputs;
        if (!targetOutputUuid.trimmed().isEmpty()) {
            outputs.append(targetOutputUuid.trimmed());
        } else {
            outputs = desktopGrp.groupList();
            if (!outputs.contains(QString())) {
                outputs.prepend(QString());
            }
        }
        for (const QString& outputId : outputs) {
            KConfigGroup outGrp = desktopGrp.group(outputId);
            outGrp.writeEntry(QStringLiteral("padding"), clampedPadding);
            outGrp.writeEntry(QStringLiteral("tiles"), kwinTiles);
        }
    }

    return saveSettings(cfg, errorOut);
}

bool DesktopGridIO::applyTilePadding(const QString& kwinRcPath, const QStringList& desktopIds, int padding,
                                     QString* errorOut) {
    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    KConfigGroup tilingRoot = cfg.group(QStringLiteral("Tiling"));
    for (const QString& desktopId : desktopIds) {
        KConfigGroup desktopGrp = tilingRoot.group(desktopId);
        QStringList outputs = desktopGrp.groupList();
        if (outputs.isEmpty()) {
            outputs.append(QString());
        }
        for (const QString& outputId : outputs) {
            desktopGrp.group(outputId).writeEntry(QStringLiteral("padding"), std::clamp(padding, 0, kMaxPadding));
        }
    }
    if (kwinRcPath.isEmpty() || !saveSettings(cfg, nullptr)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not save tiling configuration to %1.", kwinRcPath);
        }
        return false;
    }
    return true;
}

QString DesktopGridIO::generateLiveTilesKWinScript(const QVector<LiveTilesJob>& jobs) {
    QJsonArray arr;
    for (const LiveTilesJob& job : jobs) {
        arr.append(QJsonObject{
            {QStringLiteral("output"), job.output},
            {QStringLiteral("desktops"), QJsonArray::fromStringList(job.desktopIds)},
            {QStringLiteral("layout"), QJsonDocument::fromJson(toKWinTiles(job.tilesJson).toUtf8()).object()},
            {QStringLiteral("padding"), std::clamp(job.padding, 0, kMaxPadding)},
        });
    }
    return QStringLiteral(R"JS(// Managed by PlasmaQoL. Runs once to update the tiles of the running session.
const jobs = %1;
const HORIZONTAL = 1, VERTICAL = 2; // KWin::Tile::LayoutDirection
const KWIN_MINIMUM = 0.15;

function setMinimum(tile, size) {
    tile.minimumSize = { width: size, height: size };
}

function build(tile, node) {
    const kids = node.tiles || [];
    if (kids.length === 0) {
        const g = tile.relativeGeometry;
        if (g.width >= KWIN_MINIMUM && g.height >= KWIN_MINIMUM) {
            setMinimum(tile, KWIN_MINIMUM);
        }
        return;
    }
    const vertical = node.layoutDirection === 'vertical';
    const direction = vertical ? VERTICAL : HORIZONTAL;
    tile.split(direction);
    for (let i = 0; i < kids.length - 1; ++i) {
        // Fix each boundary before splitting the rest, so the remainder never becomes too small to move.
        if (i > 0) {
            tile.tiles[i].split(direction);
        }
        const g = tile.tiles[i].relativeGeometry;
        tile.tiles[i].relativeGeometry = {
            x: g.x, y: g.y,
            width: vertical ? g.width : kids[i].width,
            height: vertical ? kids[i].height : g.height,
        };
    }
    if (kids.length === 1) {
        tile.tiles[1].remove();
    }
    for (let i = 0; i < kids.length; ++i) {
        build(tile.tiles[i], kids[i]);
    }
}

for (const job of jobs) {
    for (const screen of workspace.screens) {
        if (job.output !== '' && job.output !== screen.name) {
            continue;
        }
        for (const desktop of workspace.desktops) {
            if (job.desktops.indexOf(String(desktop.id)) < 0) {
                continue;
            }
            const root = workspace.rootTile(screen, desktop);
            if (!root) {
                continue;
            }
            if (job.layout.tiles) {
                for (let left = 200; root.tiles.length > 0 && left > 0; --left) {
                    root.tiles[root.tiles.length - 1].remove();
                }
                setMinimum(root, 0.01); // new tiles inherit it; KWin's 15% would reject narrow zones
                build(root, job.layout);
                setMinimum(root, KWIN_MINIMUM);
            }
            root.padding = job.padding;
        }
    }
}
)JS")
        .arg(QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
}

QHash<QString, QString> DesktopGridIO::readKWinOutputUuids(const QString& kwinOutputConfigPath) {
    QHash<QString, QString> map;
    QSet<QString> ambiguous;
    if (kwinOutputConfigPath.isEmpty() || !QFileInfo::exists(kwinOutputConfigPath)) {
        return map;
    }
    QFile f(kwinOutputConfigPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return map;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray()) {
        return map;
    }
    for (const auto& entryVal : doc.array()) {
        if (!entryVal.isObject()) {
            continue;
        }
        const QJsonObject section = entryVal.toObject();
        if (section.value(QStringLiteral("name")).toString() != QLatin1StringView("outputs")) {
            continue;
        }
        for (const auto& outVal : section.value(QStringLiteral("data")).toArray()) {
            if (!outVal.isObject()) {
                continue;
            }
            const QJsonObject outObj = outVal.toObject();
            const QString connector = outObj.value(QStringLiteral("connectorName")).toString().trimmed();
            const QString uuid = outObj.value(QStringLiteral("uuid")).toString().trimmed();
            if (!connector.isEmpty() && !uuid.isEmpty()) {
                if (map.contains(connector) && map.value(connector) != uuid) {
                    ambiguous.insert(connector);
                }
                map.insert(connector, uuid);
            }
        }
    }
    for (const QString& connector : std::as_const(ambiguous)) {
        map.remove(connector);
    }
    return map;
}

QString DesktopGridIO::detectWindowAlignment(int winX, int winY, int winW, int winH, int screenX, int screenY,
                                             int screenW, int screenH) {
    if (screenW <= 0 || screenH <= 0 || winW <= 0 || winH <= 0) {
        return QStringLiteral("center");
    }
    const int leftGap = std::abs(winX - screenX);
    const int rightGap = std::abs((screenX + screenW) - (winX + winW));
    const int topGap = std::abs(winY - screenY);
    const int bottomGap = std::abs((screenY + screenH) - (winY + winH));
    const int edgeThresh = 48;

    const bool nearLeft = leftGap <= edgeThresh && leftGap < rightGap;
    const bool nearRight = rightGap <= edgeThresh && rightGap < leftGap;
    const bool nearTop = topGap <= edgeThresh && topGap < bottomGap;
    const bool nearBottom = bottomGap <= edgeThresh && bottomGap < topGap;

    if (nearLeft && nearTop) {
        return QStringLiteral("top-left");
    }
    if (nearRight && nearTop) {
        return QStringLiteral("top-right");
    }
    if (nearLeft && nearBottom) {
        return QStringLiteral("bottom-left");
    }
    if (nearRight && nearBottom) {
        return QStringLiteral("bottom-right");
    }
    if (nearLeft) {
        return QStringLiteral("left");
    }
    if (nearRight) {
        return QStringLiteral("right");
    }
    return QStringLiteral("center");
}

QVector<DesktopGridProfile> DesktopGridIO::loadProfiles(const QString& profilesPath) {
    if (profilesPath.isEmpty() || !QFileInfo::exists(profilesPath)) {
        return {};
    }
    QFile f(profilesPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const DesktopGridImportResult parsed = parseProfilesJson(f.readAll());
    return parsed.ok ? parsed.profiles : QVector<DesktopGridProfile>{};
}

bool DesktopGridIO::saveProfiles(const QString& profilesPath, const QVector<DesktopGridProfile>& profiles,
                                 QString* errorOut) {
    return writeWholeFile(profilesPath, exportProfilesToJson(profiles), errorOut);
}

QByteArray DesktopGridIO::exportProfilesToJson(const QVector<DesktopGridProfile>& profiles) {
    QJsonArray arr;
    for (const DesktopGridProfile& prof : profiles) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), prof.id);
        obj.insert(QStringLiteral("name"), prof.name);
        obj.insert(QStringLiteral("rows"), std::clamp(prof.rows, 1, kMaxRows));
        obj.insert(QStringLiteral("wrapAround"), prof.wrapAround);
        obj.insert(QStringLiteral("desktopNames"), QJsonArray::fromStringList(prof.desktopNames));
        obj.insert(QStringLiteral("tilingPresetId"), prof.tilingPresetId);
        obj.insert(QStringLiteral("tilePadding"), std::clamp(prof.tilePadding, 0, kMaxPadding));
        obj.insert(QStringLiteral("snapLayouts"), snapAssignmentsToJson(prof.snapLayouts));
        arr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kFormatId));
    root.insert(QStringLiteral("version"), kSchemaVersion);
    root.insert(QStringLiteral("profiles"), arr);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

DesktopGridImportResult DesktopGridIO::parseProfilesJson(const QByteArray& jsonBytes) {
    DesktopGridImportResult result;
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        result.errorMessage = i18n("Invalid JSON file: %1", parseErr.errorString());
        return result;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        result.errorMessage = i18n("This file does not contain PlasmaQoL desktop setups.");
        return result;
    }
    if (root.value(QStringLiteral("version")).toInt() != kSchemaVersion) {
        result.errorMessage = i18n("These desktop setups were exported by an unsupported version.");
        return result;
    }

    const QJsonArray arr = root.value(QStringLiteral("profiles")).toArray();
    for (const auto& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        DesktopGridProfile prof;
        prof.id = obj.value(QStringLiteral("id")).toString().trimmed();
        if (prof.id.isEmpty()) {
            prof.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        prof.name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (prof.name.isEmpty()) {
            continue;
        }

        const QJsonArray namesArr = obj.value(QStringLiteral("desktopNames")).toArray();
        for (const auto& nVal : namesArr) {
            const QString n = nVal.toString().trimmed();
            if (!n.isEmpty()) {
                prof.desktopNames.append(n);
            }
        }
        if (prof.desktopNames.isEmpty()) {
            prof.desktopNames.append(i18n("Desktop 1"));
        }
        if (prof.desktopNames.size() > kMaxDesktops) {
            prof.desktopNames = prof.desktopNames.mid(0, kMaxDesktops);
        }

        prof.rows = std::clamp(obj.value(QStringLiteral("rows")).toInt(1), 1,
                               std::min(static_cast<int>(prof.desktopNames.size()), kMaxRows));
        prof.wrapAround = obj.value(QStringLiteral("wrapAround")).toBool(false);
        prof.tilingPresetId = obj.value(QStringLiteral("tilingPresetId")).toString(QStringLiteral("ultrawide-focus"));
        prof.tilePadding = std::clamp(obj.value(QStringLiteral("tilePadding")).toInt(4), 0, kMaxPadding);
        prof.snapLayouts = snapAssignmentsFromJson(obj.value(QStringLiteral("snapLayouts")).toArray());
        result.profiles.push_back(std::move(prof));
    }

    result.ok = true;
    return result;
}

QVector<WindowResizePreset> DesktopGridIO::builtInResizePresets() {
    return {
        WindowResizePreset{
            .id = QStringLiteral("hd-720p"),
            .name = i18n("HD 720p (1280×720)"),
            .width = 1280,
            .height = 720,
            .percentage = false,
            .position = QStringLiteral("center"),
            .shortcut = QStringLiteral("Meta+Alt+1"),
        },
        WindowResizePreset{
            .id = QStringLiteral("wxga-900p"),
            .name = i18n("Compact HD (1600×900)"),
            .width = 1600,
            .height = 900,
            .percentage = false,
            .position = QStringLiteral("center"),
            .shortcut = QStringLiteral("Meta+Alt+2"),
        },
        WindowResizePreset{
            .id = QStringLiteral("fhd-1080p"),
            .name = i18n("Full HD (1920×1080)"),
            .width = 1920,
            .height = 1080,
            .percentage = false,
            .position = QStringLiteral("center"),
            .shortcut = QStringLiteral("Meta+Alt+3"),
        },
        WindowResizePreset{
            .id = QStringLiteral("half-left"),
            .name = i18n("Half Screen Left (50%×100%)"),
            .width = 50,
            .height = 100,
            .percentage = true,
            .position = QStringLiteral("left"),
            .shortcut = QStringLiteral("Meta+Alt+4"),
        },
        WindowResizePreset{
            .id = QStringLiteral("ultrawide-center"),
            .name = i18n("Ultrawide Focus (60%×92%)"),
            .width = 60,
            .height = 92,
            .percentage = true,
            .position = QStringLiteral("center"),
            .shortcut = QStringLiteral("Meta+Alt+5"),
        },
    };
}

QJsonArray DesktopGridIO::resizePresetsToJson(const QVector<WindowResizePreset>& presets) {
    QJsonArray arr;
    for (const WindowResizePreset& p : presets) {
        arr.append(QJsonObject{
            {QStringLiteral("id"), p.id},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("width"), p.width},
            {QStringLiteral("height"), p.height},
            {QStringLiteral("percentage"), p.percentage},
            {QStringLiteral("position"), p.position},
            {QStringLiteral("shortcut"), p.shortcut},
        });
    }
    return arr;
}

QVector<WindowResizePreset> DesktopGridIO::resizePresetsFromJson(const QJsonArray& arr) {
    QVector<WindowResizePreset> out;
    for (const auto& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        WindowResizePreset p;
        p.id = obj.value(QStringLiteral("id")).toString().trimmed();
        if (p.id.isEmpty()) {
            p.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        p.name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (p.name.isEmpty()) {
            continue;
        }
        p.percentage = obj.value(QStringLiteral("percentage")).toBool(false);
        p.width = p.percentage ? std::clamp(obj.value(QStringLiteral("width")).toInt(50), 10, 100)
                               : std::clamp(obj.value(QStringLiteral("width")).toInt(1280), 200, 7680);
        p.height = p.percentage ? std::clamp(obj.value(QStringLiteral("height")).toInt(80), 10, 100)
                                : std::clamp(obj.value(QStringLiteral("height")).toInt(720), 200, 4320);
        p.position = obj.value(QStringLiteral("position")).toString(QStringLiteral("center")).trimmed();
        if (p.position.isEmpty()) {
            p.position = QStringLiteral("center");
        }
        p.shortcut = obj.value(QStringLiteral("shortcut")).toString().trimmed();
        out.push_back(std::move(p));
    }
    return out;
}

QVector<WindowResizePreset> DesktopGridIO::loadResizePresets(const QString& presetsPath) {
    if (presetsPath.isEmpty() || !QFileInfo::exists(presetsPath)) {
        return builtInResizePresets();
    }
    QFile f(presetsPath);
    if (!f.open(QIODevice::ReadOnly)) {
        return builtInResizePresets();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        return builtInResizePresets();
    }
    return resizePresetsFromJson(doc.object().value(QStringLiteral("presets")).toArray());
}

bool DesktopGridIO::saveResizePresets(const QString& presetsPath, const QVector<WindowResizePreset>& presets,
                                      QString* errorOut) {
    const QJsonDocument doc(QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("presets"), resizePresetsToJson(presets)},
    });
    return writeWholeFile(presetsPath, doc.toJson(), errorOut);
}

QString DesktopGridIO::generateResizeKWinScript(const QVector<WindowResizePreset>& presets) {
    return QStringLiteral(R"JS(// Managed by PlasmaQoL Easy Window Resize. Do not edit manually.
const presets = %1;

%2

function applyResizePreset(preset) {
    const win = workspace.activeWindow;
    if (!makeResizable(win)) {
        return;
    }
    const area = workspace.clientArea(KWin.MaximizeArea, win);
    const wanted = function(size, whole) { return preset.percentage ? Math.round(whole * size / 100) : size; };
    const width = Math.min(area.width, wanted(preset.width, area.width));
    const height = Math.min(area.height, wanted(preset.height, area.height));

    const roomX = area.width - width;
    const roomY = area.height - height;
    const old = win.frameGeometry;
    // How far along the free room the window goes; "keep" only moves it back onto the screen
    const spot = {
        'center': [0.5, 0.5], 'left': [0, 0.5], 'right': [1, 0.5],
        'top-left': [0, 0], 'top-right': [1, 0], 'bottom-left': [0, 1], 'bottom-right': [1, 1],
    }[preset.position];
    win.frameGeometry = {
        x: spot ? area.x + Math.round(roomX * spot[0]) : Math.max(area.x, Math.min(old.x, area.x + roomX)),
        y: spot ? area.y + Math.round(roomY * spot[1]) : Math.max(area.y, Math.min(old.y, area.y + roomY)),
        width: width,
        height: height,
    };
}

for (const preset of presets) {
    registerShortcut('PlasmaQoL_Resize_' + preset.id, 'PlasmaQoL Resize: ' + preset.name, preset.shortcut, function() {
        applyResizePreset(preset);
    });
}
)JS")
        .arg(QString::fromUtf8(QJsonDocument(resizePresetsToJson(presets)).toJson(QJsonDocument::Compact)),
             QLatin1StringView(kMakeResizable));
}

bool DesktopGridIO::installResizeKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                            const QVector<WindowResizePreset>& presets, QString* errorOut) {
    const KWinPackage package{
        .id = QLatin1StringView(kResizeScriptPluginId),
        .name = QStringLiteral("PlasmaQoL Easy Window Resize"),
        .description = QStringLiteral("Resize and position the active window using custom PlasmaQoL hotkey presets"),
        .mainFile = QStringLiteral("code/main.js"),
    };
    return package.install(kwinScriptsDir, generateResizeKWinScript(presets).toUtf8(), errorOut) &&
           package.setEnabled(kwinRcPath, !presets.isEmpty(), errorOut);
}

DesktopViewportSettings DesktopGridIO::readViewportSettings(const QString& kwinRcPath,
                                                            const QString& desktopBarConfigPath) {
    DesktopViewportSettings s;
    if (!kwinRcPath.isEmpty() && QFileInfo::exists(kwinRcPath)) {
        const KConfig cfg(kwinRcPath, KConfig::SimpleConfig);

        const KConfigGroup overview = cfg.group(QStringLiteral("Effect-overview"));
        s.overviewLayoutMode = std::clamp(overview.readEntry(QStringLiteral("LayoutMode"), 1), 0, 2);
        s.overviewIgnoreMinimized = overview.readEntry(QStringLiteral("IgnoreMinimized"), false);
        const QString edgeStr = overview.readEntry(QStringLiteral("BorderActivate"), QStringLiteral("7")).trimmed();
        if (edgeStr.isEmpty() || edgeStr == QLatin1StringView("9") || edgeStr == QLatin1StringView("-1")) {
            s.overviewScreenEdge = -1;
        } else {
            bool ok = false;
            const int parsed = edgeStr.section(QLatin1Char(','), 0, 0).toInt(&ok);
            s.overviewScreenEdge = (ok && parsed >= 0 && parsed <= 7) ? parsed : -1;
        }

        s.desktopsPerMonitor =
            cfg.group(QStringLiteral("Windows")).readEntry(QStringLiteral("PerOutputVirtualDesktops"), false);

        const KConfigGroup plugins = cfg.group(QStringLiteral("Plugins"));
        const bool slideOn = plugins.readEntry(QStringLiteral("slideEnabled"), true);
        const bool fadeOn = plugins.readEntry(QStringLiteral("fadedesktopEnabled"), false);
        const bool cubeOn = plugins.readEntry(QStringLiteral("cubeEnabled"), false);
        if (cubeOn) {
            s.switchAnimation = QStringLiteral("cube");
        } else if (fadeOn) {
            s.switchAnimation = QStringLiteral("fade");
        } else if (slideOn) {
            s.switchAnimation = QStringLiteral("slide");
        } else {
            s.switchAnimation = QStringLiteral("none");
        }

        const KConfigGroup slide = cfg.group(QStringLiteral("Effect-slide"));
        s.slideHorizontalGap =
            std::clamp(slide.readEntry(QStringLiteral("HorizontalGap"), s.slideHorizontalGap), 0, kMaxSlideGap);
        s.slideVerticalGap =
            std::clamp(slide.readEntry(QStringLiteral("VerticalGap"), s.slideVerticalGap), 0, kMaxSlideGap);
        s.slideBackground = slide.readEntry(QStringLiteral("SlideBackground"), s.slideBackground);

        s.osdEnabled = plugins.readEntry(QStringLiteral("desktopchangeosdEnabled"), s.osdEnabled);
        const KConfigGroup osd = cfg.group(QStringLiteral("Script-desktopchangeosd"));
        s.osdDurationMs = std::clamp(osd.readEntry(QStringLiteral("PopupHideDelay"), 1000), 250, 4000);
        s.osdTextOnly = osd.readEntry(QStringLiteral("TextOnly"), false);

        const KConfigGroup tabBox = cfg.group(QStringLiteral("TabBox"));
        s.tabBoxLayout = tabBox.readEntry(QStringLiteral("LayoutName"), QStringLiteral("thumbnail_grid")).trimmed();
        if (s.tabBoxLayout.isEmpty()) {
            s.tabBoxLayout = QStringLiteral("thumbnail_grid");
        }
        s.tabBoxCurrentDesktopOnly = tabBox.readEntry(QStringLiteral("DesktopMode"), 1) == 1;
        s.tabBoxCurrentScreenOnly = tabBox.readEntry(QStringLiteral("MultiScreenMode"), 0) == 1;
        s.tabBoxOneWindowPerApp = tabBox.readEntry(QStringLiteral("ApplicationsMode"), 0) == 1;
        s.tabBoxHighlightWindows = tabBox.readEntry(QStringLiteral("HighlightWindows"), true);
        s.tabBoxShowDesktop = tabBox.readEntry(QStringLiteral("ShowDesktopMode"), 0) == 1;
        s.tabBoxDelayMs = std::clamp(tabBox.readEntry(QStringLiteral("DelayTime"), 90), 0, 500);
        s.tabBoxSwitchingMode = std::clamp(tabBox.readEntry(QStringLiteral("SwitchingMode"), 0), 0, 1);
        s.tabBoxOrderMinimized = std::clamp(tabBox.readEntry(QStringLiteral("OrderMinimizedMode"), 0), 0, 1);

        const KConfigGroup tabBoxAlt = cfg.group(QStringLiteral("TabBoxAlternative"));
        s.tabBoxAltLayout = tabBoxAlt.readEntry(QStringLiteral("LayoutName"), s.tabBoxAltLayout).trimmed();
        if (s.tabBoxAltLayout.isEmpty()) {
            s.tabBoxAltLayout = QStringLiteral("thumbnail_grid");
        }
        s.tabBoxAltCurrentDesktopOnly = tabBoxAlt.readEntry(QStringLiteral("DesktopMode"), 1) == 1;
        s.tabBoxAltOneWindowPerApp = tabBoxAlt.readEntry(QStringLiteral("ApplicationsMode"), 0) == 1;
        s.tabBoxAltSwitchingMode = std::clamp(tabBoxAlt.readEntry(QStringLiteral("SwitchingMode"), 0), 0, 1);

        const KConfigGroup windows = cfg.group(QStringLiteral("Windows"));
        s.electricBorderTiling = windows.readEntry(QStringLiteral("ElectricBorderTiling"), true);
    }

    if (!desktopBarConfigPath.isEmpty() && QFileInfo::exists(desktopBarConfigPath)) {
        QFile f(desktopBarConfigPath);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QJsonObject obj = doc.object();
                const QString edge = obj.value(QStringLiteral("edge")).toString().trimmed().toLower();
                if (edge == QLatin1StringView("top") || edge == QLatin1StringView("bottom") ||
                    edge == QLatin1StringView("left") || edge == QLatin1StringView("right")) {
                    s.desktopBarEdge = edge;
                }
                const QString snapMode = obj.value(QStringLiteral("easySnapMode")).toString().trimmed().toLower();
                if (snapMode == QLatin1StringView("off") || snapMode == QLatin1StringView("top-bar") ||
                    snapMode == QLatin1StringView("overlay")) {
                    s.easySnapMode = snapMode;
                }
                const QString style = obj.value(QStringLiteral("tabBoxCustomStyle")).toString().trimmed().toLower();
                if (style == QLatin1StringView("grid") || style == QLatin1StringView("list") ||
                    style == QLatin1StringView("dock")) {
                    s.tabBoxCustomStyle = style;
                }
                const QString pos = obj.value(QStringLiteral("tabBoxCustomPosition")).toString().trimmed().toLower();
                if (pos == QLatin1StringView("center") || pos == QLatin1StringView("top") ||
                    pos == QLatin1StringView("bottom") || pos == QLatin1StringView("left") ||
                    pos == QLatin1StringView("right")) {
                    s.tabBoxCustomPosition = pos;
                }
                s.tabBoxCustomThumbWidth =
                    std::clamp(obj.value(QStringLiteral("tabBoxCustomThumbWidth")).toInt(240), 160, 340);
                s.tabBoxCustomShowNumbers = obj.value(QStringLiteral("tabBoxCustomShowNumbers")).toBool(true);
                s.tabBoxCustomShowClose = obj.value(QStringLiteral("tabBoxCustomShowClose")).toBool(true);
                s.tabBoxCustomDimMinimized = obj.value(QStringLiteral("tabBoxCustomDimMinimized")).toBool(true);
            }
        }
    }
    return s;
}

bool DesktopGridIO::writeViewportSettings(const QString& kwinRcPath, const QString& desktopBarConfigPath,
                                          const DesktopViewportSettings& settings, QString* errorOut) {
    if (kwinRcPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No kwinrc path configured.");
        }
        return false;
    }

    const QFileInfo fi(kwinRcPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create configuration directory %1.", fi.absolutePath());
        }
        return false;
    }

    // Write only what differs from the file, so untouched settings keep following Plasma's defaults.
    const DesktopViewportSettings old = readViewportSettings(kwinRcPath, desktopBarConfigPath);
    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    const auto put = [&cfg](const QString& group, const char* key, const auto& before, const auto& after) {
        if (before != after) {
            cfg.group(group).writeEntry(key, after);
        }
    };
    const auto flag = [](bool on) { return on ? 1 : 0; };
    const auto layoutOrDefault = [](const QString& name) {
        return name.trimmed().isEmpty() ? QStringLiteral("thumbnail_grid") : name.trimmed();
    };

    const QString overview = QStringLiteral("Effect-overview");
    put(overview, "LayoutMode", old.overviewLayoutMode, std::clamp(settings.overviewLayoutMode, 0, 2));
    put(overview, "IgnoreMinimized", old.overviewIgnoreMinimized, settings.overviewIgnoreMinimized);
    const auto edgeCode = [](int edge) { return edge >= 0 && edge <= 7 ? edge : 9; }; // 9 = ElectricNone
    put(overview, "BorderActivate", edgeCode(old.overviewScreenEdge), edgeCode(settings.overviewScreenEdge));

    put(QStringLiteral("Windows"), "PerOutputVirtualDesktops", old.desktopsPerMonitor, settings.desktopsPerMonitor);

    if (old.switchAnimation != settings.switchAnimation) {
        KConfigGroup plugins = cfg.group(QStringLiteral("Plugins"));
        plugins.writeEntry("slideEnabled", settings.switchAnimation == QLatin1StringView("slide"));
        plugins.writeEntry("fadedesktopEnabled", settings.switchAnimation == QLatin1StringView("fade"));
        plugins.writeEntry("cubeEnabled", settings.switchAnimation == QLatin1StringView("cube"));
    }
    put(QStringLiteral("Plugins"), "desktopchangeosdEnabled", old.osdEnabled, settings.osdEnabled);

    const QString slide = QStringLiteral("Effect-slide");
    put(slide, "HorizontalGap", old.slideHorizontalGap, std::clamp(settings.slideHorizontalGap, 0, kMaxSlideGap));
    put(slide, "VerticalGap", old.slideVerticalGap, std::clamp(settings.slideVerticalGap, 0, kMaxSlideGap));
    put(slide, "SlideBackground", old.slideBackground, settings.slideBackground);

    const QString osd = QStringLiteral("Script-desktopchangeosd");
    put(osd, "PopupHideDelay", old.osdDurationMs, std::clamp(settings.osdDurationMs, 250, 4000));
    put(osd, "TextOnly", old.osdTextOnly, settings.osdTextOnly);

    const QString tabBox = QStringLiteral("TabBox");
    put(tabBox, "LayoutName", old.tabBoxLayout, layoutOrDefault(settings.tabBoxLayout));
    put(tabBox, "DesktopMode", flag(old.tabBoxCurrentDesktopOnly), flag(settings.tabBoxCurrentDesktopOnly));
    put(tabBox, "MultiScreenMode", flag(old.tabBoxCurrentScreenOnly), flag(settings.tabBoxCurrentScreenOnly));
    put(tabBox, "ApplicationsMode", flag(old.tabBoxOneWindowPerApp), flag(settings.tabBoxOneWindowPerApp));
    put(tabBox, "HighlightWindows", old.tabBoxHighlightWindows, settings.tabBoxHighlightWindows);
    put(tabBox, "ShowDesktopMode", flag(old.tabBoxShowDesktop), flag(settings.tabBoxShowDesktop));
    put(tabBox, "DelayTime", old.tabBoxDelayMs, std::clamp(settings.tabBoxDelayMs, 0, 500));
    put(tabBox, "SwitchingMode", old.tabBoxSwitchingMode, std::clamp(settings.tabBoxSwitchingMode, 0, 1));
    put(tabBox, "OrderMinimizedMode", old.tabBoxOrderMinimized, std::clamp(settings.tabBoxOrderMinimized, 0, 1));

    const QString tabBoxAlt = QStringLiteral("TabBoxAlternative");
    put(tabBoxAlt, "LayoutName", old.tabBoxAltLayout, layoutOrDefault(settings.tabBoxAltLayout));
    put(tabBoxAlt, "DesktopMode", flag(old.tabBoxAltCurrentDesktopOnly), flag(settings.tabBoxAltCurrentDesktopOnly));
    put(tabBoxAlt, "ApplicationsMode", flag(old.tabBoxAltOneWindowPerApp), flag(settings.tabBoxAltOneWindowPerApp));
    put(tabBoxAlt, "SwitchingMode", old.tabBoxAltSwitchingMode, std::clamp(settings.tabBoxAltSwitchingMode, 0, 1));

    put(QStringLiteral("Windows"), "ElectricBorderTiling", old.electricBorderTiling, settings.electricBorderTiling);

    if (!saveSettings(cfg, errorOut)) {
        return false;
    }

    if (!desktopBarConfigPath.isEmpty()) {
        const QJsonDocument doc(QJsonObject{
            {QStringLiteral("schemaVersion"), 1},
            {QStringLiteral("edge"), settings.desktopBarEdge},
            {QStringLiteral("easySnapMode"), settings.easySnapMode},
            {QStringLiteral("tabBoxCustomStyle"), settings.tabBoxCustomStyle},
            {QStringLiteral("tabBoxCustomPosition"), settings.tabBoxCustomPosition},
            {QStringLiteral("tabBoxCustomThumbWidth"), settings.tabBoxCustomThumbWidth},
            {QStringLiteral("tabBoxCustomShowNumbers"), settings.tabBoxCustomShowNumbers},
            {QStringLiteral("tabBoxCustomShowClose"), settings.tabBoxCustomShowClose},
            {QStringLiteral("tabBoxCustomDimMinimized"), settings.tabBoxCustomDimMinimized},
        });
        return writeWholeFile(desktopBarConfigPath, doc.toJson(), errorOut);
    }

    return true;
}

QJsonArray DesktopGridIO::customSnapLayoutsToJson(const QVector<CustomSnapLayout>& layouts) {
    QJsonArray arr;
    for (const CustomSnapLayout& l : layouts) {
        arr.append(QJsonObject{
            {QStringLiteral("id"), l.id},
            {QStringLiteral("name"), l.name},
            {QStringLiteral("tilesJson"), l.tilesJson},
            {QStringLiteral("zoneShortcuts"), QJsonArray::fromStringList(l.zoneShortcuts)},
        });
    }
    return arr;
}

QVector<CustomSnapLayout> DesktopGridIO::customSnapLayoutsFromJson(const QJsonArray& arr) {
    QVector<CustomSnapLayout> out;
    for (const auto& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        CustomSnapLayout layout;
        layout.id = obj.value(QStringLiteral("id")).toString().trimmed();
        if (layout.id.isEmpty()) {
            layout.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        layout.name = obj.value(QStringLiteral("name")).toString().trimmed();
        layout.tilesJson = obj.value(QStringLiteral("tilesJson")).toString().trimmed();
        if (layout.name.isEmpty() || layout.tilesJson.isEmpty()) {
            continue;
        }
        for (const auto& sVal : obj.value(QStringLiteral("zoneShortcuts")).toArray()) {
            layout.zoneShortcuts.append(sVal.toString().trimmed());
        }
        out.push_back(std::move(layout));
    }
    return out;
}

QVector<CustomSnapLayout> DesktopGridIO::loadCustomSnapLayouts(const QString& layoutsPath) {
    QFile f(layoutsPath);
    if (layoutsPath.isEmpty() || !f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    return customSnapLayoutsFromJson(doc.object().value(QStringLiteral("layouts")).toArray());
}

bool DesktopGridIO::saveCustomSnapLayouts(const QString& layoutsPath, const QVector<CustomSnapLayout>& layouts,
                                          QString* errorOut) {
    const QJsonDocument doc(QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("layouts"), customSnapLayoutsToJson(layouts)},
    });
    return writeWholeFile(layoutsPath, doc.toJson(), errorOut);
}

QVector<SnapZoneRect> DesktopGridIO::flattenSnapZones(const QString& tilesJson) {
    QVector<SnapZoneRect> zones;
    TileNode root;
    if (parseTiles(tilesJson, TileUnits::Designer, root)) {
        collectLeafZones(root, zones);
    }
    return zones;
}

QJsonArray DesktopGridIO::snapAssignmentsToJson(const QVector<SnapAssignment>& assignments) {
    QJsonArray arr;
    for (const SnapAssignment& a : assignments) {
        arr.append(QJsonObject{
            {QStringLiteral("output"), a.output},
            {QStringLiteral("desktop"), a.desktopId},
            {QStringLiteral("tilesJson"), a.tilesJson},
            {QStringLiteral("zoneShortcuts"), QJsonArray::fromStringList(a.zoneShortcuts)},
        });
    }
    return arr;
}

QVector<SnapAssignment> DesktopGridIO::snapAssignmentsFromJson(const QJsonArray& arr) {
    QVector<SnapAssignment> out;
    for (const auto& val : arr) {
        const QJsonObject obj = val.toObject();
        SnapAssignment a;
        a.output = obj.value(QStringLiteral("output")).toString().trimmed();
        a.desktopId = obj.value(QStringLiteral("desktop")).toString().trimmed();
        a.tilesJson = obj.value(QStringLiteral("tilesJson")).toString().trimmed();
        for (const auto& key : obj.value(QStringLiteral("zoneShortcuts")).toArray()) {
            a.zoneShortcuts.append(key.toString().trimmed());
        }
        if (!flattenSnapZones(a.tilesJson).isEmpty()) {
            out.append(a);
        }
    }
    return out;
}

QVector<SnapAssignment> DesktopGridIO::loadSnapAssignments(const QString& path) {
    QFile f(path);
    if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    return snapAssignmentsFromJson(doc.object().value(QStringLiteral("assignments")).toArray());
}

bool DesktopGridIO::saveSnapAssignments(const QString& path, const QVector<SnapAssignment>& assignments,
                                        QString* errorOut) {
    const QJsonDocument doc(QJsonObject{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("assignments"), snapAssignmentsToJson(assignments)},
    });
    return writeWholeFile(path, doc.toJson(), errorOut);
}

void DesktopGridIO::recordSnapAssignment(QVector<SnapAssignment>& assignments, const SnapAssignment& added) {
    assignments.removeIf([&added](const SnapAssignment& old) {
        return (added.output.isEmpty() || added.output == old.output) &&
               (added.desktopId.isEmpty() || added.desktopId == old.desktopId);
    });
    assignments.append(added);
}

QString DesktopGridIO::generateSnapZonesKWinScript(const QVector<SnapAssignment>& assignments, int padding) {
    return QStringLiteral(R"JS(// Managed by PlasmaQoL Quick Tiling & Snap Zones. Do not edit manually.
const layouts = %1;
const pad = %2;

%3

function zoneForKey(screen, key) {
    const matches = matchingLayouts(screen);
    // A layout without hotkeys of its own borrows them, zone by zone, from the next matching layout.
    const owner = matches.find(function(l) { return l.keys.some(function(k) { return k !== ''; }); });
    const zone = owner ? owner.keys.indexOf(key) : -1;
    return zone >= 0 && zone < matches[0].zones.length ? matches[0].zones[zone] : null;
}

function snapActiveWindow(key) {
    const win = workspace.activeWindow;
    const zone = win ? zoneForKey(win.output, key) : null;
    if (zone) {
        placeInZone(win, zone, win.output);
    }
}

const keys = new Set([].concat(...layouts.map(function(l) { return l.keys; })));
keys.delete('');
keys.forEach(function(key) {
    registerShortcut('PlasmaQoL_SnapZone_' + key, 'PlasmaQoL Snap to Zone (' + key + ')', key, function() {
        snapActiveWindow(key);
    });
});
)JS")
        .arg(assignmentsToScript(assignments), QString::number(std::clamp(padding, 0, kMaxPadding)),
             zoneFunctions(QStringLiteral("workspace")));
}

bool DesktopGridIO::installSnapZonesKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                               const QVector<SnapAssignment>& assignments, int padding,
                                               QString* errorOut) {
    const KWinPackage package{
        .id = QLatin1StringView(kSnapZonesScriptPluginId),
        .name = QStringLiteral("PlasmaQoL Snap Zone Hotkeys"),
        .description =
            QStringLiteral("Snap the active window directly into custom PlasmaQoL snap zones via global hotkeys"),
        .mainFile = QStringLiteral("code/main.js"),
    };
    const bool hasKeys = std::ranges::any_of(assignments, &SnapAssignment::hasShortcuts);
    return package.install(kwinScriptsDir, generateSnapZonesKWinScript(assignments, padding).toUtf8(), errorOut) &&
           package.setEnabled(kwinRcPath, hasKeys, errorOut);
}

QString DesktopGridIO::generateEasySnapKWinQml(const QVector<SnapAssignment>& assignments, const QString& mode,
                                               int padding) {
    const QString cleanMode =
        (mode == QLatin1StringView("overlay")) ? QStringLiteral("overlay") : QStringLiteral("top-bar");

    return QStringLiteral(R"QML(// Managed by PlasmaQoL Easy Snap (Drag without Shift). Do not edit manually.
import QtQuick
import QtQuick.Window as QtWindow // org.kde.kwin has a "Window" type of its own
import org.kde.kirigami as Kirigami
import org.kde.kwin

Item {
    id: root

    readonly property var layouts: %1
    readonly property string snapMode: "%2"
    readonly property int pad: %3
    readonly property int barWidth: 336
    readonly property int barHeight: 100

    property var zones: []
    property var screen: null // the one under the cursor; the middle of the window may still be on another
    property var draggingWin: null
    property var dragStart: null
    property bool cancelled: false
    property rect activeArea: Qt.rect(0, 0, 1920, 1080)
    property bool overlayVisible: false
    property int hoveredZoneIndex: -1

    %4

    function attachWindow(win) {
        if (!win || !win.normalWindow || win.specialWindow) return
        // These outlive the script when it is replaced; "root" is null from then on.
        win.interactiveMoveResizeStarted.connect(function() {
            if (root && win.move) root.startDrag(win)
        })
        win.maximizedAboutToChange.connect(function(mode) {
            // Esc maximizes the window again before the drag counts as finished
            if (root && root.draggingWin === win && !win.move && mode !== 0 && mode === root.dragStart.maximized) {
                root.cancelled = true
            }
        })
        win.interactiveMoveResizeFinished.connect(function() {
            if (root && root.draggingWin === win) root.finishDrag(win)
        })
    }

    function startDrag(win) {
        const cursor = Workspace.cursorPos
        dragStart = {
            x: win.frameGeometry.x, y: win.frameGeometry.y, maximized: win.maximizeMode, tile: win.tile,
            cursorX: cursor.x, cursorY: cursor.y,
        }
        cancelled = false
        hoveredZoneIndex = -1
        overlayVisible = false
        draggingWin = win
        pollTimer.start()
    }

    function finishDrag(win) {
        pollTimer.stop()
        if (overlayVisible) trackCursor() // it may have moved on since the last look
        const zone = hoveredZoneIndex >= 0 ? zones[hoveredZoneIndex] : null
        const backInPlace = win.frameGeometry.x === dragStart.x && win.frameGeometry.y === dragStart.y
        const backInTile = !!dragStart.tile && win.tile === dragStart.tile
        draggingWin = null
        overlayVisible = false
        hoveredZoneIndex = -1
        if (zone && !cancelled && !backInPlace && !backInTile) placeInZone(win, zone, screen)
    }

    function zoneAt(cursor, x, y, width, height) {
        return zones.findIndex(function(z) {
            return cursor.x >= x + z.x * width && cursor.x <= x + (z.x + z.w) * width
                && cursor.y >= y + z.y * height && cursor.y <= y + (z.y + z.h) * height
        })
    }

    function trackCursor() {
        const c = Workspace.cursorPos
        screen = Workspace.screenAt(c)
        const area = Workspace.clientArea(KWin.MaximizeArea, screen, desktopOn(screen))
        const layout = matchingLayouts(screen)[0]
        const found = layout ? layout.zones : []
        activeArea = area
        if (zones !== found) zones = found

        if (snapMode === "top-bar") {
            overlayVisible = zones.length > 0 && c.y <= area.y + (overlayVisible ? 150 : 44)
            hoveredZoneIndex = overlayVisible
                ? zoneAt(c, area.x + Math.round((area.width - barWidth) / 2) + 10, area.y + 24, barWidth - 20, barHeight - 20)
                : -1
        } else {
            const moved = Math.hypot(c.x - dragStart.cursorX, c.y - dragStart.cursorY)
            overlayVisible = zones.length > 0 && (overlayVisible || moved >= 20)
            hoveredZoneIndex = overlayVisible ? zoneAt(c, area.x, area.y, area.width, area.height) : -1
        }
    }

    Component.onCompleted: {
        for (const win of Workspace.windows) attachWindow(win)
    }

    Connections {
        target: Workspace
        function onWindowAdded(win) {
            root.attachWindow(win)
        }
    }

    Timer {
        id: pollTimer
        interval: 30
        repeat: true
        onTriggered: {
            if (root.draggingWin) {
                root.trackCursor()
            } else { // closed in the middle of the drag
                stop()
                root.overlayVisible = false
            }
        }
    }

    // The windows come from Instantiators, because Qt never shows a window whose parent is an item without a window.

    // Translucent target zone preview / full-screen overlay
    Instantiator {
        active: root.overlayVisible && (root.snapMode === "overlay" || root.hoveredZoneIndex >= 0)
        delegate: QtWindow.Window {
            id: fullOverlay
            visible: true
            flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.X11BypassWindowManagerHint | Qt.WindowTransparentForInput
            color: "transparent"
            x: root.activeArea.x
            y: root.activeArea.y
            width: root.activeArea.width
            height: root.activeArea.height

            Repeater {
                model: root.zones
                delegate: Rectangle {
                    required property var modelData
                    required property int index
                    readonly property bool isHit: root.hoveredZoneIndex === index
                    visible: root.snapMode === "overlay" || isHit
                    readonly property var place: root.zoneRect({ x: 0, y: 0, width: fullOverlay.width, height: fullOverlay.height }, modelData)
                    x: place.x
                    y: place.y
                    width: place.width
                    height: place.height
                    radius: 10
                    color: isHit
                        ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.24)
                        : Qt.rgba(0.12, 0.14, 0.18, 0.26)
                    border.width: isHit ? 3 : 2
                    border.color: isHit
                        ? Kirigami.Theme.highlightColor
                        : Qt.rgba(1, 1, 1, 0.35)

                    Text {
                        anchors.centerIn: parent
                        text: String(modelData.index)
                        font.pixelSize: 28
                        font.bold: true
                        color: isHit ? "#ffffff" : Qt.rgba(1, 1, 1, 0.72)
                    }
                }
            }
        }
    }

    // Top-Edge Drop Bar (Windows 11 Snap Layouts style)
    Instantiator {
        active: root.overlayVisible && root.snapMode === "top-bar"
        delegate: QtWindow.Window {
            id: topBarOverlay
            visible: true
            flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.X11BypassWindowManagerHint | Qt.WindowTransparentForInput
            color: "transparent"
            width: root.barWidth
            height: root.barHeight
            x: root.activeArea.x + Math.round((root.activeArea.width - width) / 2)
            y: root.activeArea.y + 14

            Rectangle {
                anchors.fill: parent
                radius: 12
                color: Qt.rgba(0.1, 0.11, 0.14, 0.9)
                border.width: 1
                border.color: Qt.rgba(1, 1, 1, 0.22)

                Item {
                    anchors.fill: parent
                    anchors.margins: 10

                    Repeater {
                        model: root.zones
                        delegate: Rectangle {
                            required property var modelData
                            required property int index
                            readonly property bool isHit: root.hoveredZoneIndex === index
                            x: Math.round(modelData.x * parent.width) + 2
                            y: Math.round(modelData.y * parent.height) + 2
                            width: Math.max(16, Math.round(modelData.w * parent.width) - 4)
                            height: Math.max(16, Math.round(modelData.h * parent.height) - 4)
                            radius: 6
                            color: isHit
                                ? Qt.rgba(Kirigami.Theme.highlightColor.r, Kirigami.Theme.highlightColor.g, Kirigami.Theme.highlightColor.b, 0.55)
                                : Qt.rgba(1, 1, 1, 0.12)
                            border.width: isHit ? 2 : 1
                            border.color: isHit ? Kirigami.Theme.highlightColor : Qt.rgba(1, 1, 1, 0.3)

                            Text {
                                anchors.centerIn: parent
                                text: String(modelData.index)
                                font.pixelSize: 13
                                font.bold: true
                                color: "#ffffff"
                            }
                        }
                    }
                }
            }
        }
    }
}
)QML")
        .arg(assignmentsToScript(assignments), cleanMode, QString::number(std::clamp(padding, 0, kMaxPadding)),
             zoneFunctions(QStringLiteral("Workspace")));
}

bool DesktopGridIO::installEasySnapKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                              const QVector<SnapAssignment>& assignments, const QString& mode,
                                              int padding, QString* errorOut) {
    const KWinPackage package{
        .id = QLatin1StringView(kEasySnapScriptPluginId),
        .name = QStringLiteral("PlasmaQoL Easy Snap"),
        .description = QStringLiteral("Snap windows into custom PlasmaQoL zones by dragging without holding Shift"),
        .mainFile = QStringLiteral("ui/main.qml"),
    };
    const bool enabled =
        (mode == QLatin1StringView("top-bar") || mode == QLatin1StringView("overlay")) && !assignments.isEmpty();
    return package.install(kwinScriptsDir, generateEasySnapKWinQml(assignments, mode, padding).toUtf8(), errorOut) &&
           package.setEnabled(kwinRcPath, enabled, errorOut);
}

bool DesktopGridIO::installCustomTabBoxTheme(const QString& kwinTabBoxDir, const DesktopViewportSettings& settings,
                                             QString* errorOut) {
    const QString root = QDir(kwinTabBoxDir).filePath(QLatin1StringView(kCustomTabBoxThemeId));
    const auto flag = [](bool on) { return on ? QStringLiteral("true") : QStringLiteral("false"); };
    const QString design = QStringLiteral("[Switcher]\nstyle=%1\nposition=%2\nthumbnailWidth=%3\nshowNumbers=%4\n"
                                          "showClose=%5\ndimMinimized=%6\n")
                               .arg(settings.tabBoxCustomStyle, settings.tabBoxCustomPosition,
                                    QString::number(std::clamp(settings.tabBoxCustomThumbWidth, 160, 340)),
                                    flag(settings.tabBoxCustomShowNumbers), flag(settings.tabBoxCustomShowClose),
                                    flag(settings.tabBoxCustomDimMinimized));
    return installFolder(QStringLiteral(":/plasmaqol/switcher"), root, errorOut) &&
           writeWholeFile(root + QStringLiteral("/contents/settings.ini"), design.toUtf8(), errorOut);
}

} // namespace PlasmaQoL
