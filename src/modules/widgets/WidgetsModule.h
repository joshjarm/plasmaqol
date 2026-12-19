// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "WidgetsCatalog.h"

namespace PlasmaQoL {

class ModuleRegistry;

class WidgetsModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList companionWidgets READ companionWidgets NOTIFY stateChanged)
    Q_PROPERTY(QVariantList installedPlasmoids READ installedPlasmoids NOTIFY stateChanged)
    Q_PROPERTY(int companionCount READ companionCount NOTIFY stateChanged)
    Q_PROPERTY(int installedCompanionCount READ installedCompanionCount NOTIFY stateChanged)
    Q_PROPERTY(int totalUserPlasmoidCount READ totalUserPlasmoidCount NOTIFY stateChanged)
    Q_PROPERTY(QString plasmoidsDir READ plasmoidsDir CONSTANT)

  public:
    explicit WidgetsModule(ModuleRegistry* registry = nullptr, QString userPlasmoidsDir = QString(),
                           bool runSycoca = true, QObject* parent = nullptr);

    QVariantList companionWidgets() const { return m_companionVariant; }
    QVariantList installedPlasmoids() const { return m_installedVariant; }
    int companionCount() const { return static_cast<int>(m_catalog.size()); }
    int installedCompanionCount() const { return m_installedCompanionCount; }
    int totalUserPlasmoidCount() const { return static_cast<int>(m_installed.size()); }
    QString plasmoidsDir() const { return m_userPlasmoidsDir; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool installWidget(const QString& pluginId);
    Q_INVOKABLE bool uninstallWidget(const QString& pluginId);
    Q_INVOKABLE bool installAllCompanions();
    Q_INVOKABLE bool uninstallAllCompanions();
    Q_INVOKABLE void openPlasmoidsFolder() const;
    Q_INVOKABLE QVariantMap exportToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap importFromFile(const QString& filePathOrUrl);

  Q_SIGNALS:
    void stateChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    const CompanionWidgetSpec* findCompanion(const QString& pluginId) const;
    void triggerPlasmaCacheRefresh() const;
    void rebuildVariants();

    ModuleRegistry* m_registry = nullptr;
    QString m_userPlasmoidsDir;
    bool m_runSycoca = true;

    QVector<CompanionWidgetSpec> m_catalog;
    QVector<InstalledPlasmoidInfo> m_installed;
    QVariantList m_companionVariant;
    QVariantList m_installedVariant;
    int m_installedCompanionCount = 0;
};

} // namespace PlasmaQoL
