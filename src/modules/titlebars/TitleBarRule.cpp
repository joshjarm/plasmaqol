// SPDX-License-Identifier: GPL-3.0-or-later

#include "TitleBarRule.h"

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStandardPaths>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

bool isValidRuleId(const QString& ruleId) {
    // KConfig keeps its own data in groups such as [$Version].
    if (ruleId.isEmpty() || ruleId == QLatin1StringView("General") || ruleId.startsWith(QLatin1Char('$'))) {
        return false;
    }
    return std::ranges::all_of(ruleId, [](const QChar ch) {
        return ch != QLatin1Char('[') && ch != QLatin1Char(']') && ch != QLatin1Char('\n') && ch != QLatin1Char('\r') &&
               ch != QLatin1Char(',');
    });
}

int clampMatchType(int value) {
    return std::clamp(value, 0, 3);
}

int clampRuleMode(int value) {
    return std::clamp(value, 0, 5);
}

int clampOpacity(int value) {
    return std::clamp(value, 10, 100);
}

QStringList validUniqueIds(const QStringList& ids) {
    QStringList unique;
    unique.reserve(ids.size());
    for (const QString& raw : ids) {
        const QString trimmed = raw.trimmed();
        if (isValidRuleId(trimmed) && !unique.contains(trimmed)) {
            unique.append(trimmed);
        }
    }
    return unique;
}

// Plasma 6.8 replaced the rules= list with Order=, and noborder with decorationpolicy. It still migrates files that
// have a rules= list, and deletes every rule missing from that list while doing so.
bool usesOrderList(const KConfig& cfg) {
    const KConfigGroup general = cfg.group(QStringLiteral("General"));
    if (!validUniqueIds(general.readEntry(QStringLiteral("rules"), QStringList{})).isEmpty()) {
        return false;
    }
    if (general.hasKey(QStringLiteral("Order"))) {
        return true;
    }
    return std::ranges::any_of(cfg.groupList(), [&cfg](const QString& id) {
        return isValidRuleId(id) && cfg.group(id).hasKey(QStringLiteral("decorationpolicyrule"));
    });
}

QStringList readActiveRuleIds(const KConfig& cfg) {
    const KConfigGroup general = cfg.group(QStringLiteral("General"));
    if (usesOrderList(cfg)) {
        // Entries without a group here are rules from the system-wide file, so they stay in the list.
        QStringList ids = validUniqueIds(general.readEntry(QStringLiteral("Order"), QStringList{}));
        // KWin also applies rules missing from the list, and puts them first.
        const QStringList groups = cfg.groupList();
        for (const QString& id : groups) {
            if (isValidRuleId(id) && !ids.contains(id)) {
                ids.prepend(id);
            }
        }
        return ids;
    }

    QStringList ids = validUniqueIds(general.readEntry(QStringLiteral("rules"), QStringList{}));

    // Fallback for legacy Plasma 5 numeric kwinrulesrc files where only count= is set.
    if (ids.isEmpty()) {
        const int count = general.readEntry(QStringLiteral("count"), 0);
        for (int i = 1; i <= count; ++i) {
            const QString numId = QString::number(i);
            if (cfg.hasGroup(numId)) {
                ids.append(numId);
            }
        }
    }
    return ids;
}

void writeActiveRuleIds(KConfig& cfg, const QStringList& ids, bool orderList) {
    KConfigGroup general = cfg.group(QStringLiteral("General"));
    if (orderList) {
        // Leave rules= and count= alone: empty values there hide the ones in the system-wide file.
        general.writeEntry(QStringLiteral("Order"), ids);
        return;
    }
    general.writeEntry(QStringLiteral("rules"), ids);
    general.writeEntry(QStringLiteral("count"), static_cast<int>(ids.size()));
}

bool isPolicy(const QString& policy, QLatin1StringView name) {
    return policy.compare(name, Qt::CaseInsensitive) == 0;
}

void readBorderRule(const KConfigGroup& grp, TitleBarRule& rule) {
    rule.noBorderRule = clampRuleMode(grp.readEntry(QStringLiteral("noborderrule"), 0));
    rule.noBorder = grp.readEntry(QStringLiteral("noborder"), false);
    if (rule.noBorderRule > 0) {
        return;
    }
    const QString policy = grp.readEntry(QStringLiteral("decorationpolicy"), QString());
    const bool none = isPolicy(policy, QLatin1StringView("none"));
    if (none || isPolicy(policy, QLatin1StringView("server"))) {
        rule.noBorderRule = clampRuleMode(grp.readEntry(QStringLiteral("decorationpolicyrule"), 0));
        rule.noBorder = none;
    }
}

QString applyModeTag(int mode) {
    if (mode == 1) {
        return i18n("Initially");
    }
    if (mode == 2) {
        return i18n("Force");
    }
    return i18n("Custom");
}

void writeOptionalBoolRule(KConfigGroup& grp, const char* valueKey, const char* ruleKey, int ruleMode, bool value) {
    if (ruleMode > 0) {
        grp.writeEntry(valueKey, value);
        grp.writeEntry(ruleKey, clampRuleMode(ruleMode));
    } else {
        grp.deleteEntry(valueKey);
        grp.deleteEntry(ruleKey);
    }
}

void writeOptionalStringRule(KConfigGroup& grp, const char* valueKey, const char* ruleKey, int ruleMode,
                             const QString& value) {
    if (ruleMode > 0 && !value.trimmed().isEmpty()) {
        grp.writeEntry(valueKey, value.trimmed());
        grp.writeEntry(ruleKey, clampRuleMode(ruleMode));
    } else {
        grp.deleteEntry(valueKey);
        grp.deleteEntry(ruleKey);
    }
}

void writeOptionalIntRule(KConfigGroup& grp, const char* valueKey, const char* ruleKey, int ruleMode, int value) {
    if (ruleMode > 0) {
        grp.writeEntry(valueKey, value);
        grp.writeEntry(ruleKey, clampRuleMode(ruleMode));
    } else {
        grp.deleteEntry(valueKey);
        grp.deleteEntry(ruleKey);
    }
}

void writeBorderRule(KConfigGroup& grp, const TitleBarRule& rule, bool orderList) {
    if (!orderList) {
        writeOptionalBoolRule(grp, "noborder", "noborderrule", rule.noBorderRule, rule.noBorder);
        return;
    }
    grp.deleteEntry("noborder");
    grp.deleteEntry("noborderrule");
    if (rule.noBorderRule > 0) {
        grp.writeEntry("decorationpolicy", rule.noBorder ? "none" : "server");
        grp.writeEntry("decorationpolicyrule", clampRuleMode(rule.noBorderRule));
        return;
    }
    // PlasmaQoL has no option for the other policies, so it keeps them.
    const QString policy = grp.readEntry("decorationpolicy", QString());
    if (isPolicy(policy, QLatin1StringView("none")) || isPolicy(policy, QLatin1StringView("server"))) {
        grp.deleteEntry("decorationpolicy");
        grp.deleteEntry("decorationpolicyrule");
    }
}

} // namespace

bool TitleBarRule::isTitleBarRelated() const {
    return noBorderRule > 0 || decoColorRule > 0 || aboveRule > 0 || skipTaskbarRule > 0 || opacityActiveRule > 0 ||
           opacityInactiveRule > 0 || blockCompositingRule > 0 || fullscreenRule > 0 || maximizeRule > 0;
}

QString TitleBarRule::matchLabel() const {
    auto modeName = [](int mode) -> QString {
        switch (mode) {
        case 1:
            return i18n("Exact");
        case 2:
            return i18n("Contains");
        case 3:
            return i18n("Regex");
        default:
            return i18n("Any");
        }
    };

    QStringList parts;
    if (wmClassMatch > 0 && !wmClass.isEmpty()) {
        parts.append(i18n("Class (%1): %2", modeName(wmClassMatch), wmClass));
    }
    if (titleMatch > 0 && !title.isEmpty()) {
        parts.append(i18n("Title (%1): %2", modeName(titleMatch), title));
    }
    if (parts.isEmpty()) {
        return i18n("Matches all windows");
    }
    return parts.join(QStringLiteral(" · "));
}

QString TitleBarRule::summaryLine() const {
    QStringList effects;
    if (noBorderRule > 0) {
        effects.append(noBorder ? i18n("Hide title bar (%1)", applyModeTag(noBorderRule))
                                : i18n("Force title bar (%1)", applyModeTag(noBorderRule)));
    }
    if (decoColorRule > 0 && !decoColor.isEmpty()) {
        effects.append(i18n("Theme: %1", decoColor));
    }
    if (aboveRule > 0) {
        effects.append(above ? i18n("Keep above") : i18n("Normal stacking"));
    }
    if (skipTaskbarRule > 0) {
        effects.append(skipTaskbar ? i18n("Skip taskbar") : i18n("Show in taskbar"));
    }
    if (opacityActiveRule > 0) {
        effects.append(i18n("Active %1%", opacityActive));
    }
    if (opacityInactiveRule > 0) {
        effects.append(i18n("Inactive %1%", opacityInactive));
    }
    if (blockCompositingRule > 0) {
        effects.append(blockCompositing ? i18n("Block compositing (low-latency)") : i18n("Keep compositing"));
    }
    if (fullscreenRule > 0) {
        effects.append(fullscreen ? i18n("Launch fullscreen") : i18n("Prevent fullscreen"));
    }
    if (maximizeRule > 0) {
        effects.append(maximize ? i18n("Launch maximized") : i18n("Prevent maximize"));
    }
    if (effects.isEmpty()) {
        return i18n("Custom KWin window rule (no title bar overrides)");
    }
    return effects.join(QStringLiteral(" · "));
}

QString TitleBarConfigIO::sanitizeBorderSize(const QString& value) {
    static const QStringList kAllowed = {
        QStringLiteral("None"),   QStringLiteral("NoSides"),  QStringLiteral("Tiny"),
        QStringLiteral("Normal"), QStringLiteral("Large"),    QStringLiteral("VeryLarge"),
        QStringLiteral("Huge"),   QStringLiteral("VeryHuge"), QStringLiteral("Oversized"),
    };
    return kAllowed.contains(value) ? value : QStringLiteral("Normal");
}

QString TitleBarConfigIO::sanitizeTitleAlignment(const QString& value) {
    static const QStringList kAllowed = {
        QStringLiteral("AlignLeft"),
        QStringLiteral("AlignCenter"),
        QStringLiteral("AlignCenterFullWidth"),
        QStringLiteral("AlignRight"),
    };
    return kAllowed.contains(value) ? value : QStringLiteral("AlignCenterFullWidth");
}

QString TitleBarConfigIO::sanitizeButtonSize(const QString& value) {
    static const QStringList kAllowed = {
        QStringLiteral("ButtonTiny"),  QStringLiteral("ButtonSmall"),     QStringLiteral("ButtonDefault"),
        QStringLiteral("ButtonLarge"), QStringLiteral("ButtonVeryLarge"),
    };
    return kAllowed.contains(value) ? value : QStringLiteral("ButtonDefault");
}

QVector<TitleBarRule> TitleBarConfigIO::readRules(const QString& kwinRulesPath) {
    QVector<TitleBarRule> out;
    if (kwinRulesPath.isEmpty() || !QFileInfo::exists(kwinRulesPath)) {
        return out;
    }

    const KConfig cfg(kwinRulesPath, KConfig::SimpleConfig);
    const QStringList ids = readActiveRuleIds(cfg);
    out.reserve(ids.size());

    for (const QString& id : ids) {
        if (!cfg.hasGroup(id)) {
            continue;
        }
        const KConfigGroup grp = cfg.group(id);
        TitleBarRule rule;
        rule.id = id;
        rule.description = grp.readEntry(QStringLiteral("Description"), QString()).trimmed();
        rule.wmClass = grp.readEntry(QStringLiteral("wmclass"), QString()).trimmed();
        rule.wmClassMatch = clampMatchType(grp.readEntry(QStringLiteral("wmclassmatch"), 0));
        rule.wmClassComplete = grp.readEntry(QStringLiteral("wmclasscomplete"), false);
        rule.title = grp.readEntry(QStringLiteral("title"), QString()).trimmed();
        rule.titleMatch = clampMatchType(grp.readEntry(QStringLiteral("titlematch"), 0));
        rule.windowTypes = grp.readEntry(QStringLiteral("types"), 1);

        readBorderRule(grp, rule);

        rule.decoColorRule = clampRuleMode(grp.readEntry(QStringLiteral("decocolorrule"), 0));
        rule.decoColor = grp.readEntry(QStringLiteral("decocolor"), QString()).trimmed();

        rule.aboveRule = clampRuleMode(grp.readEntry(QStringLiteral("aboverule"), 0));
        rule.above = grp.readEntry(QStringLiteral("above"), false);

        rule.skipTaskbarRule = clampRuleMode(grp.readEntry(QStringLiteral("skiptaskbarrule"), 0));
        rule.skipTaskbar = grp.readEntry(QStringLiteral("skiptaskbar"), false);

        rule.opacityActiveRule = clampRuleMode(grp.readEntry(QStringLiteral("opacityactiverule"), 0));
        rule.opacityActive = clampOpacity(grp.readEntry(QStringLiteral("opacityactive"), 100));

        rule.opacityInactiveRule = clampRuleMode(grp.readEntry(QStringLiteral("opacityinactiverule"), 0));
        rule.opacityInactive = clampOpacity(grp.readEntry(QStringLiteral("opacityinactive"), 100));

        rule.blockCompositingRule = clampRuleMode(grp.readEntry(QStringLiteral("blockcompositingrule"), 0));
        rule.blockCompositing = grp.readEntry(QStringLiteral("blockcompositing"), false);

        rule.fullscreenRule = clampRuleMode(grp.readEntry(QStringLiteral("fullscreenrule"), 0));
        rule.fullscreen = grp.readEntry(QStringLiteral("fullscreen"), false);

        rule.maximizeRule = clampRuleMode(grp.readEntry(QStringLiteral("maximizehorizrule"), 0));
        rule.maximize = grp.readEntry(QStringLiteral("maximizehoriz"), false);

        if (rule.description.isEmpty()) {
            rule.description = !rule.wmClass.isEmpty() ? rule.wmClass : i18n("Window rule %1", id);
        }

        out.push_back(std::move(rule));
    }

    return out;
}

bool TitleBarConfigIO::upsertRule(const QString& kwinRulesPath, const TitleBarRule& rule, QString* errorOut) {
    if (kwinRulesPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No kwinrulesrc path configured.");
        }
        return false;
    }
    if (!isValidRuleId(rule.id)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid window rule identifier.");
        }
        return false;
    }
    if (rule.description.trimmed().isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Rule description cannot be empty.");
        }
        return false;
    }

    const QFileInfo fi(kwinRulesPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create configuration directory %1.", fi.absolutePath());
        }
        return false;
    }

    KConfig cfg(kwinRulesPath, KConfig::SimpleConfig);
    const bool orderList = usesOrderList(cfg);
    QStringList ids = readActiveRuleIds(cfg);
    if (!ids.contains(rule.id)) {
        ids.append(rule.id);
    }
    writeActiveRuleIds(cfg, ids, orderList);

    KConfigGroup grp = cfg.group(rule.id);
    grp.writeEntry(QStringLiteral("Description"), rule.description.trimmed());

    if (rule.wmClassMatch > 0 && !rule.wmClass.trimmed().isEmpty()) {
        grp.writeEntry(QStringLiteral("wmclass"), rule.wmClass.trimmed());
        grp.writeEntry(QStringLiteral("wmclassmatch"), clampMatchType(rule.wmClassMatch));
        grp.writeEntry(QStringLiteral("wmclasscomplete"), rule.wmClassComplete);
    } else {
        grp.deleteEntry(QStringLiteral("wmclass"));
        grp.deleteEntry(QStringLiteral("wmclassmatch"));
        grp.deleteEntry(QStringLiteral("wmclasscomplete"));
    }

    if (rule.titleMatch > 0 && !rule.title.trimmed().isEmpty()) {
        grp.writeEntry(QStringLiteral("title"), rule.title.trimmed());
        grp.writeEntry(QStringLiteral("titlematch"), clampMatchType(rule.titleMatch));
    } else {
        grp.deleteEntry(QStringLiteral("title"));
        grp.deleteEntry(QStringLiteral("titlematch"));
    }

    grp.writeEntry(QStringLiteral("types"), rule.windowTypes > 0 ? rule.windowTypes : 1);

    writeBorderRule(grp, rule, orderList);
    writeOptionalStringRule(grp, "decocolor", "decocolorrule", rule.decoColorRule, rule.decoColor);
    writeOptionalBoolRule(grp, "above", "aboverule", rule.aboveRule, rule.above);
    writeOptionalBoolRule(grp, "skiptaskbar", "skiptaskbarrule", rule.skipTaskbarRule, rule.skipTaskbar);
    writeOptionalIntRule(grp, "opacityactive", "opacityactiverule", rule.opacityActiveRule,
                         clampOpacity(rule.opacityActive));
    writeOptionalIntRule(grp, "opacityinactive", "opacityinactiverule", rule.opacityInactiveRule,
                         clampOpacity(rule.opacityInactive));
    writeOptionalBoolRule(grp, "blockcompositing", "blockcompositingrule", rule.blockCompositingRule,
                          rule.blockCompositing);
    writeOptionalBoolRule(grp, "fullscreen", "fullscreenrule", rule.fullscreenRule, rule.fullscreen);
    writeOptionalBoolRule(grp, "maximizehoriz", "maximizehorizrule", rule.maximizeRule, rule.maximize);
    writeOptionalBoolRule(grp, "maximizevert", "maximizevertrule", rule.maximizeRule, rule.maximize);

    if (!cfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not save %1.", kwinRulesPath);
        }
        return false;
    }
    return true;
}

bool TitleBarConfigIO::deleteRule(const QString& kwinRulesPath, const QString& ruleId, QString* errorOut) {
    if (kwinRulesPath.isEmpty() || !isValidRuleId(ruleId)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid window rule identifier.");
        }
        return false;
    }

    KConfig cfg(kwinRulesPath, KConfig::SimpleConfig);
    const bool orderList = usesOrderList(cfg);
    QStringList ids = readActiveRuleIds(cfg);
    const bool hadId = ids.removeAll(ruleId) > 0;
    const bool hadGroup = cfg.hasGroup(ruleId);
    if (!hadId && !hadGroup) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Window rule not found.");
        }
        return false;
    }

    if (hadGroup) {
        cfg.deleteGroup(ruleId);
    }

    writeActiveRuleIds(cfg, ids, orderList);

    if (!cfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not update %1.", kwinRulesPath);
        }
        return false;
    }
    return true;
}

GlobalTitleBarSettings TitleBarConfigIO::readGlobalSettings(const QString& kwinRcPath, const QString& breezeRcPath) {
    GlobalTitleBarSettings settings;

    if (!kwinRcPath.isEmpty() && QFileInfo::exists(kwinRcPath)) {
        const KConfig kwinCfg(kwinRcPath, KConfig::SimpleConfig);
        const KConfigGroup windowsGrp = kwinCfg.group(QStringLiteral("Windows"));
        settings.borderlessMaximized = windowsGrp.readEntry(QStringLiteral("BorderlessMaximizedWindows"), false);

        const KConfigGroup decoGrp = kwinCfg.group(QStringLiteral("org.kde.kdecoration2"));
        settings.borderSizeAuto = decoGrp.readEntry(QStringLiteral("BorderSizeAuto"), true);
        settings.borderSize =
            sanitizeBorderSize(decoGrp.readEntry(QStringLiteral("BorderSize"), QStringLiteral("Normal")));
    }

    if (!breezeRcPath.isEmpty() && QFileInfo::exists(breezeRcPath)) {
        const KConfig breezeCfg(breezeRcPath, KConfig::SimpleConfig);
        const KConfigGroup windecoGrp = breezeCfg.group(QStringLiteral("Windeco"));
        settings.titleAlignment = sanitizeTitleAlignment(
            windecoGrp.readEntry(QStringLiteral("TitleAlignment"), QStringLiteral("AlignCenterFullWidth")));
        settings.buttonSize =
            sanitizeButtonSize(windecoGrp.readEntry(QStringLiteral("ButtonSize"), QStringLiteral("ButtonDefault")));
        settings.drawBorderOnMaximized = windecoGrp.readEntry(QStringLiteral("DrawBorderOnMaximizedWindows"), false);
        settings.drawBackgroundGradient = windecoGrp.readEntry(QStringLiteral("DrawBackgroundGradient"), false);
    }

    return settings;
}

bool TitleBarConfigIO::writeGlobalSettings(const QString& kwinRcPath, const QString& breezeRcPath,
                                           const GlobalTitleBarSettings& settings, QString* errorOut) {
    if (kwinRcPath.isEmpty() || breezeRcPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Configuration paths are not set.");
        }
        return false;
    }

    if (!QDir().mkpath(QFileInfo(kwinRcPath).absolutePath()) ||
        !QDir().mkpath(QFileInfo(breezeRcPath).absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create configuration directory.");
        }
        return false;
    }

    KConfig kwinCfg(kwinRcPath, KConfig::SimpleConfig);
    KConfigGroup windowsGrp = kwinCfg.group(QStringLiteral("Windows"));
    windowsGrp.writeEntry(QStringLiteral("BorderlessMaximizedWindows"), settings.borderlessMaximized);

    KConfigGroup decoGrp = kwinCfg.group(QStringLiteral("org.kde.kdecoration2"));
    decoGrp.writeEntry(QStringLiteral("BorderSize"), sanitizeBorderSize(settings.borderSize));
    decoGrp.writeEntry(QStringLiteral("BorderSizeAuto"), settings.borderSizeAuto);

    if (!kwinCfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not save %1.", kwinRcPath);
        }
        return false;
    }

    KConfig breezeCfg(breezeRcPath, KConfig::SimpleConfig);
    KConfigGroup windecoGrp = breezeCfg.group(QStringLiteral("Windeco"));
    windecoGrp.writeEntry(QStringLiteral("TitleAlignment"), sanitizeTitleAlignment(settings.titleAlignment));
    windecoGrp.writeEntry(QStringLiteral("ButtonSize"), sanitizeButtonSize(settings.buttonSize));
    windecoGrp.writeEntry(QStringLiteral("DrawBorderOnMaximizedWindows"), settings.drawBorderOnMaximized);
    windecoGrp.writeEntry(QStringLiteral("DrawBackgroundGradient"), settings.drawBackgroundGradient);

    if (!breezeCfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not save %1.", breezeRcPath);
        }
        return false;
    }

    return true;
}

QStringList TitleBarConfigIO::discoverColorSchemes(const QStringList& searchDirs) {
    QStringList dirs = searchDirs;
    if (dirs.isEmpty()) {
        const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (!dataHome.isEmpty()) {
            dirs.append(QDir(dataHome).filePath(QStringLiteral("color-schemes")));
        }
        dirs.append(QStringLiteral("/usr/local/share/color-schemes"));
        dirs.append(QStringLiteral("/usr/share/color-schemes"));
    }

    QSet<QString> names;
    for (const QString& dirPath : dirs) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList({QStringLiteral("*.colors")}, QDir::Files | QDir::Readable);
        for (const QString& fileName : files) {
            const QString base = QFileInfo(fileName).completeBaseName().trimmed();
            if (!base.isEmpty()) {
                names.insert(base);
            }
        }
    }

    QStringList sorted(names.cbegin(), names.cend());
    std::ranges::sort(
        sorted, [](const QString& a, const QString& b) { return QString::compare(a, b, Qt::CaseInsensitive) < 0; });
    return sorted;
}

QByteArray TitleBarConfigIO::exportToJson(const GlobalTitleBarSettings& globalSettings,
                                          const QVector<TitleBarRule>& rules) {
    QJsonObject globalObj;
    globalObj.insert(QStringLiteral("borderlessMaximized"), globalSettings.borderlessMaximized);
    globalObj.insert(QStringLiteral("borderSize"), sanitizeBorderSize(globalSettings.borderSize));
    globalObj.insert(QStringLiteral("borderSizeAuto"), globalSettings.borderSizeAuto);
    globalObj.insert(QStringLiteral("titleAlignment"), sanitizeTitleAlignment(globalSettings.titleAlignment));
    globalObj.insert(QStringLiteral("buttonSize"), sanitizeButtonSize(globalSettings.buttonSize));
    globalObj.insert(QStringLiteral("drawBorderOnMaximized"), globalSettings.drawBorderOnMaximized);
    globalObj.insert(QStringLiteral("drawBackgroundGradient"), globalSettings.drawBackgroundGradient);

    QJsonArray rulesArr;
    for (const TitleBarRule& rule : rules) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), rule.id);
        obj.insert(QStringLiteral("description"), rule.description);
        obj.insert(QStringLiteral("wmClass"), rule.wmClass);
        obj.insert(QStringLiteral("wmClassMatch"), clampMatchType(rule.wmClassMatch));
        obj.insert(QStringLiteral("wmClassComplete"), rule.wmClassComplete);
        obj.insert(QStringLiteral("title"), rule.title);
        obj.insert(QStringLiteral("titleMatch"), clampMatchType(rule.titleMatch));
        obj.insert(QStringLiteral("windowTypes"), rule.windowTypes);
        obj.insert(QStringLiteral("noBorderRule"), clampRuleMode(rule.noBorderRule));
        obj.insert(QStringLiteral("noBorder"), rule.noBorder);
        obj.insert(QStringLiteral("decoColorRule"), clampRuleMode(rule.decoColorRule));
        obj.insert(QStringLiteral("decoColor"), rule.decoColor);
        obj.insert(QStringLiteral("aboveRule"), clampRuleMode(rule.aboveRule));
        obj.insert(QStringLiteral("above"), rule.above);
        obj.insert(QStringLiteral("skipTaskbarRule"), clampRuleMode(rule.skipTaskbarRule));
        obj.insert(QStringLiteral("skipTaskbar"), rule.skipTaskbar);
        obj.insert(QStringLiteral("opacityActiveRule"), clampRuleMode(rule.opacityActiveRule));
        obj.insert(QStringLiteral("opacityActive"), clampOpacity(rule.opacityActive));
        obj.insert(QStringLiteral("opacityInactiveRule"), clampRuleMode(rule.opacityInactiveRule));
        obj.insert(QStringLiteral("opacityInactive"), clampOpacity(rule.opacityInactive));
        obj.insert(QStringLiteral("blockCompositingRule"), clampRuleMode(rule.blockCompositingRule));
        obj.insert(QStringLiteral("blockCompositing"), rule.blockCompositing);
        obj.insert(QStringLiteral("fullscreenRule"), clampRuleMode(rule.fullscreenRule));
        obj.insert(QStringLiteral("fullscreen"), rule.fullscreen);
        obj.insert(QStringLiteral("maximizeRule"), clampRuleMode(rule.maximizeRule));
        obj.insert(QStringLiteral("maximize"), rule.maximize);
        rulesArr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kFormatId));
    root.insert(QStringLiteral("version"), kSchemaVersion);
    root.insert(QStringLiteral("global"), globalObj);
    root.insert(QStringLiteral("rules"), rulesArr);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

TitleBarImportResult TitleBarConfigIO::parseImportJson(const QByteArray& jsonBytes) {
    TitleBarImportResult result;
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        result.errorMessage = i18n("Invalid JSON file: %1", parseErr.errorString());
        return result;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        result.errorMessage = i18n("This file is not a PlasmaQoL Title Bars export.");
        return result;
    }
    if (root.value(QStringLiteral("version")).toInt() != kSchemaVersion) {
        result.errorMessage = i18n("Unsupported Title Bars export version.");
        return result;
    }

    if (root.value(QStringLiteral("global")).isObject()) {
        const QJsonObject g = root.value(QStringLiteral("global")).toObject();
        result.hasGlobalSettings = true;
        result.globalSettings.borderlessMaximized = g.value(QStringLiteral("borderlessMaximized")).toBool(false);
        result.globalSettings.borderSize = sanitizeBorderSize(g.value(QStringLiteral("borderSize")).toString());
        result.globalSettings.borderSizeAuto = g.value(QStringLiteral("borderSizeAuto")).toBool(false);
        result.globalSettings.titleAlignment =
            sanitizeTitleAlignment(g.value(QStringLiteral("titleAlignment")).toString());
        result.globalSettings.buttonSize = sanitizeButtonSize(g.value(QStringLiteral("buttonSize")).toString());
        result.globalSettings.drawBorderOnMaximized = g.value(QStringLiteral("drawBorderOnMaximized")).toBool(false);
        result.globalSettings.drawBackgroundGradient = g.value(QStringLiteral("drawBackgroundGradient")).toBool(false);
    }

    const QJsonArray arr = root.value(QStringLiteral("rules")).toArray();
    for (const auto& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        TitleBarRule rule;
        rule.id = obj.value(QStringLiteral("id")).toString().trimmed();
        rule.description = obj.value(QStringLiteral("description")).toString().trimmed();
        rule.wmClass = obj.value(QStringLiteral("wmClass")).toString().trimmed();
        rule.wmClassMatch = clampMatchType(obj.value(QStringLiteral("wmClassMatch")).toInt(1));
        rule.wmClassComplete = obj.value(QStringLiteral("wmClassComplete")).toBool(false);
        rule.title = obj.value(QStringLiteral("title")).toString().trimmed();
        rule.titleMatch = clampMatchType(obj.value(QStringLiteral("titleMatch")).toInt(0));
        rule.windowTypes = obj.value(QStringLiteral("windowTypes")).toInt(1);

        rule.noBorderRule = clampRuleMode(obj.value(QStringLiteral("noBorderRule")).toInt(0));
        rule.noBorder = obj.value(QStringLiteral("noBorder")).toBool(false);
        rule.decoColorRule = clampRuleMode(obj.value(QStringLiteral("decoColorRule")).toInt(0));
        rule.decoColor = obj.value(QStringLiteral("decoColor")).toString().trimmed();
        rule.aboveRule = clampRuleMode(obj.value(QStringLiteral("aboveRule")).toInt(0));
        rule.above = obj.value(QStringLiteral("above")).toBool(false);
        rule.skipTaskbarRule = clampRuleMode(obj.value(QStringLiteral("skipTaskbarRule")).toInt(0));
        rule.skipTaskbar = obj.value(QStringLiteral("skipTaskbar")).toBool(false);
        rule.opacityActiveRule = clampRuleMode(obj.value(QStringLiteral("opacityActiveRule")).toInt(0));
        rule.opacityActive = clampOpacity(obj.value(QStringLiteral("opacityActive")).toInt(100));
        rule.opacityInactiveRule = clampRuleMode(obj.value(QStringLiteral("opacityInactiveRule")).toInt(0));
        rule.opacityInactive = clampOpacity(obj.value(QStringLiteral("opacityInactive")).toInt(100));
        rule.blockCompositingRule = clampRuleMode(obj.value(QStringLiteral("blockCompositingRule")).toInt(0));
        rule.blockCompositing = obj.value(QStringLiteral("blockCompositing")).toBool(false);
        rule.fullscreenRule = clampRuleMode(obj.value(QStringLiteral("fullscreenRule")).toInt(0));
        rule.fullscreen = obj.value(QStringLiteral("fullscreen")).toBool(false);
        rule.maximizeRule = clampRuleMode(obj.value(QStringLiteral("maximizeRule")).toInt(0));
        rule.maximize = obj.value(QStringLiteral("maximize")).toBool(false);

        if (!isValidRuleId(rule.id) || rule.description.isEmpty()) {
            continue;
        }
        result.rules.push_back(std::move(rule));
    }

    result.ok = true;
    return result;
}

} // namespace PlasmaQoL
