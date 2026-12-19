// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace PlasmaQoL {

class DesktopGridModule;
class SharesModule;
class ShortcutsModule;
class StartMenuModule;
class TerminalKeysModule;
class TitleBarsModule;
class WidgetsModule;

struct SuiteModules {
    SharesModule* shares = nullptr;
    DesktopGridModule* desktopGrid = nullptr;
    ShortcutsModule* shortcuts = nullptr;
    StartMenuModule* startMenu = nullptr;
    TitleBarsModule* titleBars = nullptr;
    TerminalKeysModule* terminalKeys = nullptr;
    WidgetsModule* widgets = nullptr;
};

class SuiteBundleManager : public QObject {
    Q_OBJECT

  public:
    static constexpr const char* kFormatId = "plasmaqol-suite-bundle";
    static constexpr int kSchemaVersion = 1;

    explicit SuiteBundleManager(SuiteModules modules, QObject* parent = nullptr);

    /// Export selected (or all, when empty) modules into a single portable .plasmaqol.json snapshot.
    /// Never includes plaintext share passwords.
    Q_INVOKABLE QVariantMap exportBundleToFile(const QString& filePathOrUrl,
                                               const QStringList& includedModules = {}) const;

    /// Parse a .plasmaqol.json snapshot and return metadata + per-module item counts for preview UI.
    Q_INVOKABLE QVariantMap previewBundleFile(const QString& filePathOrUrl) const;

    /// Import selected (or all present, when empty) user-space modules from a .plasmaqol.json snapshot.
    /// If "shares" is present and selected, returns `sharesJson` / `sharesCount` so the GUI can prompt
    /// for credentials interactively if needed.
    Q_INVOKABLE QVariantMap importBundleFromFile(const QString& filePathOrUrl, const QStringList& selectedModules = {});

  Q_SIGNALS:
    void statusBannerRequested(const QString& message, bool isError);

  private:
    static QString normalizeLocalPath(const QString& filePathOrUrl);

    SuiteModules m_modules;
};

} // namespace PlasmaQoL
