// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct VirtualDesktopItem {
    int position = 0; // 0-based index
    QString id;       // KWin desktop UUID
    QString name;     // Display name (e.g. "Workspace")
    bool isCurrent = false;
    QString tilingPresetId; // Matched preset id or "custom"
    int tilePadding = 4;
};

struct TilingPreset {
    QString id;
    QString name;
    QString subtitle;
    QString tilesJson;
};

struct DesktopGridProfile {
    QString id;
    QString name;
    int rows = 1;
    bool wrapAround = false;
    QStringList desktopNames;
    QString tilingPresetId = QStringLiteral("ultrawide-focus");
    int tilePadding = 4;
};

struct WindowResizePreset {
    QString id;
    QString name;
    int width = 1280;
    int height = 720;
    bool percentage = false;                     // false = px, true = % of monitor work area
    QString position = QStringLiteral("center"); // "center" | "keep" | "left" | "right" | "top-left" | "top-right"
    QString shortcut;                            // e.g. "Meta+Alt+1"
};

struct DesktopGridState {
    int rows = 1;
    bool wrapAround = false;
    QString currentDesktopId;
    QVector<VirtualDesktopItem> desktops;
    int tilePadding = 4;
    QString activeTilingPresetId = QStringLiteral("custom");
};

struct DesktopGridImportResult {
    bool ok = false;
    QString errorMessage;
    QVector<DesktopGridProfile> profiles;
};

class DesktopGridIO {
  public:
    static constexpr const char* kFormatId = "plasmaqol-desktopgrid-export";
    static constexpr int kSchemaVersion = 1;
    static constexpr int kMaxDesktops = 20;
    static constexpr int kMaxRows = 6;
    static constexpr int kMaxPadding = 24;

    /// Built-in Plasma 6 Quick Tiling layout presets.
    static QVector<TilingPreset> builtInTilingPresets();

    /// Look up a built-in preset by ID (empty tilesJson if not found).
    static QString tilesJsonForPreset(const QString& presetId);

    /// Detect whether a raw KWin `tiles=` JSON string matches one of the built-in presets.
    static QString detectTilingPresetId(const QString& tilesJson);

    /// Read virtual desktop grid & tiling state from kwinrc.
    static DesktopGridState readKWinConfig(const QString& kwinRcPath);

    /// Write [Desktops] and [Windows] RollOverDesktops directly to kwinrc (offline / non-DBus fallback).
    static bool writeDesktopsToKWinConfig(const QString& kwinRcPath, const DesktopGridState& state,
                                          QString* errorOut = nullptr);

    /// Apply a Plasma 6 tiling layout JSON & padding to the given desktop IDs in kwinrc ([Tiling][<id>][*]).
    static bool applyTilingLayout(const QString& kwinRcPath, const QStringList& desktopIds, const QString& tilesJson,
                                  int padding, QString* errorOut = nullptr);

    /// Load/save named Desktop Grid profiles from JSON storage.
    static QVector<DesktopGridProfile> loadProfiles(const QString& profilesPath);
    static bool saveProfiles(const QString& profilesPath, const QVector<DesktopGridProfile>& profiles,
                             QString* errorOut = nullptr);

    /// Portable JSON export/import for saved profiles.
    static QByteArray exportProfilesToJson(const QVector<DesktopGridProfile>& profiles);
    static DesktopGridImportResult parseProfilesJson(const QByteArray& jsonBytes);

    /// Easy Window Resize: custom window size presets bound to KWin 6 global hotkeys.
    static constexpr const char* kResizeScriptPluginId = "plasmaqol-easy-resize";
    static QVector<WindowResizePreset> builtInResizePresets();
    static QVector<WindowResizePreset> loadResizePresets(const QString& presetsPath);
    static bool saveResizePresets(const QString& presetsPath, const QVector<WindowResizePreset>& presets,
                                  QString* errorOut = nullptr);
    static QString generateResizeKWinScript(const QVector<WindowResizePreset>& presets);
    static bool installResizeKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                        const QVector<WindowResizePreset>& presets, QString* errorOut = nullptr);
};

} // namespace PlasmaQoL
