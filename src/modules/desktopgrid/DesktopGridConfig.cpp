// SPDX-License-Identifier: GPL-3.0-or-later

#include "DesktopGridConfig.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

QString canonicalJson(const QString& raw) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError) {
        return raw.trimmed();
    }
    return QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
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

QVector<TilingPreset> DesktopGridIO::builtInTilingPresets() {
    return {
        TilingPreset{
            .id = QStringLiteral("split-50-50"),
            .name = i18n("50 / 50 Split"),
            .subtitle = i18n("Two equal side-by-side columns"),
            .tilesJson = QStringLiteral(R"({"layoutDirection":"horizontal","tiles":[{"width":0.5},{"width":0.5}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("ultrawide-focus"),
            .name = i18n("Ultrawide Focus (25 / 50 / 25)"),
            .subtitle = i18n("Wide centered main column with two side wings"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"width":0.25},{"width":0.5},{"width":0.25}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("main-and-stack"),
            .name = i18n("Coding Main + Stack"),
            .subtitle = i18n("65% primary pane left, two stacked panes right"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"width":0.65},{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.35}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("three-columns"),
            .name = i18n("Three Equal Columns"),
            .subtitle = i18n("Balanced thirds across wide displays"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"width":0.3333},{"width":0.3334},{"width":0.3333}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("quad-2x2"),
            .name = i18n("2×2 Quadrant Grid"),
            .subtitle = i18n("Four equal corner snap zones"),
            .tilesJson = QStringLiteral(
                R"({"layoutDirection":"horizontal","tiles":[{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.5},{"layoutDirection":"vertical","tiles":[{"height":0.5},{"height":0.5}],"width":0.5}]})"),
        },
        TilingPreset{
            .id = QStringLiteral("wide-70-30"),
            .name = i18n("Wide Primary + Sidebar (70 / 30)"),
            .subtitle = i18n("Large workspace pane with a compact companion sidebar"),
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

QString DesktopGridIO::detectTilingPresetId(const QString& tilesJson) {
    if (tilesJson.trimmed().isEmpty()) {
        return QStringLiteral("ultrawide-focus");
    }
    const QString needle = canonicalJson(tilesJson);
    for (const TilingPreset& preset : builtInTilingPresets()) {
        if (canonicalJson(preset.tilesJson) == needle) {
            return preset.id;
        }
    }
    return QStringLiteral("custom");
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

    if (!cfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write %1.", kwinRcPath);
        }
        return false;
    }
    return true;
}

bool DesktopGridIO::applyTilingLayout(const QString& kwinRcPath, const QStringList& desktopIds,
                                      const QString& tilesJson, int padding, QString* errorOut) {
    if (kwinRcPath.isEmpty() || desktopIds.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No target desktops specified for tiling layout.");
        }
        return false;
    }

    QJsonParseError jsonErr;
    const QJsonDocument doc = QJsonDocument::fromJson(tilesJson.toUtf8(), &jsonErr);
    if (jsonErr.error != QJsonParseError::NoError || !doc.isObject()) {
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

    const QString compactTiles = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
    const int clampedPadding = std::clamp(padding, 0, kMaxPadding);

    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    KConfigGroup tilingRoot = cfg.group(QStringLiteral("Tiling"));

    for (const QString& desktopId : desktopIds) {
        if (desktopId.trimmed().isEmpty()) {
            continue;
        }
        KConfigGroup desktopGrp = tilingRoot.group(desktopId.trimmed());
        QStringList outputs = desktopGrp.groupList();
        if (!outputs.contains(QString())) {
            outputs.prepend(QString());
        }
        for (const QString& outputId : outputs) {
            KConfigGroup outGrp = desktopGrp.group(outputId);
            outGrp.writeEntry(QStringLiteral("padding"), clampedPadding);
            outGrp.writeEntry(QStringLiteral("tiles"), compactTiles);
        }
    }

    if (!cfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not save tiling configuration to %1.", kwinRcPath);
        }
        return false;
    }
    return true;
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
    if (profilesPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No profiles path configured.");
        }
        return false;
    }

    const QFileInfo fi(profilesPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create profiles directory %1.", fi.absolutePath());
        }
        return false;
    }

    const QByteArray payload = exportProfilesToJson(profiles);
    QFile f(profilesPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write profiles file: %1", f.errorString());
        }
        return false;
    }
    return true;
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
        result.errorMessage = i18n("This file is not a PlasmaQoL Desktop Grid profile export.");
        return result;
    }
    if (root.value(QStringLiteral("version")).toInt() != kSchemaVersion) {
        result.errorMessage = i18n("Unsupported Desktop Grid export version.");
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

    QVector<WindowResizePreset> out;
    const QJsonArray arr = doc.object().value(QStringLiteral("presets")).toArray();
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

bool DesktopGridIO::saveResizePresets(const QString& presetsPath, const QVector<WindowResizePreset>& presets,
                                      QString* errorOut) {
    if (presetsPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No resize presets path configured.");
        }
        return false;
    }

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

    const QFileInfo fi(presetsPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create directory %1.", fi.absolutePath());
        }
        return false;
    }

    const QByteArray payload = QJsonDocument(QJsonObject{
                                                 {QStringLiteral("schemaVersion"), 1},
                                                 {QStringLiteral("presets"), arr},
                                             })
                                   .toJson(QJsonDocument::Indented);
    QFile f(presetsPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write resize presets: %1", f.errorString());
        }
        return false;
    }
    return true;
}

QString DesktopGridIO::generateResizeKWinScript(const QVector<WindowResizePreset>& presets) {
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
    const QString presetsJson = QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));

    return QStringLiteral("// Managed by PlasmaQoL Easy Window Resize. Do not edit manually.\n"
                          "const presets = %1;\n"
                          "\n"
                          "function applyResizePreset(p) {\n"
                          "    const win = workspace.activeWindow;\n"
                          "    if (!win || !win.resizeable || win.specialWindow) {\n"
                          "        return;\n"
                          "    }\n"
                          "    if (win.fullScreen) {\n"
                          "        win.fullScreen = false;\n"
                          "    }\n"
                          "    win.setMaximize(false, false);\n"
                          "    const area = workspace.clientArea(KWin.MaximizeArea, win);\n"
                          "    const targetW = Math.min(area.width, p.percentage ? Math.round(area.width * p.width / "
                          "100) : p.width);\n"
                          "    const targetH = Math.min(area.height, p.percentage ? Math.round(area.height * p.height "
                          "/ 100) : p.height);\n"
                          "    let x = win.frameGeometry.x;\n"
                          "    let y = win.frameGeometry.y;\n"
                          "    if (p.position === 'center') {\n"
                          "        x = area.x + Math.round((area.width - targetW) / 2);\n"
                          "        y = area.y + Math.round((area.height - targetH) / 2);\n"
                          "    } else if (p.position === 'left') {\n"
                          "        x = area.x;\n"
                          "        y = area.y + Math.round((area.height - targetH) / 2);\n"
                          "    } else if (p.position === 'right') {\n"
                          "        x = area.x + area.width - targetW;\n"
                          "        y = area.y + Math.round((area.height - targetH) / 2);\n"
                          "    } else if (p.position === 'top-left') {\n"
                          "        x = area.x;\n"
                          "        y = area.y;\n"
                          "    } else if (p.position === 'top-right') {\n"
                          "        x = area.x + area.width - targetW;\n"
                          "        y = area.y;\n"
                          "    }\n"
                          "    x = Math.max(area.x, Math.min(x, area.x + area.width - targetW));\n"
                          "    y = Math.max(area.y, Math.min(y, area.y + area.height - targetH));\n"
                          "    win.frameGeometry = { x: x, y: y, width: targetW, height: targetH };\n"
                          "}\n"
                          "\n"
                          "for (let i = 0; i < presets.length; ++i) {\n"
                          "    const p = presets[i];\n"
                          "    registerShortcut('PlasmaQoL_Resize_' + p.id, 'PlasmaQoL Resize: ' + p.name, p.shortcut "
                          "|| '', function() {\n"
                          "        applyResizePreset(p);\n"
                          "    });\n"
                          "}\n")
        .arg(presetsJson);
}

bool DesktopGridIO::installResizeKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                            const QVector<WindowResizePreset>& presets, QString* errorOut) {
    if (kwinScriptsDir.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No KWin scripts directory configured.");
        }
        return false;
    }

    const QString scriptRoot = QDir(kwinScriptsDir).filePath(QString::fromLatin1(kResizeScriptPluginId));
    const QString codeDir = QDir(scriptRoot).filePath(QStringLiteral("contents/code"));
    if (!QDir().mkpath(codeDir)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create KWin script directory %1.", codeDir);
        }
        return false;
    }

    const QJsonObject metadata{
        {QStringLiteral("KPackageStructure"), QStringLiteral("KWin/Script")},
        {QStringLiteral("X-Plasma-API"), QStringLiteral("javascript")},
        {QStringLiteral("X-Plasma-MainScript"), QStringLiteral("code/main.js")},
        {QStringLiteral("KPlugin"),
         QJsonObject{
             {QStringLiteral("Id"), QString::fromLatin1(kResizeScriptPluginId)},
             {QStringLiteral("Name"), QStringLiteral("PlasmaQoL Easy Window Resize")},
             {QStringLiteral("Description"),
              QStringLiteral("Resize and position the active window using custom PlasmaQoL hotkey presets")},
             {QStringLiteral("Version"), QStringLiteral("1.0")},
             {QStringLiteral("License"), QStringLiteral("GPL-3.0-or-later")},
         }},
    };

    {
        QFile mf(QDir(scriptRoot).filePath(QStringLiteral("metadata.json")));
        const QByteArray bytes = QJsonDocument(metadata).toJson(QJsonDocument::Indented);
        if (!mf.open(QIODevice::WriteOnly | QIODevice::Truncate) || mf.write(bytes) != bytes.size()) {
            if (errorOut != nullptr) {
                *errorOut = i18n("Could not write KWin script metadata: %1", mf.errorString());
            }
            return false;
        }
    }

    {
        QFile js(QDir(codeDir).filePath(QStringLiteral("main.js")));
        const QByteArray bytes = generateResizeKWinScript(presets).toUtf8();
        if (!js.open(QIODevice::WriteOnly | QIODevice::Truncate) || js.write(bytes) != bytes.size()) {
            if (errorOut != nullptr) {
                *errorOut = i18n("Could not write KWin script code: %1", js.errorString());
            }
            return false;
        }
    }

    if (!kwinRcPath.isEmpty()) {
        KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
        KConfigGroup plugins = cfg.group(QStringLiteral("Plugins"));
        plugins.writeEntry(QStringLiteral("plasmaqol-easy-resizeEnabled"), !presets.isEmpty());
        cfg.sync();
    }

    return true;
}

} // namespace PlasmaQoL
