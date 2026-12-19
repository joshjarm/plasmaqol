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

} // namespace PlasmaQoL
