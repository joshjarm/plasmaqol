// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>

#include <QObject>
#include <QPointer>
#include <QString>

#include "SuiteBundleManager.h"

class KStatusNotifierItem;
class QMenu;

namespace PlasmaQoL {

class SettingsStore;

class TrayManager : public QObject {
    Q_OBJECT

  public:
    explicit TrayManager(SuiteModules modules, SettingsStore* settings, QObject* parent = nullptr);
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
    SuiteModules m_modules;
    SettingsStore* m_settings = nullptr;
    std::unique_ptr<KStatusNotifierItem> m_sni;
    QPointer<QMenu> m_menu;
};

} // namespace PlasmaQoL
