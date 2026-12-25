// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <optional>

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct DesktopAppEntry {
    QString desktopId;       // e.g. "org.videolan.VLC.desktop"
    QString name;            // Effective Name=
    QString comment;         // Effective Comment=
    QString iconName;        // Effective Icon=
    QString execLine;        // Effective Exec=
    QString windowClass;     // StartupWMClass=, which few launchers have
    QStringList categories;  // Effective Categories=
    QString primaryCategory; // Normalized main XDG menu category (e.g. "Games", "Internet")
    bool hidden = false;     // NoDisplay=true or Hidden=true
    bool hasOverride =
        false; // User override exists in ~/.local/share/applications/ AND a lower-precedence source exists
    bool isUserOnly = false; // Exists only in ~/.local/share/applications/
    bool isFavorite = false; // Pinned in Plasma Kickoff Favorites
    QString sourceKind;      // "System", "Flatpak", "User"
    QString effectivePath;   // Winning .desktop path
    QString systemBasePath;  // Underlying Flatpak/System .desktop path (if any)
};

struct StartMenuOverrideRecord {
    QString desktopId;
    QString name;
    QString comment;
    QString iconName;
    QStringList categories;
    bool hidden = false;
};

struct StartMenuImportResult {
    bool ok = false;
    QString errorMessage;
    QVector<StartMenuOverrideRecord> overrides;
};

class DesktopEntryIO {
  public:
    static constexpr const char* kFormatId = "plasmaqol-startmenu-export";
    static constexpr int kSchemaVersion = 1;

    /// True for a plain .desktop file name that cannot lead out of its folder.
    static bool isSafeDesktopId(const QString& id);

    /// Parse a single .desktop file ([Desktop Entry] Type=Application).
    static std::optional<DesktopAppEntry> parseDesktopFile(const QString& filePath, const QString& desktopId,
                                                           const QString& sourceKind);

    /// The folders of Flatpak and system-wide launchers.
    static QStringList systemAppDirs(const QString& userAppsDir);

    /// Scan application directories in precedence order (user dir first, then Flatpak/system dirs).
    static QVector<DesktopAppEntry> scanDirectories(const QString& userAppsDir, const QStringList& systemAppsDirs);

    /// Map raw Freedesktop Categories= list to a single human-readable Plasma menu section name.
    static QString primaryCategoryLabel(const QStringList& categories);

    /// Canonical XDG main category tokens supported in the editor.
    static QStringList standardXdgCategories();
    static QString friendlyCategoryName(const QString& xdgToken);

    /// Write/update a user override in userAppsDir/<desktopId>. Copies systemBasePath first if present.
    static bool writeUserOverride(const QString& userAppsDir, const DesktopAppEntry& baseEntry, const QString& newName,
                                  const QString& newComment, const QString& newIcon, const QStringList& newCategories,
                                  bool hidden, QString* errorOut = nullptr);

    /// Revert an override by removing userAppsDir/<desktopId> ONLY when baseEntry.hasOverride && !baseEntry.isUserOnly.
    static bool revertUserOverride(const QString& userAppsDir, const DesktopAppEntry& baseEntry,
                                   QString* errorOut = nullptr);

    /// Export customized/overridden entries to portable JSON.
    static QByteArray exportOverridesToJson(const QVector<DesktopAppEntry>& entries);
    static StartMenuImportResult parseImportJson(const QByteArray& jsonBytes);
};

} // namespace PlasmaQoL
