// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QString>
#include <QStringList>

class KConfig;

namespace PlasmaQoL {

/// The Activities page keeps one rule per app in kwinrulesrc, named after the app with this in front.
inline constexpr QLatin1StringView kActivityRulePrefix("plasmaqol-activity-");

/// How KWin applies a rule: the number stored in keys such as aboverule=.
enum RuleMode { Unused, DoNotAffect, Force, ApplyInitially, Remember, ApplyNow, ForceTemporarily };

bool isValidRuleId(const QString& ruleId);

/// Plasma 6.8 replaced the rules= list with Order=, and noborder with decorationpolicy. It still migrates files that
/// have a rules= list, and deletes every rule missing from that list while doing so.
bool usesOrderList(const KConfig& cfg);
QStringList readActiveRuleIds(const KConfig& cfg);
void writeActiveRuleIds(KConfig& cfg, const QStringList& ids, bool orderList);

} // namespace PlasmaQoL
