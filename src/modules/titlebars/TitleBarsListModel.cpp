// SPDX-License-Identifier: GPL-3.0-or-later

#include "TitleBarsListModel.h"

namespace PlasmaQoL {

TitleBarsListModel::TitleBarsListModel(QObject* parent) : QAbstractListModel(parent) {}

int TitleBarsListModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) {
        return 0;
    }
    return static_cast<int>(m_items.size());
}

QVariant TitleBarsListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }

    const TitleBarRule& rule = m_items.at(index.row());
    switch (role) {
    case RuleIdRole:
        return rule.id;
    case DescriptionRole:
        return rule.description;
    case DecoColorRuleRole:
        return rule.decoColorRule;
    case DecoColorRole:
        return rule.decoColor;
    case IsBorderlessRole:
        return rule.isBorderless();
    case ForcesTitleBarRole:
        return rule.forcesTitleBar();
    case MatchLabelRole:
        return rule.matchLabel();
    case SummaryLineRole:
        return rule.summaryLine();
    default:
        return {};
    }
}

QHash<int, QByteArray> TitleBarsListModel::roleNames() const {
    return {
        {RuleIdRole, QByteArrayLiteral("ruleId")},
        {DescriptionRole, QByteArrayLiteral("description")},
        {DecoColorRuleRole, QByteArrayLiteral("decoColorRule")},
        {DecoColorRole, QByteArrayLiteral("decoColor")},
        {IsBorderlessRole, QByteArrayLiteral("isBorderless")},
        {ForcesTitleBarRole, QByteArrayLiteral("forcesTitleBar")},
        {MatchLabelRole, QByteArrayLiteral("matchLabel")},
        {SummaryLineRole, QByteArrayLiteral("summaryLine")},
    };
}

void TitleBarsListModel::setFilteredRules(const QVector<TitleBarRule>& allRules, const QString& filterMode,
                                          const QString& searchQuery) {
    const QString query = searchQuery.trimmed();
    QVector<TitleBarRule> filtered;
    filtered.reserve(allRules.size());

    for (const TitleBarRule& rule : allRules) {
        if (filterMode == QLatin1StringView("titlebar") && !rule.isTitleBarRelated()) {
            continue;
        }
        if (filterMode == QLatin1StringView("borderless") && !rule.isBorderless()) {
            continue;
        }
        if (!query.isEmpty()) {
            const bool matched = rule.description.contains(query, Qt::CaseInsensitive) ||
                                 rule.wmClass.contains(query, Qt::CaseInsensitive) ||
                                 rule.title.contains(query, Qt::CaseInsensitive) ||
                                 rule.decoColor.contains(query, Qt::CaseInsensitive) ||
                                 rule.summaryLine().contains(query, Qt::CaseInsensitive);
            if (!matched) {
                continue;
            }
        }
        filtered.push_back(rule);
    }

    const int oldCount = static_cast<int>(m_items.size());
    beginResetModel();
    m_items = std::move(filtered);
    endResetModel();

    if (oldCount != static_cast<int>(m_items.size())) {
        Q_EMIT countChanged();
    }
}

} // namespace PlasmaQoL
