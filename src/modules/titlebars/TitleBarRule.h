// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "KWinRules.h"

namespace PlasmaQoL {

/// KWin does not store the types of a rule that applies to every type.
inline constexpr int kAllWindowTypes = -1;

struct TitleBarRule {
    QString id;           // KWin rule group ID (UUID without braces or legacy numeric ID)
    QString description;  // Human-readable label shown in KWin Window Rules & PlasmaQoL
    QString wmClass;      // Application window class (resourceClass / WM_CLASS)
    int wmClassMatch = 1; // 0=Unimportant, 1=Exact, 2=Substring, 3=RegExp
    bool wmClassComplete = false;
    QString title;       // Optional window title matcher
    int titleMatch = 0;  // 0=Unimportant, 1=Exact, 2=Substring, 3=RegExp
    int windowTypes = 1; // Bitmask (1 = Normal windows, kAllWindowTypes = every type)

    // Title bar & decoration rules. Each ...Rule is a RuleMode.
    int noBorderRule = 0;
    bool noBorder = false;

    int decoColorRule = 0;
    QString decoColor;

    int aboveRule = 0;
    bool above = false;

    int skipTaskbarRule = 0;
    bool skipTaskbar = false;

    int opacityActiveRule = 0;
    int opacityActive = 100;

    int opacityInactiveRule = 0;
    int opacityInactive = 100;

    // Expanded window behavior rules (Bazzite / gaming QoL)
    int blockCompositingRule = 0;
    bool blockCompositing = false;

    int fullscreenRule = 0;
    bool fullscreen = false;

    int maximizeRule = 0;
    bool maximize = false;

    bool isTitleBarRelated() const;
    bool isBorderless() const { return noBorderRule > DoNotAffect && noBorder; }
    bool forcesTitleBar() const { return noBorderRule > DoNotAffect && !noBorder; }
    QString matchLabel() const;
    QString summaryLine() const;
};

struct GlobalTitleBarSettings {
    bool borderlessMaximized = false;
    QString borderSize = QStringLiteral("Normal");
    bool borderSizeAuto = true;
    QString titleAlignment = QStringLiteral("AlignCenterFullWidth");
    QString buttonSize = QStringLiteral("ButtonDefault");
    bool drawBorderOnMaximized = false;
    bool drawBackgroundGradient = false;

    bool operator==(const GlobalTitleBarSettings&) const = default;
};

struct TitleBarImportResult {
    bool ok = false;
    QString errorMessage;
    bool hasGlobalSettings = false;
    GlobalTitleBarSettings globalSettings;
    QVector<TitleBarRule> rules;
};

class TitleBarConfigIO {
  public:
    static constexpr const char* kFormatId = "plasmaqol-titlebars-export";
    static constexpr int kSchemaVersion = 1;

    /// Read all active KWin rules from kwinrulesrc ([General] Order= since Plasma 6.8, rules= / count= before).
    static QVector<TitleBarRule> readRules(const QString& kwinRulesPath);

    /// Insert or update a single rule in kwinrulesrc, preserving unrelated keys in existing rule groups.
    static bool upsertRule(const QString& kwinRulesPath, const TitleBarRule& rule, QString* errorOut = nullptr);

    /// Add a copy of a rule, including the settings that PlasmaQoL has no option for.
    static bool copyRule(const QString& kwinRulesPath, const QString& fromId, const QString& newId,
                         const QString& description, QString* errorOut = nullptr);

    /// Remove a rule from the [General] list and delete its group from kwinrulesrc.
    static bool deleteRule(const QString& kwinRulesPath, const QString& ruleId, QString* errorOut = nullptr);

    /// Read global KWin & Breeze title bar settings from kwinrc and breezerc.
    static GlobalTitleBarSettings readGlobalSettings(const QString& kwinRcPath, const QString& breezeRcPath);

    /// Persist global KWin & Breeze title bar settings to kwinrc and breezerc.
    static bool writeGlobalSettings(const QString& kwinRcPath, const QString& breezeRcPath,
                                    const GlobalTitleBarSettings& settings, QString* errorOut = nullptr);

    /// Discover installed KDE color scheme names (e.g. BreezeDark, BreezeLight).
    static QStringList discoverColorSchemes(const QStringList& searchDirs = {});

    /// Sanitize option enums to valid KWin/Breeze values.
    static QString sanitizeBorderSize(const QString& value);
    static QString sanitizeTitleAlignment(const QString& value);
    static QString sanitizeButtonSize(const QString& value);

    /// A rule as exported, and as the edit dialog gets it.
    static QJsonObject toJson(const TitleBarRule& rule);
    static TitleBarRule fromJson(const QJsonObject& obj);

    /// Portable JSON export/import for global settings + rules.
    static QByteArray exportToJson(const GlobalTitleBarSettings& globalSettings, const QVector<TitleBarRule>& rules);
    static TitleBarImportResult parseImportJson(const QByteArray& jsonBytes);
};

} // namespace PlasmaQoL
