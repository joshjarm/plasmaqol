// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct ShortcutAction {
    QString componentId;
    QString componentName;
    QString actionId;
    QString actionName;
    QStringList activeKeys;
    QStringList defaultKeys;
    bool isCustom = false;
    bool hasConflict = false;
    QStringList conflictDescriptions;
    bool isServiceShortcut = false;
    bool isCommandShortcut = false;
    QString commandExec;
    QString iconName;
    QString groupCategory; // "commands", "apps", "windows", "plasma", "media", "other"
    QString subCategory;   // For kwin: "windows", "desktops", "tiling", "effects"

    QString uniqueKey() const { return componentId + QLatin1Char('/') + actionId; }
    bool isAssigned() const { return !activeKeys.isEmpty(); }
};

struct ShortcutImportEntry {
    QString componentId;
    QString actionId;
    QStringList activeKeys;
};

struct ShortcutImportResult {
    bool ok = false;
    QString errorMessage;
    QVector<ShortcutImportEntry> entries;
};

class ShortcutConfigIO {
  public:
    static constexpr const char* kFormatId = "plasmaqol-shortcuts-export";
    static constexpr int kSchemaVersion = 1;

    /// Parse a KDE kglobalshortcutsrc file into ShortcutAction entries and compute conflict graph.
    static QVector<ShortcutAction> parseFile(const QString& filePath);

    /// Parse raw INI-like kglobalshortcutsrc text (unit-testable without filesystem).
    static QVector<ShortcutAction> parseText(const QString& content);

    /// Normalize a key sequence string (e.g. "meta+d" -> "Meta+D") for consistent matching.
    static QString normalizeKeySequence(const QString& raw);

    /// Recompute isCustom and cross-action conflict flags in place.
    static void computeConflicts(QVector<ShortcutAction>& actions);

    /// Classify a component into a clean human group ("commands", "apps", "windows", "plasma", "media", "other").
    static QString classifyGroup(const ShortcutAction& action);

    /// Classify a KWin action into a sub-category ("desktops", "tiling", "effects", "windows").
    static QString classifyKWinSubCategory(const ShortcutAction& action);

    /// Pick a clean KDE icon name for a known shortcut component.
    static QString iconForComponent(const QString& componentId, bool isCommandShortcut, bool isServiceShortcut);

    /// Export shortcuts (all or customized-only) to a portable JSON bundle.
    static QByteArray exportToJson(const QVector<ShortcutAction>& actions, bool customizedOnly = false);

    /// Parse and validate an exported JSON shortcuts bundle.
    static ShortcutImportResult parseImportJson(const QByteArray& jsonBytes);
};

} // namespace PlasmaQoL
