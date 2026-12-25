// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "TerminalConfig.h"

namespace PlasmaQoL {

class ModuleRegistry;

class TerminalKeysModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY stateChanged)
    Q_PROPERTY(int profileCount READ profileCount NOTIFY stateChanged)
    Q_PROPERTY(QString defaultProfileName READ defaultProfileName NOTIFY stateChanged)
    Q_PROPERTY(QStringList colorSchemeChoices READ colorSchemeChoices NOTIFY stateChanged)

    Q_PROPERTY(bool historyPrefixSearch READ historyPrefixSearch WRITE setHistoryPrefixSearch NOTIFY stateChanged)
    Q_PROPERTY(bool caseInsensitiveCompletion READ caseInsensitiveCompletion WRITE setCaseInsensitiveCompletion NOTIFY
                   stateChanged)
    Q_PROPERTY(bool singleTabCompletion READ singleTabCompletion WRITE setSingleTabCompletion NOTIFY stateChanged)
    Q_PROPERTY(bool coloredCompletion READ coloredCompletion WRITE setColoredCompletion NOTIFY stateChanged)
    Q_PROPERTY(bool ctrlArrowWordJump READ ctrlArrowWordJump WRITE setCtrlArrowWordJump NOTIFY stateChanged)
    Q_PROPERTY(bool ctrlBackspaceKillWord READ ctrlBackspaceKillWord WRITE setCtrlBackspaceKillWord NOTIFY stateChanged)
    Q_PROPERTY(bool disableBell READ disableBell WRITE setDisableBell NOTIFY stateChanged)
    Q_PROPERTY(bool enhancedBashHistory READ enhancedBashHistory WRITE setEnhancedBashHistory NOTIFY stateChanged)

    Q_PROPERTY(int activeKeybindCount READ activeKeybindCount NOTIFY stateChanged)
    Q_PROPERTY(QString inputRcPreview READ inputRcPreview NOTIFY stateChanged)
    Q_PROPERTY(QString bashRcPreview READ bashRcPreview NOTIFY stateChanged)

  public:
    explicit TerminalKeysModule(ModuleRegistry* registry = nullptr, QString userKonsoleDir = QString(),
                                QStringList systemKonsoleDirs = {}, QString konsoleRcPath = QString(),
                                QString inputRcPath = QString(), QString bashRcPath = QString(),
                                QObject* parent = nullptr);

    QVariantList profiles() const { return m_profilesVariant; }
    int profileCount() const { return static_cast<int>(m_profiles.size()); }
    QString defaultProfileName() const { return m_defaultProfileName; }
    QStringList colorSchemeChoices() const { return m_colorSchemes; }

    bool historyPrefixSearch() const { return m_keybinds.historyPrefixSearch; }
    void setHistoryPrefixSearch(bool enabled);

    bool caseInsensitiveCompletion() const { return m_keybinds.caseInsensitiveCompletion; }
    void setCaseInsensitiveCompletion(bool enabled);

    bool singleTabCompletion() const { return m_keybinds.singleTabCompletion; }
    void setSingleTabCompletion(bool enabled);

    bool coloredCompletion() const { return m_keybinds.coloredCompletion; }
    void setColoredCompletion(bool enabled);

    bool ctrlArrowWordJump() const { return m_keybinds.ctrlArrowWordJump; }
    void setCtrlArrowWordJump(bool enabled);

    bool ctrlBackspaceKillWord() const { return m_keybinds.ctrlBackspaceKillWord; }
    void setCtrlBackspaceKillWord(bool enabled);

    bool disableBell() const { return m_keybinds.disableBell; }
    void setDisableBell(bool enabled);

    bool enhancedBashHistory() const { return m_keybinds.enhancedBashHistory; }
    void setEnhancedBashHistory(bool enabled);

    int activeKeybindCount() const { return m_keybinds.activeCount(); }
    QString inputRcPreview() const { return TerminalConfigIO::renderInputRcSnippet(m_keybinds); }
    QString bashRcPreview() const { return TerminalConfigIO::renderBashRcSnippet(m_keybinds); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool saveProfile(const QVariantMap& data);
    Q_INVOKABLE bool setDefaultProfile(const QString& fileName);
    Q_INVOKABLE bool duplicateProfile(const QString& fileName);
    Q_INVOKABLE bool deleteProfile(const QString& fileName);
    Q_INVOKABLE bool launchProfile(const QString& profileName);
    Q_INVOKABLE bool applyRecommendedKeybinds();
    Q_INVOKABLE bool clearAllManagedKeybinds();
    Q_INVOKABLE QVariantMap exportToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap importFromFile(const QString& filePathOrUrl);

  Q_SIGNALS:
    void stateChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    bool persistKeybinds(const QString& confirmation);
    const KonsoleProfile* findProfile(const QString& fileName) const;
    QString freeFileName(const QString& profileName) const;
    void rebuildProfilesVariant();

    ModuleRegistry* m_registry = nullptr;
    QString m_userKonsoleDir;
    QStringList m_systemKonsoleDirs;
    QString m_konsoleRcPath;
    QString m_inputRcPath;
    QString m_bashRcPath;

    QVector<KonsoleProfile> m_profiles;
    QVariantList m_profilesVariant;
    QString m_defaultProfileName;
    QStringList m_colorSchemes;
    ShellKeybindOptions m_keybinds;
};

} // namespace PlasmaQoL
