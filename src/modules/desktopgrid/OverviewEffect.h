// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace PlasmaQoL {

/// How the PlasmaQoL overview looks. Keys and ranges match overview/contents/config/main.xml.
struct OverviewSettings {
    QString barEdge = QStringLiteral("left");    // "top" | "bottom" | "left" | "right" | "off"
    int barSize = 180;                           // Width of a desktop preview in px
    QString scope = QStringLiteral("all");       // "all" | "current"
    bool allMonitors = false;                    // Whether the main monitor also lists the windows of the others
    QString groupBy = QStringLiteral("desktop"); // "desktop" | "app"
    int gap = 24;
    QString background = QStringLiteral("blur"); // "blur" | "dim" | "plain"
    bool showTitles = true;
    bool showSearch = true;
    bool showNumbers = true;
    bool largeIcons = false;
    bool ignoreMinimized = false;
    int screenEdge = -1; // Same numbers as DesktopViewportSettings::overviewScreenEdge

    bool operator==(const OverviewSettings&) const = default;

    QVariantMap toVariantMap() const;
    /// Copy with the valid values from `changes`. Unknown keys and invalid values are ignored, so this is safe to use
    /// on imported data.
    OverviewSettings with(const QVariantMap& changes) const;
};

/// What Plasma's own Overview used before PlasmaQoL took over its keys and screen edge.
struct PlasmaOverviewTriggers {
    QStringList keys = {QStringLiteral("Meta+W")};
    QString screenEdge; // Raw BorderActivate entry; null if there was none
};

/// The files and settings of the KWin effect that replaces Plasma's Overview.
class OverviewEffect {
  public:
    static constexpr const char* kPluginId = "plasmaqol-overview";
    static constexpr const char* kActionId = "PlasmaQoL Overview";
    static constexpr const char* kPlasmaActionId = "Overview";

    /// Copy the effect into KWin's per-user effects folder, replacing an older copy.
    static bool install(const QString& kwinEffectsDir, QString* errorOut = nullptr);
    static bool isInstalled(const QString& kwinEffectsDir);
    /// Whether the installed copy is the one this version of PlasmaQoL ships.
    static bool isUpToDate(const QString& kwinEffectsDir);

    static bool isEnabled(const QString& kwinRcPath);
    static OverviewSettings readSettings(const QString& kwinRcPath);
    static bool writeSettings(const QString& kwinRcPath, const OverviewSettings& settings, QString* errorOut = nullptr);

    /// Switch the effect on in kwinrc and take the screen edge from Plasma's Overview, or the reverse.
    static bool writeEnabled(const QString& kwinRcPath, bool enabled, const PlasmaOverviewTriggers& plasma,
                             QString* errorOut = nullptr);

    static QString readPlasmaScreenEdge(const QString& kwinRcPath);
    /// Convert a raw BorderActivate entry of Plasma's Overview; without one, Plasma uses the top left corner.
    static int screenEdgeFromPlasma(const QString& raw);

    static PlasmaOverviewTriggers loadTriggers(const QString& path);
    /// Fill in what we still hold for Plasma's Overview. The file exists only while our overview has its keys and
    /// screen edge, which is also the case after someone switched the effect off in System Settings.
    static PlasmaOverviewTriggers withHeldTriggers(PlasmaOverviewTriggers current, const QString& path);
    static bool saveTriggers(const QString& path, const PlasmaOverviewTriggers& triggers, QString* errorOut = nullptr);
};

} // namespace PlasmaQoL
