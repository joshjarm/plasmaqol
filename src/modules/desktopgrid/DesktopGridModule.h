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
    Q_PROPERTY(QVariantMap viewportSettings READ viewportSettings NOTIFY viewportSettingsChanged)
    Q_PROPERTY(QVariantList customSnapLayouts READ customSnapLayouts NOTIFY customSnapLayoutsChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(bool capturingWindow READ capturingWindow NOTIFY capturingWindowChanged)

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
    QVariantMap viewportSettings() const;
    QVariantList customSnapLayouts() const { return m_customSnapLayoutsVariant; }
    QVariantList monitors() const { return m_monitorsVariant; }
    bool capturingWindow() const { return m_capturingWindow; }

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
    Q_INVOKABLE void captureWindowSize();

    // Overview, Desktop Switcher, Alt+Tab TabBox, and Virtual Desktop Strip viewport controls
    Q_INVOKABLE bool updateViewportSettings(const QVariantMap& updates);

    // Quick Tiling & Custom Snap Zone Designer
    Q_INVOKABLE QString tilesJsonForPreset(const QString& presetId) const;
    Q_INVOKABLE QVariantList previewSnapZones(const QString& tilesJson) const;
    Q_INVOKABLE bool applyCustomSnapLayout(const QString& tilesJson, const QStringList& zoneShortcuts = {},
                                           const QString& targetDesktopId = QString());
    Q_INVOKABLE bool saveCustomSnapLayout(const QString& id, const QString& name, const QString& tilesJson,
                                          const QStringList& zoneShortcuts = {});
    Q_INVOKABLE bool deleteCustomSnapLayout(const QString& layoutId);
    Q_INVOKABLE bool applyEasySnap(const QString& mode, bool electricBorderTiling, const QString& tilesJson);
    Q_INVOKABLE QVariantMap monitorSnapLayout(const QString& outputName) const;
    Q_INVOKABLE bool applyMonitorSnapLayout(const QString& outputName, const QString& tilesJson,
                                            const QStringList& zoneShortcuts = {},
                                            const QString& targetDesktopId = QString());

    // Live hotkey recorder helper for QML Keys.onPressed
    Q_INVOKABLE QString formatKeyEvent(int key, int modifiers) const;

  Q_SIGNALS:
    void stateChanged();
    void profilesChanged();
    void resizePresetsChanged();
    void viewportSettingsChanged();
    void customSnapLayoutsChanged();
    void monitorsChanged();
    void capturingWindowChanged();
    void windowSizeCaptured(const QVariantMap& windowInfo);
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
    void rebuildCustomSnapLayoutsVariantList();
    void rebuildMonitorsVariantList();
    /// `actionPrefix` names the script's global shortcuts, which are forgotten first so changed keys take effect.
    void reloadKWinScript(const QString& pluginId, const QString& actionPrefix, const QString& relativeFile) const;

    QStringList desktopIds() const;
    /// The layout in effect on a monitor (empty = the shared one) and desktop; empty tilesJson if none was applied.
    SnapAssignment effectiveSnapLayout(const QString& output, const QString& desktopId) const;
    /// Record, save and activate layouts. `replaceAll` first forgets everything applied before.
    bool applySnapAssignments(const QVector<SnapAssignment>& added, bool replaceAll = false);
    bool installSnapScripts(QString* errorOut);
    bool runLiveTiles(const QVector<LiveTilesJob>& jobs) const;

    ModuleRegistry* m_registry = nullptr;
    QString m_kwinRcPath;
    QString m_kwinOutputConfigPath;
    QString m_profilesPath;
    QString m_resizePresetsPath;
    QString m_snapLayoutsPath;
    QString m_snapAssignmentsPath;
    QString m_desktopBarConfigPath;
    QString m_kwinScriptsDir;
    QString m_kwinTabBoxDir;
    bool m_useDbus = true;
    bool m_capturingWindow = false;

    QFileSystemWatcher m_watcher;
    QTimer m_reloadTimer;

    DesktopGridState m_state;
    QVariantList m_desktopsVariant;

    QVector<DesktopGridProfile> m_profiles;
    QVariantList m_profilesVariant;

    QVector<WindowResizePreset> m_resizePresets;
    QVariantList m_resizePresetsVariant;

    DesktopViewportSettings m_viewport;
    QVector<CustomSnapLayout> m_customSnapLayouts;
    QVariantList m_customSnapLayoutsVariant;
    QVector<SnapAssignment> m_snapAssignments;
    QVariantList m_monitorsVariant;
};

} // namespace PlasmaQoL
