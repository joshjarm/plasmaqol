// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QVector>

#include "TitleBarRule.h"

namespace PlasmaQoL {

class TitleBarsListModel : public QAbstractListModel {
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)

  public:
    enum Roles {
        RuleIdRole = Qt::UserRole + 1,
        DescriptionRole,
        WmClassRole,
        WmClassMatchRole,
        WmClassCompleteRole,
        TitleRole,
        TitleMatchRole,
        WindowTypesRole,
        NoBorderRuleRole,
        NoBorderRole,
        DecoColorRuleRole,
        DecoColorRole,
        AboveRuleRole,
        AboveRole,
        SkipTaskbarRuleRole,
        SkipTaskbarRole,
        OpacityActiveRuleRole,
        OpacityActiveRole,
        OpacityInactiveRuleRole,
        OpacityInactiveRole,
        IsTitleBarRelatedRole,
        IsBorderlessRole,
        ForcesTitleBarRole,
        MatchLabelRole,
        SummaryLineRole,
    };

    explicit TitleBarsListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_items.size()); }

    void setFilteredRules(const QVector<TitleBarRule>& allRules, const QString& filterMode, const QString& searchQuery);

  Q_SIGNALS:
    void countChanged();

  private:
    QVector<TitleBarRule> m_items;
};

} // namespace PlasmaQoL
