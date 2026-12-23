// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "DesktopEntryItem.h"
#include "StartMenuLayoutIO.h"
#include "StartMenuListModel.h"

namespace PlasmaQoL {

class ModuleRegistry;

class StartMenuModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* model READ model CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int visibleCount READ visibleCount NOTIFY countsChanged)
    Q_PROPERTY(int hiddenCount READ hiddenCount NOTIFY countsChanged)
    Q_PROPERTY(int customizedCount READ customizedCount NOTIFY countsChanged)
    Q_PROPERTY(int favoritesCount READ favoritesCount NOTIFY favoritesChanged)
    Q_PROPERTY(QVariantList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(QVariantList menuLocations READ menuLocations NOTIFY countsChanged)
    Q_PROPERTY(QVariantList moveCategoryTargets READ moveCategoryTargets NOTIFY countsChanged)
    Q_PROPERTY(QVariantList categoryChoices READ categoryChoices NOTIFY countsChanged)
    Q_PROPERTY(QVariantList editableCategories READ editableCategories CONSTANT)
    Q_PROPERTY(QString filterMode READ filterMode WRITE setFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QString categoryFilter READ categoryFilter WRITE setCategoryFilter NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)

  public:
    explicit StartMenuModule(ModuleRegistry* registry = nullptr, QString userAppsDir = QString(),
                             QStringList systemAppsDirs = {}, bool runSycoca = true, QString statsRcPath = QString(),
                             QString menuFilePath = QString(), QString desktopDirsPath = QString(),
                             QObject* parent = nullptr);

    QObject* model() { return &m_model; }

    int totalCount() const { return static_cast<int>(m_allEntries.size()); }
    int visibleCount() const { return m_visibleCount; }
    int hiddenCount() const { return m_hiddenCount; }
    int customizedCount() const { return m_customizedCount; }
    int favoritesCount() const { return static_cast<int>(m_favoritesVariant.size()); }
    QVariantList favorites() const { return m_favoritesVariant; }
    QVariantList menuLocations() const { return m_menuLocations; }
    QVariantList moveCategoryTargets() const { return m_moveCategoryTargets; }
    QVariantList categoryChoices() const { return m_categoryChoices; }
    QVariantList editableCategories() const;

    QString filterMode() const { return m_filterMode; }
    void setFilterMode(const QString& mode);

    QString categoryFilter() const { return m_categoryFilter; }
    void setCategoryFilter(const QString& category);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString& query);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool toggleHidden(const QString& desktopId);
    Q_INVOKABLE bool saveEntryEdit(const QString& desktopId, const QString& newName, const QString& newComment,
                                   const QString& newIcon, const QStringList& newCategories, bool hidden);
    Q_INVOKABLE bool revertOverride(const QString& desktopId);

    /// Kickoff Favorites management
    Q_INVOKABLE bool toggleFavorite(const QString& desktopId);
    Q_INVOKABLE bool addFavorite(const QString& desktopId);
    Q_INVOKABLE bool removeFavorite(const QString& desktopId);
    Q_INVOKABLE bool moveFavorite(int fromIndex, int toIndex);
    Q_INVOKABLE QVariantList searchInstallableApps(const QString& query, bool excludeFavorites = false) const;

    /// Custom & standard Start Menu category management
    Q_INVOKABLE bool createCustomCategory(const QString& name, const QString& iconName);
    Q_INVOKABLE bool editCategory(const QString& categoryId, const QString& newName, const QString& newIcon,
                                  const QString& newComment);
    Q_INVOKABLE bool revertCategoryOverride(const QString& categoryId);
    Q_INVOKABLE bool deleteCustomCategory(const QString& name);
    Q_INVOKABLE bool moveAppToCategory(const QString& desktopId, const QString& categoryId);
    Q_INVOKABLE bool removeAppFromCustomCategory(const QString& desktopId, const QString& categoryName);

    Q_INVOKABLE QVariantMap exportOverridesToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap importOverridesFromFile(const QString& filePathOrUrl);

    /// Everything a suite snapshot keeps for this module: launcher edits, Kickoff favorites, custom categories and
    /// renamed built-in ones.
    QJsonObject snapshot() const;
    /// Sections missing from `snapshot` (written by an older version) change nothing. `skipped` counts entries that
    /// have no place on this PC.
    QVariantMap restoreSnapshot(const QJsonObject& snapshot);

  Q_SIGNALS:
    void countsChanged();
    void favoritesChanged();
    void filterChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    void applyFilters();
    /// Returns the number of edits written. The others are for applications that are not installed.
    int applyOverrides(const QVector<StartMenuOverrideRecord>& overrides);
    bool restoreFavorites(const QStringList& wanted, QString* errorOut);
    void rebuildFavoritesVariant();
    void rebuildMenuLocations();
    void notifyActivityManagerFavorite(const QString& desktopId, bool link) const;
    void triggerMenuCacheRebuild() const;
    const DesktopAppEntry* findEntry(const QString& desktopId) const;

    ModuleRegistry* m_registry = nullptr;
    QString m_userAppsDir;
    QStringList m_systemAppsDirs;
    bool m_runSycoca = true;
    QString m_statsRcPath;
    QString m_menuFilePath;
    QString m_desktopDirsPath;

    QVector<DesktopAppEntry> m_allEntries;
    QStringList m_favoriteIds;
    QVariantList m_favoritesVariant;
    QVector<CustomMenuCategory> m_customCategories;
    QVariantList m_menuLocations;
    QVariantList m_moveCategoryTargets;
    StartMenuListModel m_model;
    QVariantList m_categoryChoices;
    int m_visibleCount = 0;
    int m_hiddenCount = 0;
    int m_customizedCount = 0;

    QString m_filterMode = QStringLiteral("visible");
    QString m_categoryFilter = QStringLiteral("__all__");
    QString m_searchQuery;
};

} // namespace PlasmaQoL
