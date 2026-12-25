// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>

namespace PlasmaQoL {

struct KonsoleProfile {
    QString filePath;  // Where it was read from, empty for a new or imported profile
    QString fileName;  // e.g. "Profile 1.profile"
    QString name;      // [General] Name=
    QString command;   // [General] Command= (empty = default login shell)
    QString directory; // [General] Directory=
    QString colorScheme = QStringLiteral("Breeze");
    QString fontFamily = QStringLiteral("Monospace");
    int fontSize = 11;
    int cursorShape = 0; // 0=Block, 1=I-Beam, 2=Underline
    bool blinkingCursor = false;
    int historyMode = 1; // 0=None, 1=Fixed, 2=Unlimited
    int historySize = 10000;
    int terminalMargin = 1;
    bool isDefault = false;
    bool isUserOwned = true;
};

struct ShellKeybindOptions {
    bool historyPrefixSearch = false;       // Up/Down arrow searches history by typed prefix
    bool caseInsensitiveCompletion = false; // Tab completion ignores case
    bool singleTabCompletion = false;       // Show completions on first Tab press
    bool coloredCompletion = false;         // Colorize completion candidates & file type markers
    bool ctrlArrowWordJump = false;         // Ctrl+Left / Ctrl+Right word movement
    bool ctrlBackspaceKillWord = false;     // Ctrl+Backspace deletes previous word
    bool disableBell = false;               // Disable terminal audible/visible bell
    bool enhancedBashHistory = false;       // Large deduplicated cross-session Bash history

    int activeCount() const;
    bool operator==(const ShellKeybindOptions&) const = default;
};

struct TerminalImportResult {
    bool ok = false;
    QString errorMessage;
    bool hasKeybinds = false;
    ShellKeybindOptions keybinds;
    QVector<KonsoleProfile> profiles;
};

class TerminalConfigIO {
  public:
    static constexpr const char* kFormatId = "plasmaqol-terminal-export";
    static constexpr int kSchemaVersion = 1;
    static constexpr const char* kBlockStart = "# >>> PlasmaQoL Terminal & Keys >>>";
    static constexpr const char* kBlockEnd = "# <<< PlasmaQoL Terminal & Keys <<<";

    /// Scan Konsole profiles across user & system directories, tagging DefaultProfile from konsolerc.
    static QVector<KonsoleProfile> scanProfiles(const QString& userKonsoleDir, const QStringList& systemKonsoleDirs,
                                                const QString& konsoleRcPath);

    /// Discover built-in + installed Konsole color schemes.
    static QStringList discoverColorSchemes(const QString& userKonsoleDir, const QStringList& systemKonsoleDirs);

    /// Generate a safe .profile file name from a human-readable profile name.
    static QString sanitizeProfileFileName(const QString& name);

    /// Create or update a user Konsole .profile while preserving unknown keys in existing files.
    static bool writeProfile(const QString& userKonsoleDir, const KonsoleProfile& profile, QString* errorOut = nullptr);

    /// Delete a user-owned .profile from userKonsoleDir (rejects traversal or non-existent files).
    static bool deleteProfile(const QString& userKonsoleDir, const QString& fileName, QString* errorOut = nullptr);

    /// Update [Desktop Entry] DefaultProfile= in konsolerc.
    static bool setDefaultProfile(const QString& konsoleRcPath, const QString& fileName, QString* errorOut = nullptr);

    /// Render the fenced Readline (~/.inputrc) and Bash (~/.bashrc) snippets for the selected options.
    static QString renderInputRcSnippet(const ShellKeybindOptions& opts);
    static QString renderBashRcSnippet(const ShellKeybindOptions& opts);

    /// Parse active PlasmaQoL-managed keybind options from ~/.inputrc and ~/.bashrc.
    static ShellKeybindOptions readShellKeybinds(const QString& inputRcPath, const QString& bashRcPath);

    /// Safely upsert or remove the fenced PlasmaQoL block in ~/.inputrc and ~/.bashrc without touching user lines.
    static bool writeShellKeybinds(const QString& inputRcPath, const QString& bashRcPath,
                                   const ShellKeybindOptions& opts, QString* errorOut = nullptr);

    /// Portable JSON export/import.
    static QByteArray exportToJson(const QVector<KonsoleProfile>& profiles, const ShellKeybindOptions& keybinds);
    static TerminalImportResult parseImportJson(const QByteArray& jsonBytes);
};

} // namespace PlasmaQoL
