// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "DesktopEntryItem.h"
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
    Q_PROPERTY(QVariantList categoryChoices READ categoryChoices NOTIFY countsChanged)
    Q_PROPERTY(QVariantList editableCategories READ editableCategories CONSTANT)
    Q_PROPERTY(QString filterMode READ filterMode WRITE setFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QString categoryFilter READ categoryFilter WRITE setCategoryFilter NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)

  public:
    explicit StartMenuModule(ModuleRegistry* registry = nullptr, QString userAppsDir = QString(),
                             QStringList systemAppsDirs = {}, bool runSycoca = true, QObject* parent = nullptr);

    QObject* model() { return &m_model; }

    int totalCount() const { return static_cast<int>(m_allEntries.size()); }
    int visibleCount() const { return m_visibleCount; }
    int hiddenCount() const { return m_hiddenCount; }
    int customizedCount() const { return m_customizedCount; }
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
    Q_INVOKABLE QVariantMap exportOverridesToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap importOverridesFromFile(const QString& filePathOrUrl);

  Q_SIGNALS:
    void countsChanged();
    void filterChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    void applyFilters();
    void triggerMenuCacheRebuild() const;
    const DesktopAppEntry* findEntry(const QString& desktopId) const;

    ModuleRegistry* m_registry = nullptr;
    QString m_userAppsDir;
    QStringList m_systemAppsDirs;
    bool m_runSycoca = true;

    QVector<DesktopAppEntry> m_allEntries;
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
