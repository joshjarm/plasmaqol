// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QJsonArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

/// A single local in-app shortcut action discovered from ~/.local/share/kxmlgui5/<app>/<file>.rc
struct KXmlGuiShortcutAction {
    QString appId;      // e.g. "konsole", "dolphin"
    QString appName;    // e.g. "Konsole", "Dolphin"
    QString appIcon;    // e.g. "utilities-terminal", "system-file-manager"
    QString rcFilePath; // Full path to the kxmlgui5 .rc file
    QString actionId;   // e.g. "new-tab", "open_terminal_here"
    QString actionName; // Humanized label, e.g. "New Tab", "Open Terminal Here"
    QString shortcut;   // Bound key sequence (empty if default/unset in ActionProperties)
    bool hasOverride = false;
};

/// An app-scoped custom command shortcut (fires only when the chosen app's window is focused)
struct AppScopedShortcut {
    QString id;                // Unique ID
    QString name;              // Display name, e.g. "Export PNG"
    QString command;           // Shell command / script to execute
    QString iconName;          // Icon name
    QString targetDesktopId;   // e.g. "org.blender.Blender.desktop"
    QString targetAppName;     // e.g. "Blender"
    QString targetWindowClass; // Lowercase short name from the .desktop ID, e.g. "blender"
    QString targetWmClass;     // StartupWMClass= of the app's .desktop file, if it has one
    QString keySequence;       // e.g. "Meta+Alt+E"
    QString runnerDesktopId;   // Generated net.local.plasmaqol-scoped-<id>.desktop in the kglobalaccel folder
};

class LocalShortcutsIO {
  public:
    static constexpr const char* kAppShortcutsScriptPluginId = "plasmaqol-app-shortcuts";

    static QString defaultKXmlGuiDir();
    static QString defaultAppShortcutsJsonPath();
    static QString defaultKWinScriptsDir();

    /// Scan ~/.local/share/kxmlgui5/*/*.rc for local KDE app shortcut definitions & overrides.
    static QVector<KXmlGuiShortcutAction> scanKXmlGuiShortcuts(const QString& kxmlguiDir);

    /// Write or clear a local shortcut override inside <ActionProperties scheme="Default"> of a kxmlgui5 .rc file.
    static bool writeKXmlGuiShortcut(const QString& rcFilePath, const QString& actionId, const QString& newShortcut,
                                     QString* errorOut = nullptr);

    /// Create a .rc file that holds nothing but shortcuts, for an app that has none yet. KDE merges its shortcuts into
    /// the app's own, newer file the next time the app starts. Does nothing if the file exists.
    static bool createKXmlGuiFile(const QString& rcFilePath, const QString& appId, QString* errorOut = nullptr);

    static QJsonArray appScopedShortcutsToJson(const QVector<AppScopedShortcut>& shortcuts);
    static QVector<AppScopedShortcut> appScopedShortcutsFromJson(const QJsonArray& arr);

    /// Read/write ~/.config/plasmaqol/app-shortcuts.json.
    static QVector<AppScopedShortcut> loadAppScopedShortcuts(const QString& jsonPath);
    static bool saveAppScopedShortcuts(const QString& jsonPath, const QVector<AppScopedShortcut>& shortcuts,
                                       QString* errorOut = nullptr);

    /// Derive a best-effort WM resourceClass match token from a .desktop ID (e.g. "org.blender.Blender.desktop" ->
    /// "blender").
    static QString deriveWindowClass(const QString& desktopId, const QString& appName);

    /// Convert a .desktop ID to the KGlobalAccel D-Bus /component/<name> path segment.
    static QString kglobalaccelComponentPath(const QString& desktopId);

    /// Generate and install the KWin 6 script that routes app-scoped shortcuts by focused window class.
    static QString generateAppScopedKWinScript(const QVector<AppScopedShortcut>& shortcuts);
    static bool installAppScopedKWinScript(const QString& kwinScriptsDir, const QString& kwinRcPath,
                                           const QVector<AppScopedShortcut>& shortcuts, QString* errorOut = nullptr);

    /// Check if a key sequence is a plain typing/editing key (like Ctrl+C / Ctrl+B) that should warn in app-scoped
    /// mode.
    static bool isPlainEditingKey(const QString& keySequence);
};

} // namespace PlasmaQoL
