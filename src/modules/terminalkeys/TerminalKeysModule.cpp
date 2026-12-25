// SPDX-License-Identifier: GPL-3.0-or-later

#include "TerminalKeysModule.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

#include <KLocalizedString>

#include "FileUtils.h"
#include "ModuleRegistry.h"

namespace PlasmaQoL {

namespace {

QString cursorShapeLabel(int shape) {
    switch (shape) {
    case 1:
        return i18n("I-Beam");
    case 2:
        return i18n("Underline");
    default:
        return i18n("Block");
    }
}

QString historyLabel(int mode, int size) {
    switch (mode) {
    case 0:
        return i18n("No scrollback");
    case 2:
        return i18n("Unlimited scrollback");
    default:
        return i18n("%1 lines", size);
    }
}

} // namespace

TerminalKeysModule::TerminalKeysModule(ModuleRegistry* registry, QString userKonsoleDir, QStringList systemKonsoleDirs,
                                       QString konsoleRcPath, QString inputRcPath, QString bashRcPath, QObject* parent)
    : QObject(parent), m_registry(registry), m_userKonsoleDir(std::move(userKonsoleDir)),
      m_systemKonsoleDirs(std::move(systemKonsoleDirs)), m_konsoleRcPath(std::move(konsoleRcPath)),
      m_inputRcPath(std::move(inputRcPath)), m_bashRcPath(std::move(bashRcPath)) {
    const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString cfgHome = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    const QString home = QDir::homePath();

    if (m_userKonsoleDir.isEmpty()) {
        m_userKonsoleDir = QDir(dataHome).filePath(QStringLiteral("konsole"));
    }
    if (m_systemKonsoleDirs.isEmpty()) {
        m_systemKonsoleDirs = {
            QStringLiteral("/usr/local/share/konsole"),
            QStringLiteral("/usr/share/konsole"),
        };
    }
    if (m_konsoleRcPath.isEmpty()) {
        m_konsoleRcPath = QDir(cfgHome).filePath(QStringLiteral("konsolerc"));
    }
    if (m_inputRcPath.isEmpty()) {
        m_inputRcPath = QDir(home).filePath(QStringLiteral(".inputrc"));
    }
    if (m_bashRcPath.isEmpty()) {
        m_bashRcPath = QDir(home).filePath(QStringLiteral(".bashrc"));
    }

    refresh();
}

void TerminalKeysModule::refresh() {
    m_profiles = TerminalConfigIO::scanProfiles(m_userKonsoleDir, m_systemKonsoleDirs, m_konsoleRcPath);
    m_colorSchemes = TerminalConfigIO::discoverColorSchemes(m_userKonsoleDir, m_systemKonsoleDirs);
    m_keybinds = TerminalConfigIO::readShellKeybinds(m_inputRcPath, m_bashRcPath);

    m_defaultProfileName.clear();
    for (const KonsoleProfile& p : m_profiles) {
        if (p.isDefault) {
            m_defaultProfileName = p.name;
            break;
        }
    }

    rebuildProfilesVariant();

    if (m_registry != nullptr) {
        const int badge = m_keybinds.activeCount() > 0 ? m_keybinds.activeCount() : profileCount();
        m_registry->setBadgeCount(QStringLiteral("terminal-keys"), badge);
    }

    Q_EMIT stateChanged();
}

void TerminalKeysModule::rebuildProfilesVariant() {
    m_profilesVariant.clear();
    for (const KonsoleProfile& p : m_profiles) {
        m_profilesVariant.append(QVariantMap{
            {QStringLiteral("fileName"), p.fileName},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("command"), p.command},
            {QStringLiteral("directory"), p.directory},
            {QStringLiteral("colorScheme"), p.colorScheme},
            {QStringLiteral("fontFamily"), p.fontFamily},
            {QStringLiteral("fontSize"), p.fontSize},
            {QStringLiteral("cursorShape"), p.cursorShape},
            {QStringLiteral("cursorShapeLabel"), cursorShapeLabel(p.cursorShape)},
            {QStringLiteral("blinkingCursor"), p.blinkingCursor},
            {QStringLiteral("historyMode"), p.historyMode},
            {QStringLiteral("historySize"), p.historySize},
            {QStringLiteral("historyLabel"), historyLabel(p.historyMode, p.historySize)},
            {QStringLiteral("terminalMargin"), p.terminalMargin},
            {QStringLiteral("isDefault"), p.isDefault},
            {QStringLiteral("isUserOwned"), p.isUserOwned},
        });
    }
}

const KonsoleProfile* TerminalKeysModule::findProfile(const QString& fileName) const {
    for (const KonsoleProfile& p : m_profiles) {
        if (p.fileName == fileName) {
            return &p;
        }
    }
    return nullptr;
}

bool TerminalKeysModule::persistKeybinds(const QString& confirmation) {
    QString err;
    if (!TerminalConfigIO::writeShellKeybinds(m_inputRcPath, m_bashRcPath, m_keybinds, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        refresh();
        return false;
    }

    if (m_registry != nullptr) {
        const int badge = m_keybinds.activeCount() > 0 ? m_keybinds.activeCount() : profileCount();
        m_registry->setBadgeCount(QStringLiteral("terminal-keys"), badge);
    }

    Q_EMIT statusBannerRequested(confirmation, false);
    Q_EMIT stateChanged();
    return true;
}

void TerminalKeysModule::setHistoryPrefixSearch(bool enabled) {
    if (m_keybinds.historyPrefixSearch == enabled) {
        return;
    }
    m_keybinds.historyPrefixSearch = enabled;
    persistKeybinds(enabled ? i18n("Enabled Up/Down history prefix search in ~/.inputrc (open a new shell to apply).")
                            : i18n("Disabled Up/Down history prefix search in ~/.inputrc."));
}

void TerminalKeysModule::setCaseInsensitiveCompletion(bool enabled) {
    if (m_keybinds.caseInsensitiveCompletion == enabled) {
        return;
    }
    m_keybinds.caseInsensitiveCompletion = enabled;
    persistKeybinds(enabled ? i18n("Enabled case-insensitive Tab completion in ~/.inputrc.")
                            : i18n("Disabled case-insensitive Tab completion in ~/.inputrc."));
}

void TerminalKeysModule::setSingleTabCompletion(bool enabled) {
    if (m_keybinds.singleTabCompletion == enabled) {
        return;
    }
    m_keybinds.singleTabCompletion = enabled;
    persistKeybinds(enabled ? i18n("Enabled single-Tab ambiguity listing in ~/.inputrc.")
                            : i18n("Disabled single-Tab ambiguity listing in ~/.inputrc."));
}

void TerminalKeysModule::setColoredCompletion(bool enabled) {
    if (m_keybinds.coloredCompletion == enabled) {
        return;
    }
    m_keybinds.coloredCompletion = enabled;
    persistKeybinds(enabled ? i18n("Enabled colored Tab completions in ~/.inputrc.")
                            : i18n("Disabled colored Tab completions in ~/.inputrc."));
}

void TerminalKeysModule::setCtrlArrowWordJump(bool enabled) {
    if (m_keybinds.ctrlArrowWordJump == enabled) {
        return;
    }
    m_keybinds.ctrlArrowWordJump = enabled;
    persistKeybinds(enabled ? i18n("Enabled Ctrl+Left / Ctrl+Right word jumping in ~/.inputrc.")
                            : i18n("Disabled Ctrl+Left / Ctrl+Right word jumping in ~/.inputrc."));
}

void TerminalKeysModule::setCtrlBackspaceKillWord(bool enabled) {
    if (m_keybinds.ctrlBackspaceKillWord == enabled) {
        return;
    }
    m_keybinds.ctrlBackspaceKillWord = enabled;
    persistKeybinds(enabled ? i18n("Enabled Ctrl+Backspace previous-word deletion in ~/.inputrc.")
                            : i18n("Disabled Ctrl+Backspace previous-word deletion in ~/.inputrc."));
}

void TerminalKeysModule::setDisableBell(bool enabled) {
    if (m_keybinds.disableBell == enabled) {
        return;
    }
    m_keybinds.disableBell = enabled;
    persistKeybinds(enabled ? i18n("Disabled terminal bell sound in ~/.inputrc.")
                            : i18n("Restored default terminal bell behavior."));
}

void TerminalKeysModule::setEnhancedBashHistory(bool enabled) {
    if (m_keybinds.enhancedBashHistory == enabled) {
        return;
    }
    m_keybinds.enhancedBashHistory = enabled;
    persistKeybinds(enabled ? i18n("Enabled 50k deduplicated Bash history block in ~/.bashrc.")
                            : i18n("Removed PlasmaQoL Bash history block from ~/.bashrc."));
}

bool TerminalKeysModule::applyRecommendedKeybinds() {
    m_keybinds.historyPrefixSearch = true;
    m_keybinds.caseInsensitiveCompletion = true;
    m_keybinds.singleTabCompletion = true;
    m_keybinds.coloredCompletion = true;
    m_keybinds.ctrlArrowWordJump = true;
    m_keybinds.ctrlBackspaceKillWord = true;
    m_keybinds.disableBell = true;
    m_keybinds.enhancedBashHistory = true;
    return persistKeybinds(
        i18n("Applied recommended Readline & Bash keybind helpers (~/.inputrc & ~/.bashrc). Open a new shell to use."));
}

bool TerminalKeysModule::clearAllManagedKeybinds() {
    m_keybinds = ShellKeybindOptions{};
    return persistKeybinds(i18n("Removed all PlasmaQoL managed shell snippets from ~/.inputrc and ~/.bashrc."));
}

QString TerminalKeysModule::freeFileName(const QString& profileName) const {
    // A profile keeps its file when it is renamed, so a new name can still belong to the file of another profile.
    const QDir userDir(m_userKonsoleDir);
    QString fileName = TerminalConfigIO::sanitizeProfileFileName(profileName);
    for (int number = 2; findProfile(fileName) != nullptr || userDir.exists(fileName); ++number) {
        fileName = TerminalConfigIO::sanitizeProfileFileName(QStringLiteral("%1 %2").arg(profileName).arg(number));
    }
    return fileName;
}

bool TerminalKeysModule::saveProfile(const QVariantMap& data) {
    KonsoleProfile prof;
    const QString incomingFile = data.value(QStringLiteral("fileName")).toString().trimmed();
    const bool isEdit = !incomingFile.isEmpty() && findProfile(incomingFile) != nullptr;
    if (isEdit) {
        prof = *findProfile(incomingFile);
    }

    prof.name = data.value(QStringLiteral("name"), prof.name).toString().trimmed();
    if (prof.name.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Profile name cannot be empty."), true);
        return false;
    }

    // Konsole starts profiles by name, so two with the same name could not be told apart.
    if (std::ranges::any_of(m_profiles, [&](const KonsoleProfile& other) {
            return other.name == prof.name && other.fileName != incomingFile;
        })) {
        Q_EMIT statusBannerRequested(i18n("There is already a profile named \"%1\".", prof.name), true);
        return false;
    }

    prof.fileName = incomingFile.isEmpty() ? freeFileName(prof.name) : incomingFile;
    prof.command = data.value(QStringLiteral("command"), prof.command).toString().trimmed();
    prof.directory = data.value(QStringLiteral("directory"), prof.directory).toString().trimmed();
    prof.colorScheme = data.value(QStringLiteral("colorScheme"), prof.colorScheme).toString().trimmed();
    prof.fontFamily = data.value(QStringLiteral("fontFamily"), prof.fontFamily).toString().trimmed();
    prof.fontSize = data.value(QStringLiteral("fontSize"), prof.fontSize).toInt();
    prof.cursorShape = data.value(QStringLiteral("cursorShape"), prof.cursorShape).toInt();
    prof.blinkingCursor = data.value(QStringLiteral("blinkingCursor"), prof.blinkingCursor).toBool();
    prof.historyMode = data.value(QStringLiteral("historyMode"), prof.historyMode).toInt();
    prof.historySize = data.value(QStringLiteral("historySize"), prof.historySize).toInt();
    prof.terminalMargin = data.value(QStringLiteral("terminalMargin"), prof.terminalMargin).toInt();

    QString err;
    if (!TerminalConfigIO::writeProfile(m_userKonsoleDir, prof, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    if (data.value(QStringLiteral("setAsDefault"), false).toBool() &&
        !TerminalConfigIO::setDefaultProfile(m_konsoleRcPath, prof.fileName, &err)) {
        Q_EMIT statusBannerRequested(err, true);
    } else {
        Q_EMIT statusBannerRequested(isEdit ? i18n("Updated Konsole profile \"%1\".", prof.name)
                                            : i18n("Created Konsole profile \"%1\".", prof.name),
                                     false);
    }
    refresh();
    return true;
}

bool TerminalKeysModule::setDefaultProfile(const QString& fileName) {
    const KonsoleProfile* existing = findProfile(fileName);
    const QString label = existing != nullptr ? existing->name : fileName;

    QString err;
    if (!TerminalConfigIO::setDefaultProfile(m_konsoleRcPath, fileName, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    Q_EMIT statusBannerRequested(i18n("Set \"%1\" as the default Konsole profile.", label), false);
    refresh();
    return true;
}

bool TerminalKeysModule::duplicateProfile(const QString& fileName) {
    const KonsoleProfile* existing = findProfile(fileName);
    if (existing == nullptr) {
        return false;
    }

    KonsoleProfile copy = *existing;
    copy.name = i18n("%1 (Copy)", existing->name);
    const auto nameTaken = [&copy](const KonsoleProfile& other) { return other.name == copy.name; };
    for (int number = 2; std::ranges::any_of(m_profiles, nameTaken); ++number) {
        copy.name = i18n("%1 (Copy %2)", existing->name, number);
    }
    copy.fileName = freeFileName(copy.name);
    copy.isDefault = false;
    copy.isUserOwned = true;

    QString err;
    if (!TerminalConfigIO::writeProfile(m_userKonsoleDir, copy, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    Q_EMIT statusBannerRequested(i18n("Duplicated Konsole profile as \"%1\".", copy.name), false);
    refresh();
    return true;
}

bool TerminalKeysModule::deleteProfile(const QString& fileName) {
    const KonsoleProfile* existing = findProfile(fileName);
    const QString label = existing != nullptr ? existing->name : fileName;

    QString err;
    if (!TerminalConfigIO::deleteProfile(m_userKonsoleDir, fileName, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    Q_EMIT statusBannerRequested(i18n("Deleted Konsole profile \"%1\".", label), false);
    refresh();
    return true;
}

bool TerminalKeysModule::launchProfile(const QString& profileName) {
    const QString konsoleBin = QStandardPaths::findExecutable(QStringLiteral("konsole"));
    if (konsoleBin.isEmpty() || !QProcess::startDetached(konsoleBin, {QStringLiteral("--profile"), profileName})) {
        Q_EMIT statusBannerRequested(i18n("Could not start Konsole. Is it installed?"), true);
        return false;
    }
    return true;
}

QVariantMap TerminalKeysModule::exportToFile(const QString& filePathOrUrl) const {
    const QString path = localPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    const QByteArray payload = TerminalConfigIO::exportToJson(m_profiles, m_keybinds);
    QString err;
    if (!writeWholeFile(path, payload, &err)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), path},
        {QStringLiteral("count"), static_cast<int>(m_profiles.size())},
    };
}

QVariantMap TerminalKeysModule::importFromFile(const QString& filePathOrUrl) {
    const QString path = localPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No import file selected.")}};
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read file: %1", f.errorString())}};
    }

    const TerminalImportResult parsed = TerminalConfigIO::parseImportJson(f.readAll());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    int appliedProfiles = 0;
    for (const KonsoleProfile& p : parsed.profiles) {
        QString err;
        if (TerminalConfigIO::writeProfile(m_userKonsoleDir, p, &err)) {
            ++appliedProfiles;
            if (p.isDefault) {
                TerminalConfigIO::setDefaultProfile(m_konsoleRcPath, p.fileName);
            }
        }
    }

    if (parsed.hasKeybinds) {
        QString kbErr;
        if (!TerminalConfigIO::writeShellKeybinds(m_inputRcPath, m_bashRcPath, parsed.keybinds, &kbErr)) {
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), kbErr}};
        }
    }

    refresh();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("applied"), appliedProfiles},
        {QStringLiteral("keybindsApplied"), parsed.hasKeybinds},
    };
}

} // namespace PlasmaQoL
