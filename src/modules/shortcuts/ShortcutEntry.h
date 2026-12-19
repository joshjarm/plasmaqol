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

    /// Export shortcuts (all or customized-only) to a portable JSON bundle.
    static QByteArray exportToJson(const QVector<ShortcutAction>& actions, bool customizedOnly = false);

    /// Parse and validate an exported JSON shortcuts bundle.
    static ShortcutImportResult parseImportJson(const QByteArray& jsonBytes);
};

} // namespace PlasmaQoL
