// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "SettingsWatcher.h"
#include "TitleBarRule.h"
#include "TitleBarsListModel.h"

namespace PlasmaQoL {

class ModuleRegistry;

class TitleBarsModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QObject* model READ model CONSTANT)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY countsChanged)
    Q_PROPERTY(int titleBarCount READ titleBarCount NOTIFY countsChanged)
    Q_PROPERTY(int borderlessCount READ borderlessCount NOTIFY countsChanged)

    Q_PROPERTY(QString filterMode READ filterMode WRITE setFilterMode NOTIFY filterChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY filterChanged)

    Q_PROPERTY(
        bool borderlessMaximized READ borderlessMaximized WRITE setBorderlessMaximized NOTIFY globalSettingsChanged)
    Q_PROPERTY(QString borderSize READ borderSize WRITE setBorderSize NOTIFY globalSettingsChanged)
    Q_PROPERTY(QString titleAlignment READ titleAlignment WRITE setTitleAlignment NOTIFY globalSettingsChanged)
    Q_PROPERTY(QString buttonSize READ buttonSize WRITE setButtonSize NOTIFY globalSettingsChanged)
    Q_PROPERTY(bool drawBorderOnMaximized READ drawBorderOnMaximized WRITE setDrawBorderOnMaximized NOTIFY
                   globalSettingsChanged)
    Q_PROPERTY(bool drawBackgroundGradient READ drawBackgroundGradient WRITE setDrawBackgroundGradient NOTIFY
                   globalSettingsChanged)

    Q_PROPERTY(QVariantList borderSizeChoices READ borderSizeChoices CONSTANT)
    Q_PROPERTY(QVariantList titleAlignmentChoices READ titleAlignmentChoices CONSTANT)
    Q_PROPERTY(QVariantList buttonSizeChoices READ buttonSizeChoices CONSTANT)
    Q_PROPERTY(QVariantList colorSchemeChoices READ colorSchemeChoices NOTIFY countsChanged)

    Q_PROPERTY(bool pickingWindow READ pickingWindow NOTIFY pickingWindowChanged)

  public:
    explicit TitleBarsModule(ModuleRegistry* registry = nullptr, QString kwinRulesPath = QString(),
                             QString kwinRcPath = QString(), QString breezeRcPath = QString(), bool useDbus = true,
                             QObject* parent = nullptr);

    QObject* model() { return &m_model; }

    int totalCount() const { return static_cast<int>(m_allRules.size()); }
    int titleBarCount() const { return m_titleBarCount; }
    int borderlessCount() const { return m_borderlessCount; }

    QString filterMode() const { return m_filterMode; }
    void setFilterMode(const QString& mode);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString& query);

    bool borderlessMaximized() const { return m_globalSettings.borderlessMaximized; }
    void setBorderlessMaximized(bool enabled);

    QString borderSize() const { return m_globalSettings.borderSize; }
    void setBorderSize(const QString& size);

    QString titleAlignment() const { return m_globalSettings.titleAlignment; }
    void setTitleAlignment(const QString& alignment);

    QString buttonSize() const { return m_globalSettings.buttonSize; }
    void setButtonSize(const QString& size);

    bool drawBorderOnMaximized() const { return m_globalSettings.drawBorderOnMaximized; }
    void setDrawBorderOnMaximized(bool enabled);

    bool drawBackgroundGradient() const { return m_globalSettings.drawBackgroundGradient; }
    void setDrawBackgroundGradient(bool enabled);

    QVariantList borderSizeChoices() const;
    QVariantList titleAlignmentChoices() const;
    QVariantList buttonSizeChoices() const;
    QVariantList colorSchemeChoices() const { return m_colorSchemeChoices; }

    bool pickingWindow() const { return m_pickingWindow; }

    Q_INVOKABLE void refresh();
    /// Every setting of a rule, for the edit dialog.
    Q_INVOKABLE QVariantMap ruleData(const QString& ruleId) const;

    /// Add a rule, or change the given settings of the rule with this id and keep the others.
    Q_INVOKABLE bool saveRule(const QVariantMap& ruleData);
    Q_INVOKABLE bool toggleNoBorder(const QString& ruleId);
    Q_INVOKABLE bool duplicateRule(const QString& ruleId);
    Q_INVOKABLE bool deleteRule(const QString& ruleId);
    Q_INVOKABLE void pickWindow();
    Q_INVOKABLE QVariantMap exportToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap importFromFile(const QString& filePathOrUrl);

  Q_SIGNALS:
    void countsChanged();
    void filterChanged();
    void globalSettingsChanged();
    void pickingWindowChanged();
    void windowPicked(const QVariantMap& info);
    void statusBannerRequested(const QString& message, bool isError);

  private:
    void applyFilters();
    bool saveGlobalSettingsAndReload(const QString& confirmationMessage);
    bool reconfigureKWin(QString* errorOut = nullptr) const;
    const TitleBarRule* findRule(const QString& ruleId) const;

    ModuleRegistry* m_registry = nullptr;
    QString m_kwinRulesPath;
    QString m_kwinRcPath;
    QString m_breezeRcPath;
    bool m_useDbus = true;

    SettingsWatcher m_watcher;

    GlobalTitleBarSettings m_globalSettings;
    QVector<TitleBarRule> m_allRules;
    TitleBarsListModel m_model;
    QVariantList m_colorSchemeChoices;

    int m_titleBarCount = 0;
    int m_borderlessCount = 0;
    bool m_pickingWindow = false;

    QString m_filterMode = QStringLiteral("all");
    QString m_searchQuery;
};

} // namespace PlasmaQoL
