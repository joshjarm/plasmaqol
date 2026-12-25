// SPDX-License-Identifier: GPL-3.0-or-later

#include "ActivityRule.h"

#include <algorithm>

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"
#include "KWinRules.h"

namespace PlasmaQoL {

namespace {

// Values KWin uses in kwinrulesrc.
constexpr int kMatchRegularExpression = 3;
constexpr int kNormalWindowsAndDialogs = 0x21;
// "Apply Initially" leaves X11 windows in the current activity too, and skips windows that are already open.
constexpr int kForce = 2;

} // namespace

QVector<ActivityRule> ActivityRuleIO::readRules(const QString& kwinRulesPath) {
    QVector<ActivityRule> rules;
    const KConfig cfg(kwinRulesPath, KConfig::SimpleConfig);
    const QStringList ids = readActiveRuleIds(cfg);
    for (const QString& id : ids) {
        if (!id.startsWith(kActivityRulePrefix) || !cfg.hasGroup(id)) {
            continue;
        }
        const KConfigGroup group = cfg.group(id);
        rules.append({
            .appId = id.mid(kActivityRulePrefix.size()),
            .name = group.readEntry("Description", QString()),
            .windowPattern = group.readEntry("wmclass", QString()),
            .activities = group.readEntry("activity", QStringList()),
        });
    }
    return rules;
}

bool ActivityRuleIO::writeRules(const QString& kwinRulesPath, const QVector<ActivityRule>& rules, QString* errorOut) {
    const auto fail = [errorOut](const QString& message) {
        if (errorOut != nullptr) {
            *errorOut = message;
        }
        return false;
    };
    const QVector<ActivityRule> before = readRules(kwinRulesPath);
    if (before == rules) {
        return true;
    }
    for (const ActivityRule& rule : rules) {
        if (!isValidRuleId(kActivityRulePrefix + rule.appId) || rule.windowPattern.isEmpty() ||
            rule.activities.isEmpty()) {
            return fail(i18n("%1 can't be put in an activity.", rule.name));
        }
    }
    if (!QDir().mkpath(QFileInfo(kwinRulesPath).absolutePath())) {
        return fail(i18n("Could not save %1.", kwinRulesPath));
    }

    KConfig cfg(kwinRulesPath, KConfig::SimpleConfig);
    const bool orderList = usesOrderList(cfg);
    QStringList ids = readActiveRuleIds(cfg);
    for (const ActivityRule& old : before) {
        if (std::ranges::none_of(rules, [&old](const ActivityRule& rule) { return rule.appId == old.appId; })) {
            ids.removeAll(kActivityRulePrefix + old.appId);
            cfg.deleteGroup(kActivityRulePrefix + old.appId);
        }
    }
    for (const ActivityRule& rule : rules) {
        const QString id = kActivityRulePrefix + rule.appId;
        if (!ids.contains(id)) {
            ids.append(id);
        }
        KConfigGroup group = cfg.group(id);
        group.writeEntry("Description", rule.name);
        group.writeEntry("wmclass", rule.windowPattern);
        group.writeEntry("wmclassmatch", kMatchRegularExpression);
        group.writeEntry("wmclasscomplete", false);
        group.writeEntry("types", kNormalWindowsAndDialogs);
        group.writeEntry("activity", rule.activities);
        group.writeEntry("activityrule", kForce);
    }
    writeActiveRuleIds(cfg, ids, orderList);
    return saveSettings(cfg, errorOut);
}

QString ActivityRuleIO::programOf(const QString& execLine) {
    QStringList args = QProcess::splitCommand(execLine);
    const auto baseName = [](const QString& path) { return path.section(QLatin1Char('/'), -1); };
    if (!args.isEmpty() && baseName(args.constFirst()) == QLatin1StringView("env")) {
        args.removeFirst();
        while (!args.isEmpty() && args.constFirst().contains(QLatin1Char('='))) {
            args.removeFirst();
        }
    }
    if (args.isEmpty()) {
        return {};
    }

    const QString program = baseName(args.constFirst());
    if (program == QLatin1StringView("flatpak")) {
        static constexpr QLatin1StringView kCommand("--command=");
        const auto command = std::ranges::find_if(args, [](const QString& arg) { return arg.startsWith(kCommand); });
        return command != args.cend() ? programOf(command->mid(kCommand.size())) : QString();
    }
    static const QRegularExpression kRunsOtherApps(
        QStringLiteral("^(ba|z|fi|da)?sh$|^python[0-9.]*$|^(java|wine|steam|xdg-open|gtk-launch|pkexec|podman|konsole|"
                       "distrobox(-enter)?|toolbox|electron[0-9]*)$"));
    return kRunsOtherApps.match(program).hasMatch() ? QString() : program;
}

QStringList ActivityRuleIO::windowClasses(const DesktopAppEntry& app, bool ownProgram) {
    // Wayland apps and most others name their windows after the launcher, X11 apps often after the program.
    QStringList classes{app.desktopId.chopped(8)}; // ".desktop"
    if (!app.windowClass.isEmpty()) {
        classes.append(app.windowClass);
    }
    static const QRegularExpression kSteamGame(QStringLiteral("steam://rungameid/([0-9]+)"));
    if (const QRegularExpressionMatch game = kSteamGame.match(app.execLine); game.hasMatch()) {
        classes.append(QStringLiteral("steam_app_") + game.captured(1));
    }
    const QString program = programOf(app.execLine);
    if (ownProgram && !program.isEmpty()) {
        classes.append(program);
    }
    return classes;
}

QString ActivityRuleIO::patternFor(const QStringList& windowClasses) {
    QStringList parts;
    for (const QString& windowClass : windowClasses) {
        const QString part = QRegularExpression::escape(windowClass);
        if (!part.isEmpty() && !parts.contains(part, Qt::CaseInsensitive)) {
            parts.append(part);
        }
    }
    return parts.isEmpty() ? QString() : QStringLiteral("(?i)^(%1)$").arg(parts.join(QLatin1Char('|')));
}

QString ActivityRuleIO::withWindowClass(const QString& pattern, const QString& windowClass) {
    if (matches(pattern, windowClass)) {
        return pattern;
    }
    static constexpr QLatin1StringView kStart("(?i)^(");
    static constexpr QLatin1StringView kEnd(")$");
    if (!pattern.startsWith(kStart) || !pattern.endsWith(kEnd)) {
        return patternFor({windowClass}); // Not one of ours, for example edited by hand
    }
    return pattern.chopped(kEnd.size()) + QLatin1Char('|') + QRegularExpression::escape(windowClass) + kEnd;
}

bool ActivityRuleIO::matches(const QString& pattern, const QString& windowClass) {
    return !pattern.isEmpty() && QRegularExpression(pattern).match(windowClass).hasMatch();
}

} // namespace PlasmaQoL
