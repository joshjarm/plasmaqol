// SPDX-License-Identifier: GPL-3.0-or-later

#include "TerminalConfig.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

bool isSafeProfileFileName(const QString& fileName) {
    if (fileName.isEmpty() || !fileName.endsWith(QLatin1StringView(".profile"))) {
        return false;
    }
    if (fileName.contains(QLatin1Char('/')) || fileName.contains(QLatin1Char('\\')) ||
        fileName.contains(QLatin1StringView(".."))) {
        return false;
    }
    return true;
}

KonsoleProfile parseProfileFile(const QString& filePath, const QString& fileName, bool userOwned) {
    const KConfig cfg(filePath, KConfig::SimpleConfig);
    const KConfigGroup general = cfg.group(QStringLiteral("General"));
    const KConfigGroup appearance = cfg.group(QStringLiteral("Appearance"));
    const KConfigGroup scrolling = cfg.group(QStringLiteral("Scrolling"));
    const KConfigGroup cursor = cfg.group(QStringLiteral("Cursor Options"));
    const KConfigGroup features = cfg.group(QStringLiteral("Terminal Features"));

    KonsoleProfile prof;
    prof.fileName = fileName;
    prof.isUserOwned = userOwned;
    prof.name = general.readEntry(QStringLiteral("Name"), QFileInfo(fileName).completeBaseName()).trimmed();
    if (prof.name.isEmpty()) {
        prof.name = QFileInfo(fileName).completeBaseName();
    }
    prof.command = general.readEntry(QStringLiteral("Command"), QString()).trimmed();
    prof.directory = general.readEntry(QStringLiteral("Directory"), QString()).trimmed();
    prof.terminalMargin = std::clamp(general.readEntry(QStringLiteral("TerminalMargin"), 1), 0, 24);

    prof.colorScheme = appearance.readEntry(QStringLiteral("ColorScheme"), QStringLiteral("Breeze")).trimmed();
    if (prof.colorScheme.isEmpty()) {
        prof.colorScheme = QStringLiteral("Breeze");
    }

    const QString rawFont = appearance.readEntry(QStringLiteral("Font"), QString()).trimmed();
    if (!rawFont.isEmpty()) {
        QFont f;
        if (f.fromString(rawFont)) {
            if (!f.family().trimmed().isEmpty()) {
                prof.fontFamily = f.family().trimmed();
            }
            if (f.pointSize() > 0) {
                prof.fontSize = std::clamp(f.pointSize(), 6, 36);
            }
        }
    }

    prof.cursorShape = std::clamp(cursor.readEntry(QStringLiteral("CursorShape"), 0), 0, 2);
    prof.blinkingCursor = features.readEntry(QStringLiteral("BlinkingCursorEnabled"), false);
    prof.historyMode = std::clamp(scrolling.readEntry(QStringLiteral("HistoryMode"), 1), 0, 2);
    prof.historySize = std::clamp(scrolling.readEntry(QStringLiteral("HistorySize"), 10000), 100, 1000000);
    return prof;
}

QString extractManagedBlock(const QString& content) {
    const QString startTag = QString::fromLatin1(TerminalConfigIO::kBlockStart);
    const QString endTag = QString::fromLatin1(TerminalConfigIO::kBlockEnd);
    const qsizetype startIdx = content.indexOf(startTag);
    if (startIdx < 0) {
        return {};
    }
    const qsizetype endIdx = content.indexOf(endTag, startIdx + startTag.size());
    if (endIdx < 0) {
        return {};
    }
    return content.mid(startIdx, (endIdx + endTag.size()) - startIdx);
}

bool upsertManagedBlock(const QString& filePath, const QString& innerSnippet, QString* errorOut) {
    const QString startTag = QString::fromLatin1(TerminalConfigIO::kBlockStart);
    const QString endTag = QString::fromLatin1(TerminalConfigIO::kBlockEnd);

    QString existing;
    if (QFileInfo::exists(filePath)) {
        QFile in(filePath);
        if (!in.open(QIODevice::ReadOnly | QIODevice::Text)) {
            if (errorOut != nullptr) {
                *errorOut = i18n("Could not read %1: %2", filePath, in.errorString());
            }
            return false;
        }
        existing = QString::fromUtf8(in.readAll());
    }

    // Strip any existing managed block cleanly (handling orphaned start markers without deleting user content).
    QString stripped = existing;
    const qsizetype startIdx = stripped.indexOf(startTag);
    if (startIdx >= 0) {
        const qsizetype endIdx = stripped.indexOf(endTag, startIdx + startTag.size());
        if (endIdx >= 0) {
            qsizetype cutStart = startIdx;
            if (cutStart > 0 && stripped.at(cutStart - 1) == QLatin1Char('\n')) {
                --cutStart;
            }
            qsizetype cutEnd = endIdx + endTag.size();
            if (cutEnd < stripped.size() && stripped.at(cutEnd) == QLatin1Char('\n')) {
                ++cutEnd;
            }
            stripped.remove(cutStart, cutEnd - cutStart);
        } else {
            qsizetype lineEnd = stripped.indexOf(QLatin1Char('\n'), startIdx);
            if (lineEnd < 0) {
                lineEnd = stripped.size();
            } else {
                ++lineEnd;
            }
            stripped.remove(startIdx, lineEnd - startIdx);
        }
    }

    QString updated = stripped;
    if (!innerSnippet.trimmed().isEmpty()) {
        if (!updated.isEmpty() && !updated.endsWith(QLatin1Char('\n'))) {
            updated.append(QLatin1Char('\n'));
        }
        if (!updated.isEmpty() && !updated.endsWith(QLatin1StringView("\n\n"))) {
            updated.append(QLatin1Char('\n'));
        }
        updated.append(startTag);
        updated.append(QLatin1Char('\n'));
        updated.append(innerSnippet.trimmed());
        updated.append(QLatin1Char('\n'));
        updated.append(endTag);
        updated.append(QLatin1Char('\n'));
    } else if (!QFileInfo::exists(filePath)) {
        // Nothing to write and file does not exist yet — leave disk clean.
        return true;
    }

    const QFileInfo fi(filePath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create directory %1.", fi.absolutePath());
        }
        return false;
    }

    QFile out(filePath);
    const QByteArray bytes = updated.toUtf8();
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(bytes) != bytes.size()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not write %1: %2", filePath, out.errorString());
        }
        return false;
    }
    return true;
}

} // namespace

int ShellKeybindOptions::activeCount() const {
    return static_cast<int>(historyPrefixSearch) + static_cast<int>(caseInsensitiveCompletion) +
           static_cast<int>(singleTabCompletion) + static_cast<int>(coloredCompletion) +
           static_cast<int>(ctrlArrowWordJump) + static_cast<int>(ctrlBackspaceKillWord) +
           static_cast<int>(disableBell) + static_cast<int>(enhancedBashHistory);
}

QString TerminalConfigIO::sanitizeProfileFileName(const QString& name) {
    QString clean = name.trimmed();
    clean.replace(QLatin1Char('/'), QLatin1Char('-'));
    clean.replace(QLatin1Char('\\'), QLatin1Char('-'));
    while (clean.contains(QLatin1StringView(".."))) {
        clean.replace(QStringLiteral(".."), QStringLiteral("_"));
    }
    while (clean.endsWith(QLatin1Char('.'))) {
        clean.chop(1);
    }
    if (clean.isEmpty()) {
        clean = QStringLiteral("Profile");
    }
    if (!clean.endsWith(QLatin1StringView(".profile"))) {
        clean.append(QStringLiteral(".profile"));
    }
    return clean;
}

QVector<KonsoleProfile> TerminalConfigIO::scanProfiles(const QString& userKonsoleDir,
                                                       const QStringList& systemKonsoleDirs,
                                                       const QString& konsoleRcPath) {
    QString defaultFile;
    if (!konsoleRcPath.isEmpty() && QFileInfo::exists(konsoleRcPath)) {
        const KConfig rc(konsoleRcPath, KConfig::SimpleConfig);
        defaultFile =
            rc.group(QStringLiteral("Desktop Entry")).readEntry(QStringLiteral("DefaultProfile"), QString()).trimmed();
    }

    QVector<KonsoleProfile> profiles;
    QSet<QString> seenFiles;

    if (!userKonsoleDir.isEmpty()) {
        const QDir dir(userKonsoleDir);
        if (dir.exists()) {
            const QStringList files = dir.entryList({QStringLiteral("*.profile")}, QDir::Files | QDir::Readable);
            for (const QString& fileName : files) {
                if (!isSafeProfileFileName(fileName) || seenFiles.contains(fileName)) {
                    continue;
                }
                seenFiles.insert(fileName);
                KonsoleProfile prof = parseProfileFile(dir.filePath(fileName), fileName, true);
                prof.isDefault = (fileName == defaultFile);
                profiles.push_back(std::move(prof));
            }
        }
    }

    for (const QString& sysDirPath : systemKonsoleDirs) {
        const QDir dir(sysDirPath);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList({QStringLiteral("*.profile")}, QDir::Files | QDir::Readable);
        for (const QString& fileName : files) {
            if (!isSafeProfileFileName(fileName) || seenFiles.contains(fileName)) {
                continue;
            }
            seenFiles.insert(fileName);
            KonsoleProfile prof = parseProfileFile(dir.filePath(fileName), fileName, false);
            prof.isDefault = (fileName == defaultFile);
            profiles.push_back(std::move(prof));
        }
    }

    std::ranges::sort(profiles, [](const KonsoleProfile& a, const KonsoleProfile& b) {
        if (a.isDefault != b.isDefault) {
            return a.isDefault;
        }
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return profiles;
}

QStringList TerminalConfigIO::discoverColorSchemes(const QString& userKonsoleDir,
                                                   const QStringList& systemKonsoleDirs) {
    QSet<QString> schemes = {
        QStringLiteral("Breeze"),         QStringLiteral("BlackOnWhite"), QStringLiteral("DarkPastels"),
        QStringLiteral("GreenOnBlack"),   QStringLiteral("Linux"),        QStringLiteral("Solarized"),
        QStringLiteral("SolarizedLight"), QStringLiteral("WhiteOnBlack"),
    };

    QStringList dirs = systemKonsoleDirs;
    if (!userKonsoleDir.isEmpty()) {
        dirs.prepend(userKonsoleDir);
    }

    for (const QString& dirPath : dirs) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList({QStringLiteral("*.colorscheme")}, QDir::Files | QDir::Readable);
        for (const QString& f : files) {
            const QString base = QFileInfo(f).completeBaseName().trimmed();
            if (!base.isEmpty()) {
                schemes.insert(base);
            }
        }
    }

    QStringList sorted(schemes.cbegin(), schemes.cend());
    std::ranges::sort(
        sorted, [](const QString& a, const QString& b) { return QString::compare(a, b, Qt::CaseInsensitive) < 0; });
    return sorted;
}

bool TerminalConfigIO::writeProfile(const QString& userKonsoleDir, const KonsoleProfile& profile, QString* errorOut) {
    if (userKonsoleDir.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No user Konsole directory configured.");
        }
        return false;
    }

    const QString fileName =
        profile.fileName.isEmpty() ? sanitizeProfileFileName(profile.name) : profile.fileName.trimmed();
    if (!isSafeProfileFileName(fileName)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid Konsole profile filename.");
        }
        return false;
    }
    if (profile.name.trimmed().isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Profile name cannot be empty.");
        }
        return false;
    }

    if (!QDir().mkpath(userKonsoleDir)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create Konsole directory %1.", userKonsoleDir);
        }
        return false;
    }

    const QString targetPath = QDir(userKonsoleDir).filePath(fileName);
    KConfig cfg(targetPath, KConfig::SimpleConfig);

    KConfigGroup general = cfg.group(QStringLiteral("General"));
    general.writeEntry(QStringLiteral("Name"), profile.name.trimmed());
    general.writeEntry(QStringLiteral("Parent"), QStringLiteral("FALLBACK/"));
    if (profile.command.trimmed().isEmpty()) {
        general.deleteEntry(QStringLiteral("Command"));
    } else {
        general.writeEntry(QStringLiteral("Command"), profile.command.trimmed());
    }
    if (profile.directory.trimmed().isEmpty()) {
        general.deleteEntry(QStringLiteral("Directory"));
    } else {
        general.writeEntry(QStringLiteral("Directory"), profile.directory.trimmed());
    }
    general.writeEntry(QStringLiteral("TerminalMargin"), std::clamp(profile.terminalMargin, 0, 24));

    KConfigGroup appearance = cfg.group(QStringLiteral("Appearance"));
    appearance.writeEntry(QStringLiteral("ColorScheme"), profile.colorScheme.trimmed().isEmpty()
                                                             ? QStringLiteral("Breeze")
                                                             : profile.colorScheme.trimmed());
    const QString family =
        profile.fontFamily.trimmed().isEmpty() ? QStringLiteral("Monospace") : profile.fontFamily.trimmed();
    const QFont font(family, std::clamp(profile.fontSize, 6, 36));
    appearance.writeEntry(QStringLiteral("Font"), font.toString());

    KConfigGroup scrolling = cfg.group(QStringLiteral("Scrolling"));
    scrolling.writeEntry(QStringLiteral("HistoryMode"), std::clamp(profile.historyMode, 0, 2));
    scrolling.writeEntry(QStringLiteral("HistorySize"), std::clamp(profile.historySize, 100, 1000000));

    KConfigGroup cursor = cfg.group(QStringLiteral("Cursor Options"));
    cursor.writeEntry(QStringLiteral("CursorShape"), std::clamp(profile.cursorShape, 0, 2));

    KConfigGroup features = cfg.group(QStringLiteral("Terminal Features"));
    features.writeEntry(QStringLiteral("BlinkingCursorEnabled"), profile.blinkingCursor);

    if (!cfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not save Konsole profile %1.", targetPath);
        }
        return false;
    }
    return true;
}

bool TerminalConfigIO::deleteProfile(const QString& userKonsoleDir, const QString& fileName, QString* errorOut) {
    if (userKonsoleDir.isEmpty() || !isSafeProfileFileName(fileName)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid Konsole profile filename.");
        }
        return false;
    }

    const QString targetPath = QDir(userKonsoleDir).filePath(fileName);
    if (!QFileInfo::exists(targetPath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("System profiles cannot be deleted directly; only user profiles can be removed.");
        }
        return false;
    }

    if (!QFile::remove(targetPath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not remove %1.", targetPath);
        }
        return false;
    }
    return true;
}

bool TerminalConfigIO::setDefaultProfile(const QString& konsoleRcPath, const QString& fileName, QString* errorOut) {
    if (konsoleRcPath.isEmpty() || !isSafeProfileFileName(fileName)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid default Konsole profile.");
        }
        return false;
    }

    const QFileInfo fi(konsoleRcPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create config directory %1.", fi.absolutePath());
        }
        return false;
    }

    KConfig cfg(konsoleRcPath, KConfig::SimpleConfig);
    KConfigGroup desktopEntry = cfg.group(QStringLiteral("Desktop Entry"));
    desktopEntry.writeEntry(QStringLiteral("DefaultProfile"), fileName);
    if (!cfg.sync()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not update %1.", konsoleRcPath);
        }
        return false;
    }
    return true;
}

QString TerminalConfigIO::renderInputRcSnippet(const ShellKeybindOptions& opts) {
    QStringList lines;
    if (opts.historyPrefixSearch) {
        lines.append(QStringLiteral(R"("\e[A": history-search-backward)"));
        lines.append(QStringLiteral(R"("\e[B": history-search-forward)"));
    }
    if (opts.caseInsensitiveCompletion) {
        lines.append(QStringLiteral("set completion-ignore-case on"));
    }
    if (opts.singleTabCompletion) {
        lines.append(QStringLiteral("set show-all-if-ambiguous on"));
    }
    if (opts.coloredCompletion) {
        lines.append(QStringLiteral("set colored-stats on"));
        lines.append(QStringLiteral("set colored-completion-prefix on"));
        lines.append(QStringLiteral("set visible-stats on"));
    }
    if (opts.ctrlArrowWordJump) {
        lines.append(QStringLiteral(R"("\e[1;5C": forward-word)"));
        lines.append(QStringLiteral(R"("\e[1;5D": backward-word)"));
    }
    if (opts.ctrlBackspaceKillWord) {
        lines.append(QStringLiteral(R"("\C-H": backward-kill-word)"));
    }
    if (opts.disableBell) {
        lines.append(QStringLiteral("set bell-style none"));
    }
    return lines.join(QLatin1Char('\n'));
}

QString TerminalConfigIO::renderBashRcSnippet(const ShellKeybindOptions& opts) {
    if (!opts.enhancedBashHistory) {
        return {};
    }
    return QStringLiteral("export HISTSIZE=50000\n"
                          "export HISTFILESIZE=100000\n"
                          "export HISTCONTROL=ignoreboth:erasedups\n"
                          "shopt -s histappend");
}

ShellKeybindOptions TerminalConfigIO::readShellKeybinds(const QString& inputRcPath, const QString& bashRcPath) {
    ShellKeybindOptions opts;

    if (!inputRcPath.isEmpty() && QFileInfo::exists(inputRcPath)) {
        QFile f(inputRcPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString block = extractManagedBlock(QString::fromUtf8(f.readAll()));
            opts.historyPrefixSearch = block.contains(QLatin1StringView("history-search-backward"));
            opts.caseInsensitiveCompletion = block.contains(QLatin1StringView("set completion-ignore-case on"));
            opts.singleTabCompletion = block.contains(QLatin1StringView("set show-all-if-ambiguous on"));
            opts.coloredCompletion = block.contains(QLatin1StringView("set colored-stats on"));
            opts.ctrlArrowWordJump = block.contains(QLatin1StringView("forward-word"));
            opts.ctrlBackspaceKillWord = block.contains(QLatin1StringView("backward-kill-word"));
            opts.disableBell = block.contains(QLatin1StringView("set bell-style none"));
        }
    }

    if (!bashRcPath.isEmpty() && QFileInfo::exists(bashRcPath)) {
        QFile f(bashRcPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString block = extractManagedBlock(QString::fromUtf8(f.readAll()));
            opts.enhancedBashHistory = block.contains(QLatin1StringView("HISTCONTROL=ignoreboth:erasedups"));
        }
    }

    return opts;
}

bool TerminalConfigIO::writeShellKeybinds(const QString& inputRcPath, const QString& bashRcPath,
                                          const ShellKeybindOptions& opts, QString* errorOut) {
    if (inputRcPath.isEmpty() || bashRcPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Shell configuration paths are not set.");
        }
        return false;
    }

    if (!upsertManagedBlock(inputRcPath, renderInputRcSnippet(opts), errorOut)) {
        return false;
    }
    if (!upsertManagedBlock(bashRcPath, renderBashRcSnippet(opts), errorOut)) {
        return false;
    }
    return true;
}

QByteArray TerminalConfigIO::exportToJson(const QVector<KonsoleProfile>& profiles,
                                          const ShellKeybindOptions& keybinds) {
    QJsonObject kbObj;
    kbObj.insert(QStringLiteral("historyPrefixSearch"), keybinds.historyPrefixSearch);
    kbObj.insert(QStringLiteral("caseInsensitiveCompletion"), keybinds.caseInsensitiveCompletion);
    kbObj.insert(QStringLiteral("singleTabCompletion"), keybinds.singleTabCompletion);
    kbObj.insert(QStringLiteral("coloredCompletion"), keybinds.coloredCompletion);
    kbObj.insert(QStringLiteral("ctrlArrowWordJump"), keybinds.ctrlArrowWordJump);
    kbObj.insert(QStringLiteral("ctrlBackspaceKillWord"), keybinds.ctrlBackspaceKillWord);
    kbObj.insert(QStringLiteral("disableBell"), keybinds.disableBell);
    kbObj.insert(QStringLiteral("enhancedBashHistory"), keybinds.enhancedBashHistory);

    QJsonArray profArr;
    for (const KonsoleProfile& p : profiles) {
        QJsonObject obj;
        obj.insert(QStringLiteral("fileName"), p.fileName);
        obj.insert(QStringLiteral("name"), p.name);
        obj.insert(QStringLiteral("command"), p.command);
        obj.insert(QStringLiteral("directory"), p.directory);
        obj.insert(QStringLiteral("colorScheme"), p.colorScheme);
        obj.insert(QStringLiteral("fontFamily"), p.fontFamily);
        obj.insert(QStringLiteral("fontSize"), p.fontSize);
        obj.insert(QStringLiteral("cursorShape"), p.cursorShape);
        obj.insert(QStringLiteral("blinkingCursor"), p.blinkingCursor);
        obj.insert(QStringLiteral("historyMode"), p.historyMode);
        obj.insert(QStringLiteral("historySize"), p.historySize);
        obj.insert(QStringLiteral("terminalMargin"), p.terminalMargin);
        obj.insert(QStringLiteral("isDefault"), p.isDefault);
        profArr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("format"), QString::fromLatin1(kFormatId));
    root.insert(QStringLiteral("version"), kSchemaVersion);
    root.insert(QStringLiteral("keybinds"), kbObj);
    root.insert(QStringLiteral("profiles"), profArr);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

TerminalImportResult TerminalConfigIO::parseImportJson(const QByteArray& jsonBytes) {
    TerminalImportResult result;
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        result.errorMessage = i18n("Invalid JSON file: %1", parseErr.errorString());
        return result;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        result.errorMessage = i18n("This file is not a PlasmaQoL Terminal & Keys export.");
        return result;
    }
    if (root.value(QStringLiteral("version")).toInt() != kSchemaVersion) {
        result.errorMessage = i18n("Unsupported Terminal & Keys export version.");
        return result;
    }

    if (root.value(QStringLiteral("keybinds")).isObject()) {
        const QJsonObject kb = root.value(QStringLiteral("keybinds")).toObject();
        result.hasKeybinds = true;
        result.keybinds.historyPrefixSearch = kb.value(QStringLiteral("historyPrefixSearch")).toBool(false);
        result.keybinds.caseInsensitiveCompletion = kb.value(QStringLiteral("caseInsensitiveCompletion")).toBool(false);
        result.keybinds.singleTabCompletion = kb.value(QStringLiteral("singleTabCompletion")).toBool(false);
        result.keybinds.coloredCompletion = kb.value(QStringLiteral("coloredCompletion")).toBool(false);
        result.keybinds.ctrlArrowWordJump = kb.value(QStringLiteral("ctrlArrowWordJump")).toBool(false);
        result.keybinds.ctrlBackspaceKillWord = kb.value(QStringLiteral("ctrlBackspaceKillWord")).toBool(false);
        result.keybinds.disableBell = kb.value(QStringLiteral("disableBell")).toBool(false);
        result.keybinds.enhancedBashHistory = kb.value(QStringLiteral("enhancedBashHistory")).toBool(false);
    }

    const QJsonArray arr = root.value(QStringLiteral("profiles")).toArray();
    for (const auto& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        KonsoleProfile prof;
        prof.name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (prof.name.isEmpty()) {
            continue;
        }
        prof.fileName = obj.value(QStringLiteral("fileName")).toString().trimmed();
        if (!isSafeProfileFileName(prof.fileName)) {
            prof.fileName = sanitizeProfileFileName(prof.name);
        }
        prof.command = obj.value(QStringLiteral("command")).toString().trimmed();
        prof.directory = obj.value(QStringLiteral("directory")).toString().trimmed();
        prof.colorScheme = obj.value(QStringLiteral("colorScheme")).toString(QStringLiteral("Breeze")).trimmed();
        prof.fontFamily = obj.value(QStringLiteral("fontFamily")).toString(QStringLiteral("Monospace")).trimmed();
        prof.fontSize = std::clamp(obj.value(QStringLiteral("fontSize")).toInt(11), 6, 36);
        prof.cursorShape = std::clamp(obj.value(QStringLiteral("cursorShape")).toInt(0), 0, 2);
        prof.blinkingCursor = obj.value(QStringLiteral("blinkingCursor")).toBool(false);
        prof.historyMode = std::clamp(obj.value(QStringLiteral("historyMode")).toInt(1), 0, 2);
        prof.historySize = std::clamp(obj.value(QStringLiteral("historySize")).toInt(10000), 100, 1000000);
        prof.terminalMargin = std::clamp(obj.value(QStringLiteral("terminalMargin")).toInt(1), 0, 24);
        prof.isDefault = obj.value(QStringLiteral("isDefault")).toBool(false);
        prof.isUserOwned = true;
        result.profiles.push_back(std::move(prof));
    }

    result.ok = true;
    return result;
}

} // namespace PlasmaQoL
