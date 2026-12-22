// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct CompanionWidgetSpec {
    QString id;           // Plasma KPlugin Id, e.g. "io.github.joshjarm.plasmaqol.shares.widget"
    QString name;         // Human-friendly widget name
    QString description;  // What the widget does on the Plasma panel/desktop
    QString iconName;     // Icon name from Breeze theme
    QString category;     // Plasma category (e.g. "System Information", "Utilities")
    QString version;      // Bundled widget version (same as the app version)
    QString targetModule; // Associated PlasmaQoL module id (e.g. "shares", "desktop-grid")
    QString metadataJson; // Full Plasma 6 metadata.json payload
    QString mainQml;      // Full Plasma 6 contents/ui/main.qml payload

    bool installed = false;
    bool updateAvailable = false;
    QString installedVersion;
    QString installPath;
};

struct InstalledPlasmoidInfo {
    QString id;
    QString name;
    QString description;
    QString iconName;
    QString version;
    QString category;
    QString path;
    bool isCompanion = false;
};

struct WidgetsImportResult {
    bool ok = false;
    QString errorMessage;
    QStringList enabledWidgetIds;
};

class WidgetsCatalog {
  public:
    static constexpr const char* kFormatId = "plasmaqol-widgets-export";
    static constexpr int kSchemaVersion = 1;

    /// Validate a Plasma plugin ID (strict reverse-DNS charset, no path traversal).
    static bool isValidPluginId(const QString& pluginId);

    /// Return the bundled companion Plasma 6 plasmoids, enriched with install status from userPlasmoidsDir.
    static QVector<CompanionWidgetSpec> loadCompanionCatalog(const QString& userPlasmoidsDir);

    /// Scan all user-installed plasmoids in userPlasmoidsDir (~/.local/share/plasma/plasmoids/).
    static QVector<InstalledPlasmoidInfo> scanInstalledPlasmoids(const QString& userPlasmoidsDir);

    /// Install or upgrade a bundled companion plasmoid into userPlasmoidsDir/<id>/.
    static bool installCompanion(const QString& userPlasmoidsDir, const CompanionWidgetSpec& spec,
                                 QString* errorOut = nullptr);

    /// Uninstall a user plasmoid directory from userPlasmoidsDir/<id>/.
    static bool uninstallPlasmoid(const QString& userPlasmoidsDir, const QString& pluginId,
                                  QString* errorOut = nullptr);

    /// Portable JSON export/import of installed companion widget IDs.
    static QByteArray exportToJson(const QVector<CompanionWidgetSpec>& catalog);
    static WidgetsImportResult parseImportJson(const QByteArray& jsonBytes);
};

} // namespace PlasmaQoL
