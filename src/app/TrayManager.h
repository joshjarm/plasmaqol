// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

#include <QObject>
#include <QPointer>
#include <QString>

class KStatusNotifierItem;
class QMenu;

namespace PlasmaQoL {

class SettingsStore;
class SharesModule;

class TrayManager : public QObject {
    Q_OBJECT

  public:
    explicit TrayManager(SharesModule* sharesModule, SettingsStore* settings, QObject* parent = nullptr);
    ~TrayManager() override;

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_sni != nullptr; }

  Q_SIGNALS:
    void openWindowRequested();
    void openShareDetailsRequested(const QString& shareId);
    void quitRequested();

  private Q_SLOTS:
    void rebuildMenu();

  private:
    SharesModule* m_shares = nullptr;
    SettingsStore* m_settings = nullptr;
    std::unique_ptr<KStatusNotifierItem> m_sni;
    QPointer<QMenu> m_menu;
};

} // namespace PlasmaQoL
