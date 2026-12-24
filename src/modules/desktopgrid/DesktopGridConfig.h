// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonArray>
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
    QString tilesJson;      // Saved layout in designer units (see SnapAssignment), empty if KWin has none
    int tilePadding = 4;
};

struct TilingPreset {
    QString id;
    QString name;
    QString subtitle;
    QString tilesJson;
};

/// A snap zone layout applied to some monitors and desktops.
/// `tilesJson` uses designer units: every share is a fraction of its parent zone.
struct SnapAssignment {
    QString output;    // Connector name such as "DP-1"; empty = every monitor
    QString desktopId; // KWin desktop UUID; empty = every desktop
    QString tilesJson;
    QStringList zoneShortcuts;

    bool hasShortcuts() const;
};

struct DesktopGridProfile {
    QString id;
    QString name;
    int rows = 1;
    bool wrapAround = false;
    QStringList desktopNames;
    QString tilingPresetId = QStringLiteral("ultrawide-focus");
    int tilePadding = 4;
    /// Snap layouts in the order they were applied. Desktops are recreated when a profile is applied, so
    /// `desktopId` holds the 0-based desktop position here instead of a UUID.
    QVector<SnapAssignment> snapLayouts;
};

struct WindowResizePreset {
    QString id;
    QString name;
    int width = 1280;
    int height = 720;
    bool percentage = false; // false = px, true = % of monitor work area
    QString position = QStringLiteral(
        "center"); // "center" | "keep" | "left" | "right" | "top-left" | "top-right" | "bottom-left" | "bottom-right"
    QString shortcut; // e.g. "Meta+Alt+1"
};

struct CustomSnapLayout {
    QString id;
    QString name;
    QString tilesJson;
    QStringList zoneShortcuts;
};

/// One change to push into the running KWin. An empty `tilesJson` changes only the padding.
struct LiveTilesJob {
    QString output;
    QStringList desktopIds;
    QString tilesJson;
    int padding = 4;
};

struct SnapZoneRect {
    int index = 0;
    double x = 0.0;
    double y = 0.0;
    double width = 1.0;
    double height = 1.0;
};

struct DesktopViewportSettings {
    // Overview & Grid viewport ([Effect-overview])
    int overviewLayoutMode = 1; // 0=Closest, 1=Natural, 2=Grid
    bool overviewIgnoreMinimized = false;
    int overviewScreenEdge =
        7; // -1=None, 0=Top, 1=TopRight, 2=Right, 3=BottomRight, 4=Bottom, 5=BottomLeft, 6=Left, 7=TopLeft

    // Whether every monitor switches desktops on its own ([Windows])
    bool desktopsPerMonitor = false;

    // Virtual desktop switch animation & OSD ([Plugins], [Effect-slide], [Script-desktopchangeosd])
    QString switchAnimation = QStringLiteral("slide"); // "slide" | "fade" | "cube" | "none"
    int slideHorizontalGap = 45;
    int slideVerticalGap = 20;
    bool slideBackground = true;
    bool osdEnabled = false;
    int osdDurationMs = 1000;
    bool osdTextOnly = false;

    // Alt+Tab Task Switcher viewport ([TabBox] + [TabBoxAlternative])
    QString tabBoxLayout = QStringLiteral("thumbnail_grid");
    bool tabBoxCurrentDesktopOnly = true;
    bool tabBoxCurrentScreenOnly = false;
    bool tabBoxOneWindowPerApp = false;
    bool tabBoxHighlightWindows = true;
    bool tabBoxShowDesktop = false;
    int tabBoxDelayMs = 90;
    int tabBoxSwitchingMode = 0;  // 0=Recently Used, 1=Stacking Order
    int tabBoxOrderMinimized = 0; // 0=Default, 1=Group minimized at end

    // Secondary Alternative Switcher ([TabBoxAlternative], e.g. Alt+~ / Alt+Esc)
    QString tabBoxAltLayout = QStringLiteral("thumbnail_grid");
    bool tabBoxAltCurrentDesktopOnly = true;
    bool tabBoxAltOneWindowPerApp = false;
    int tabBoxAltSwitchingMode = 0;

    // PlasmaQoL Custom Alt+Tab Theme (~/.local/share/kwin/tabbox/plasmaqol_custom/)
    QString tabBoxCustomStyle = QStringLiteral("grid");      // "grid" | "list" | "dock"
    QString tabBoxCustomPosition = QStringLiteral("center"); // "center" | "top" | "bottom" | "left" | "right"
    int tabBoxCustomThumbWidth = 240;                        // 160..340 px
    bool tabBoxCustomShowNumbers = true;
    bool tabBoxCustomShowClose = true;
    bool tabBoxCustomDimMinimized = true;

    // PlasmaQoL Virtual Desktop Strip preferred dock edge ("top" | "bottom" | "left" | "right")
    QString desktopBarEdge = QStringLiteral("top");

    // Easy Snap (drag without Shift) + built-in screen-edge half/quarter snap ([Windows] ElectricBorderTiling)
    QString easySnapMode = QStringLiteral("off"); // "off" | "top-bar" | "overlay"
    bool electricBorderTiling = true;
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
    static constexpr int kMaxSlideGap = 100;

    /// Built-in Plasma 6 Quick Tiling layout presets.
    static QVector<TilingPreset> builtInTilingPresets();

    /// Look up a built-in preset by ID (empty tilesJson if not found).
    static QString tilesJsonForPreset(const QString& presetId);

    /// Detect whether a raw KWin `tiles=` JSON string matches one of the built-in presets.
    static QString detectTilingPresetId(const QString& kwinTilesJson);

    /// Convert between designer units (fraction of the parent zone) and KWin's own (fraction of the screen).
    /// Both return an empty string for input they cannot represent, such as KWin's floating layouts.
    static QString toKWinTiles(const QString& tilesJson);
    static QString fromKWinTiles(const QString& kwinTilesJson);

    /// Read virtual desktop grid & tiling state from kwinrc.
    static DesktopGridState readKWinConfig(const QString& kwinRcPath);

    /// Write [Desktops] and [Windows] RollOverDesktops directly to kwinrc (offline / non-DBus fallback).
    static bool writeDesktopsToKWinConfig(const QString& kwinRcPath, const DesktopGridState& state,
                                          QString* errorOut = nullptr);

    /// Save a layout & padding for the given desktop IDs in kwinrc ([Tiling][<id>][*]). KWin reads this at login.
    /// When targetOutputUuid is non-empty, only that output's group is updated so other monitors keep their layout.
    static bool applyTilingLayout(const QString& kwinRcPath, const QStringList& desktopIds, const QString& tilesJson,
                                  int padding, QString* errorOut = nullptr,
                                  const QString& targetOutputUuid = QString());

    /// Change only the gap of every saved layout, leaving the layouts themselves alone.
    static bool applyTilePadding(const QString& kwinRcPath, const QStringList& desktopIds, int padding,
                                 QString* errorOut = nullptr);

    /// One-shot KWin script that rebuilds the running session's tiles; KWin then saves them itself.
    static QString generateLiveTilesKWinScript(const QVector<LiveTilesJob>& jobs);

    /// Map connector names ("DP-1") to KWin output UUIDs from ~/.config/kwinoutputconfig.json.
    /// KWin remembers every monitor ever plugged in, so connectors that several monitors have used are left out.
    static QHash<QString, QString> readKWinOutputUuids(const QString& kwinOutputConfigPath);

    /// Detect the closest Easy Window Resize alignment from a window's frame geometry on its monitor.
    static QString detectWindowAlignment(int winX, int winY, int winW, int winH, int screenX, int screenY, int screenW,
                                         int screenH);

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
    static QJsonArray resizePresetsToJson(const QVector<WindowResizePreset>& presets);
    static QVector<WindowResizePreset> resizePresetsFromJson(const QJsonArray& arr);
    static QVector<WindowResizePreset> loadResizePresets(const QString& presetsPath);
    static bool saveResizePresets(const QString& presetsPath, const QVector<WindowResizePreset>& presets,
                                  QString* errorOut = nullptr);
    static QString generateResizeKWinScript(const QVector<WindowResizePreset>& presets);
    static bool installResizeKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                        const QVector<WindowResizePreset>& presets, QString* errorOut = nullptr);

    /// Overview, Desktop Switcher, and Alt+Tab TabBox viewport configuration in kwinrc.
    static DesktopViewportSettings readViewportSettings(const QString& kwinRcPath, const QString& desktopBarConfigPath);
    static bool writeViewportSettings(const QString& kwinRcPath, const QString& desktopBarConfigPath,
                                      const DesktopViewportSettings& settings, QString* errorOut = nullptr);

    /// Custom Snap Zone layouts & KWin 6 snap-to-zone hotkeys script.
    static constexpr const char* kSnapZonesScriptPluginId = "plasmaqol-snap-zones";
    static constexpr const char* kEasySnapScriptPluginId = "plasmaqol-easy-snap";
    static QJsonArray customSnapLayoutsToJson(const QVector<CustomSnapLayout>& layouts);
    static QVector<CustomSnapLayout> customSnapLayoutsFromJson(const QJsonArray& arr);
    static QVector<CustomSnapLayout> loadCustomSnapLayouts(const QString& layoutsPath);
    static bool saveCustomSnapLayouts(const QString& layoutsPath, const QVector<CustomSnapLayout>& layouts,
                                      QString* errorOut = nullptr);
    static QVector<SnapZoneRect> flattenSnapZones(const QString& tilesJson);

    /// Applied layouts, oldest first. The newest one matching a window's monitor and desktop wins.
    /// Reading skips layouts without any usable zone.
    static QJsonArray snapAssignmentsToJson(const QVector<SnapAssignment>& assignments);
    static QVector<SnapAssignment> snapAssignmentsFromJson(const QJsonArray& arr);
    static QVector<SnapAssignment> loadSnapAssignments(const QString& path);
    static bool saveSnapAssignments(const QString& path, const QVector<SnapAssignment>& assignments,
                                    QString* errorOut = nullptr);
    /// Append `added`, dropping every older layout it completely covers.
    static void recordSnapAssignment(QVector<SnapAssignment>& assignments, const SnapAssignment& added);

    static QString generateSnapZonesKWinScript(const QVector<SnapAssignment>& assignments, int padding);
    static bool installSnapZonesKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                           const QVector<SnapAssignment>& assignments, int padding,
                                           QString* errorOut = nullptr);

    /// Easy Snap (Drag without Shift): KWin 6 declarative QML overlay script ("top-bar" or "overlay").
    static QString generateEasySnapKWinQml(const QVector<SnapAssignment>& assignments, const QString& mode,
                                           int padding);
    static bool installEasySnapKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                          const QVector<SnapAssignment>& assignments, const QString& mode, int padding,
                                          QString* errorOut = nullptr);

    /// Custom Alt+Tab Task Switcher theme installed safely in user space
    /// (~/.local/share/kwin/tabbox/plasmaqol_custom/).
    static constexpr const char* kCustomTabBoxThemeId = "plasmaqol_custom";
    static QString generateCustomTabBoxQml(const DesktopViewportSettings& settings);
    static bool installCustomTabBoxTheme(const QString& kwinTabBoxDir, const DesktopViewportSettings& settings,
                                         QString* errorOut = nullptr);
};

} // namespace PlasmaQoL
