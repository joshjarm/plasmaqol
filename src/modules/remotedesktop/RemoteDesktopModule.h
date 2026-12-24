// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include "RdpSetup.h"

namespace PlasmaQoL {

/// Chooses which monitors Plasma's RDP server shows. The server itself, its port and who may sign in stay in System
/// Settings.
class RemoteDesktopModule : public QObject {
    Q_OBJECT

    Q_PROPERTY(bool installed READ installed CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool serverRunning READ serverRunning NOTIFY stateChanged)
    /// False while PlasmaQoL is set up to choose the monitor but the plain server runs instead.
    Q_PROPERTY(bool switchRunning READ switchRunning NOTIFY stateChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY stateChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY stateChanged)
    Q_PROPERTY(QString shortcut READ shortcut NOTIFY stateChanged)

  public:
    explicit RemoteDesktopModule(QString configDir = QString(), QString switchProgram = QString(), bool useDbus = true,
                                 QObject* parent = nullptr);

    bool installed() const { return m_installed; }
    bool busy() const { return m_busy; }
    bool serverRunning() const { return m_serverRunning; }
    bool switchRunning() const { return !m_switchState.isEmpty(); }
    /// "plasma" (all monitors in one picture), "one" or "each".
    QString mode() const { return RdpSetupIO::modeId(m_setup.mode); }
    /// From left to right.
    QVariantList monitors() const;
    QString shortcut() const { return m_switchState.value(QStringLiteral("shortcut")).toString(); }

    Q_INVOKABLE void refresh();
    /// Whether setMode() would restart a running server, which disconnects everyone.
    Q_INVOKABLE bool needsRestart(const QString& mode) const;
    Q_INVOKABLE bool setMode(const QString& mode, const QString& monitor = QString());
    /// Show another monitor, at once if someone is connected.
    Q_INVOKABLE bool showMonitor(const QString& name);
    Q_INVOKABLE void showNextMonitor();
    Q_INVOKABLE void setShortcut(const QString& keys);
    Q_INVOKABLE QString formatKeyEvent(int key, int modifiers) const;
    Q_INVOKABLE void restartServer();
    Q_INVOKABLE void openServerSettings();

    QJsonObject snapshot() const;
    /// Takes effect when the server starts the next time, so that restoring a snapshot disconnects nobody.
    QVariantMap restoreSnapshot(const QJsonObject& snapshot);

  Q_SIGNALS:
    void stateChanged();
    void statusBannerRequested(const QString& message, bool isError);

  private Q_SLOTS:
    void refreshSwitch();
    void refreshServer();

  private:
    bool writeSetup(const RdpSetup& setup);
    void reloadSystemd(const std::function<void()>& then = {});
    void callSwitch(const QString& method, const QVariantList& arguments = {},
                    const std::function<void(bool)>& then = {});
    void giveUpOnSwitch();
    void setBusy(bool busy);

    QString m_configDir;
    QString m_switchProgram;
    bool m_useDbus;
    bool m_installed;
    bool m_busy = false;
    bool m_serverRunning = false;
    RdpSetup m_setup;
    QJsonObject m_switchState; ///< Empty while the switch is not running
    QTimer m_switchDeadline;
};

} // namespace PlasmaQoL
