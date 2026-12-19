// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

#include "DesktopGridConfig.h"

namespace PlasmaQoL {

class ModuleRegistry;

class DesktopGridModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(QVariantList desktops READ desktops NOTIFY stateChanged)
    Q_PROPERTY(int desktopCount READ desktopCount NOTIFY stateChanged)
    Q_PROPERTY(int rows READ rows NOTIFY stateChanged)
    Q_PROPERTY(int columns READ columns NOTIFY stateChanged)
    Q_PROPERTY(QString currentDesktopId READ currentDesktopId NOTIFY stateChanged)
    Q_PROPERTY(bool wrapAround READ wrapAround NOTIFY stateChanged)
    Q_PROPERTY(int tilePadding READ tilePadding NOTIFY stateChanged)
    Q_PROPERTY(QString activeTilingPresetId READ activeTilingPresetId NOTIFY stateChanged)
    Q_PROPERTY(QVariantList tilingPresets READ tilingPresets CONSTANT)
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    Q_PROPERTY(int profileCount READ profileCount NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList resizePresets READ resizePresets NOTIFY resizePresetsChanged)
    Q_PROPERTY(int resizePresetCount READ resizePresetCount NOTIFY resizePresetsChanged)

  public:
    explicit DesktopGridModule(ModuleRegistry* registry = nullptr, QString kwinRcPath = QString(),
                               QString profilesPath = QString(), bool useDbus = true, QObject* parent = nullptr);

    QVariantList desktops() const { return m_desktopsVariant; }
    int desktopCount() const { return static_cast<int>(m_state.desktops.size()); }
    int rows() const { return m_state.rows; }
    int columns() const;
    QString currentDesktopId() const { return m_state.currentDesktopId; }
    bool wrapAround() const { return m_state.wrapAround; }
    int tilePadding() const { return m_state.tilePadding; }
    QString activeTilingPresetId() const { return m_state.activeTilingPresetId; }

    QVariantList tilingPresets() const;
    QVariantList profiles() const { return m_profilesVariant; }
    int profileCount() const { return static_cast<int>(m_profiles.size()); }
    QVariantList resizePresets() const { return m_resizePresetsVariant; }
    int resizePresetCount() const { return static_cast<int>(m_resizePresets.size()); }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool setRows(int rows);
    Q_INVOKABLE bool setWrapAround(bool enabled);
    Q_INVOKABLE bool switchToDesktop(const QString& desktopId);
    Q_INVOKABLE bool addDesktop(const QString& name = QString());
    Q_INVOKABLE bool removeDesktop(const QString& desktopId);
    Q_INVOKABLE bool renameDesktop(const QString& desktopId, const QString& newName);
    Q_INVOKABLE bool applyGridDimensions(int rows, int cols);
    Q_INVOKABLE bool applyTilingPreset(const QString& presetId, const QString& targetDesktopId = QString());
    Q_INVOKABLE bool setTilePadding(int padding);
    Q_INVOKABLE bool saveCurrentAsProfile(const QString& profileName);
    Q_INVOKABLE bool applyProfile(const QString& profileId);
    Q_INVOKABLE bool deleteProfile(const QString& profileId);
    Q_INVOKABLE QVariantMap exportProfilesToFile(const QString& filePathOrUrl) const;
    Q_INVOKABLE QVariantMap importProfilesFromFile(const QString& filePathOrUrl);

    // Easy Window Resize: custom window size presets bound to global hotkeys
    Q_INVOKABLE bool saveResizePreset(const QVariantMap& presetData);
    Q_INVOKABLE bool deleteResizePreset(const QString& presetId);
    Q_INVOKABLE bool applyResizePresetsToKWin();

  Q_SIGNALS:
    void stateChanged();
    void profilesChanged();
    void resizePresetsChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private:
    void watchConfigFile();
    void connectDbusSignals();
    bool readLiveDbusState(DesktopGridState& state) const;
    bool setDbusProperty(const QString& propName, const QVariant& value) const;
    bool reconfigureKWin() const;
    void rebuildDesktopVariantList();
    void rebuildProfilesVariantList();
    void rebuildResizePresetsVariantList();

    ModuleRegistry* m_registry = nullptr;
    QString m_kwinRcPath;
    QString m_profilesPath;
    QString m_resizePresetsPath;
    QString m_kwinScriptsDir;
    bool m_useDbus = true;

    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;

    DesktopGridState m_state;
    QVariantList m_desktopsVariant;

    QVector<DesktopGridProfile> m_profiles;
    QVariantList m_profilesVariant;

    QVector<WindowResizePreset> m_resizePresets;
    QVariantList m_resizePresetsVariant;
};

} // namespace PlasmaQoL
