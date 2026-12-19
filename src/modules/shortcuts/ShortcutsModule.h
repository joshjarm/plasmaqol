// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "ShortcutEntry.h"
#include "ShortcutsListModel.h"

namespace PlasmaQoL {

class ModuleRegistry;

class ShortcutsModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* model READ model CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int assignedCount READ assignedCount NOTIFY countsChanged)
    Q_PROPERTY(int customCount READ customCount NOTIFY countsChanged)
    Q_PROPERTY(int conflictCount READ conflictCount NOTIFY countsChanged)
    Q_PROPERTY(QVariantList components READ components NOTIFY countsChanged)
    Q_PROPERTY(QString filterMode READ filterMode WRITE setFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QString componentFilter READ componentFilter WRITE setComponentFilter NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)

  public:
    explicit ShortcutsModule(ModuleRegistry* registry = nullptr, QString configPath = QString(), bool useDbus = true,
                             QObject* parent = nullptr);

    QObject* model() { return &m_model; }

    int totalCount() const { return static_cast<int>(m_allActions.size()); }
    int assignedCount() const { return m_assignedCount; }
    int customCount() const { return m_customCount; }
    int conflictCount() const { return m_conflictCount; }
    QVariantList components() const { return m_components; }

    QString filterMode() const { return m_filterMode; }
    void setFilterMode(const QString& mode);

    QString componentFilter() const { return m_componentFilter; }
    void setComponentFilter(const QString& compId);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString& query);

    Q_INVOKABLE void refresh();

    /// Convert a Qt key + modifiers from QML Keys.onPressed into a normalized portable key sequence.
    Q_INVOKABLE QString formatKeyEvent(int key, int modifiers) const;

    /// Check if assigning keySequence to componentId/actionId would collide with any existing shortcut.
    Q_INVOKABLE QStringList findConflictsForKey(const QString& keySequence, const QString& ignoreComponentId,
                                                const QString& ignoreActionId) const;

    /// Update a shortcut live via org.kde.KGlobalAccel D-Bus (and persist to kglobalshortcutsrc).
    Q_INVOKABLE bool setShortcut(const QString& componentId, const QString& actionId, const QStringList& newKeys);
    Q_INVOKABLE bool resetShortcutToDefault(const QString& componentId, const QString& actionId);
    Q_INVOKABLE bool clearShortcut(const QString& componentId, const QString& actionId);

    /// Export/Import shortcuts JSON profiles.
    Q_INVOKABLE QVariantMap exportShortcutsToFile(const QString& filePathOrUrl, bool customizedOnly = false) const;
    Q_INVOKABLE QVariantMap importShortcutsFromFile(const QString& filePathOrUrl);

  Q_SIGNALS:
    void countsChanged();
    void filterChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    void applyFilters();
    void watchConfigFile();
    const ShortcutAction* findAction(const QString& componentId, const QString& actionId) const;
    bool applyViaDbus(const ShortcutAction& act, const QStringList& newKeys, QString* errorOut) const;

    ModuleRegistry* m_registry = nullptr;
    QString m_configPath;
    bool m_useDbus = true;
    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;

    QVector<ShortcutAction> m_allActions;
    ShortcutsListModel m_model;
    QVariantList m_components;
    int m_assignedCount = 0;
    int m_customCount = 0;
    int m_conflictCount = 0;

    QString m_filterMode = QStringLiteral("assigned");
    QString m_componentFilter = QStringLiteral("__all__");
    QString m_searchQuery;
    bool m_batchSuppressRefresh = false;
};

} // namespace PlasmaQoL
