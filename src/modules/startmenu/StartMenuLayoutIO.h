// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct CustomMenuCategory {
    QString menuName;      // Internal XML <Name> inside applications-kmenuedit.menu
    QString name;          // Display name from .directory (falls back to menuName)
    QString directoryFile; // e.g. "Streaming.directory"
    QString iconName;      // e.g. "package" or "folder"
    QString comment;       // Optional description
    QStringList includedDesktopIds;
    QStringList excludedDesktopIds;
    bool deleted = false;
};

struct CategoryMetadataOverride {
    QString displayName;
    QString iconName;
    QString comment;
    bool hasUserOverride = false;
};

class StartMenuLayoutIO {
  public:
    /// Default paths on KDE Plasma 6.
    static QString defaultStatsRcPath();
    static QString defaultMenuFilePath();
    static QString defaultDesktopDirectoriesDir();

    /// Read ordered Kickoff favorite desktop IDs from kactivitymanagerd-statsrc.
    /// Entries are returned as desktop IDs (e.g. "steam.desktop"), skipping non-application tokens.
    static QStringList readFavoriteDesktopIds(const QString& statsRcPath);

    /// Persist ordered favorite desktop IDs back to kactivitymanagerd-statsrc across all Kickoff instances.
    static bool writeFavoriteDesktopIds(const QString& statsRcPath, const QStringList& orderedDesktopIds,
                                        QString* errorOut = nullptr);

    /// Read custom top-level categories from applications-kmenuedit.menu + desktop-directories/*.directory.
    static QVector<CustomMenuCategory> readCustomCategories(const QString& menuFilePath,
                                                            const QString& desktopDirsPath);

    /// Create (or update) a custom category .directory file and register it in applications-kmenuedit.menu.
    static bool createCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath, const QString& name,
                                     const QString& iconName, QString* errorOut = nullptr);

    /// Create or update a category from a snapshot. Applications it already contains here stay in it.
    static bool restoreCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath,
                                      const CustomMenuCategory& wanted, QString* errorOut = nullptr);

    /// Delete a custom category from applications-kmenuedit.menu and remove its .directory file if safe.
    static bool deleteCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath, const QString& name,
                                     QString* errorOut = nullptr);

    /// Add or remove a desktopId inside a custom category's <Include> block in applications-kmenuedit.menu.
    static bool setAppInCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath,
                                       const QString& categoryName, const QString& desktopId, bool include,
                                       QString* errorOut = nullptr);

    /// Update display name, icon, and comment of a built-in or custom category.
    static bool updateCategoryMetadata(const QString& menuFilePath, const QString& desktopDirsPath,
                                       const QString& categoryId, const QString& newName, const QString& newIcon,
                                       const QString& newComment, QString* errorOut = nullptr);

    /// Read any user override metadata for a built-in category from desktop-directories/kf5-*.directory.
    static CategoryMetadataOverride readBuiltInCategoryOverride(const QString& desktopDirsPath,
                                                                const QString& categoryLabel);

    /// Revert a built-in category's user .directory override back to Plasma defaults.
    static bool revertBuiltInCategoryOverride(const QString& desktopDirsPath, const QString& categoryLabel,
                                              QString* errorOut = nullptr);

    /// Labels of the built-in Kickoff categories whose name and icon can be changed.
    static QStringList builtInCategoryLabels();

    /// Standard KDE .directory filename for a built-in Kickoff category label (e.g. "Games" -> "kf5-games.directory").
    static QString directoryFileForBuiltInCategory(const QString& categoryLabel);

    /// Standard KDE icon name for a Kickoff category label (e.g. "Games" -> "applications-games").
    static QString iconForCategoryLabel(const QString& categoryLabel);

    /// Map a friendly Kickoff category label (e.g. "Games") back to its primary XDG token (e.g. "Game").
    static QString xdgTokenForCategoryLabel(const QString& categoryLabel);
};

} // namespace PlasmaQoL
