// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

#include <KSharedConfig>

namespace PlasmaQoL {

class SettingsStore : public QObject {
    Q_OBJECT

    Q_PROPERTY(int windowWidth READ windowWidth WRITE setWindowWidth NOTIFY windowWidthChanged)
    Q_PROPERTY(int windowHeight READ windowHeight WRITE setWindowHeight NOTIFY windowHeightChanged)
    Q_PROPERTY(QString defaultMountBase READ defaultMountBase WRITE setDefaultMountBase NOTIFY defaultMountBaseChanged)
    Q_PROPERTY(bool trayEnabled READ trayEnabled WRITE setTrayEnabled NOTIFY trayEnabledChanged)
    Q_PROPERTY(bool startAtLogin READ startAtLogin WRITE setStartAtLogin NOTIFY startAtLoginChanged)
    Q_PROPERTY(QString activeFilter READ activeFilter WRITE setActiveFilter NOTIFY activeFilterChanged)

  public:
    explicit SettingsStore(const QString& configFilePath = QString(), QObject* parent = nullptr);

    int windowWidth() const;
    void setWindowWidth(int width);

    int windowHeight() const;
    void setWindowHeight(int height);

    QString defaultMountBase() const;
    void setDefaultMountBase(const QString& path);

    bool trayEnabled() const;
    void setTrayEnabled(bool enabled);

    bool startAtLogin() const;
    void setStartAtLogin(bool enabled);

    QString activeFilter() const;
    void setActiveFilter(const QString& filter);

    Q_INVOKABLE void resetToDefaults();

    static QString normalizeMountBase(const QString& rawPath);

  Q_SIGNALS:
    void windowWidthChanged();
    void windowHeightChanged();
    void defaultMountBaseChanged();
    void trayEnabledChanged();
    void startAtLoginChanged();
    void activeFilterChanged();

  private:
    void load();
    void save();

    KSharedConfig::Ptr m_config;
    int m_windowWidth = 1200;
    int m_windowHeight = 760;
    QString m_defaultMountBase = QStringLiteral("/var/mnt");
    bool m_trayEnabled = true;
    bool m_startAtLogin = false;
    QString m_activeFilter = QStringLiteral("all");
};

} // namespace PlasmaQoL
