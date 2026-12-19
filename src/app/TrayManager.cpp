// SPDX-License-Identifier: GPL-3.0-or-later

#include "TrayManager.h"

#include <QIcon>
#include <QMenu>

#include <KLocalizedString>
#include <KStatusNotifierItem>

#include "SettingsStore.h"
#include "SharesModule.h"

namespace PlasmaQoL {

TrayManager::TrayManager(SharesModule* sharesModule, SettingsStore* settings, QObject* parent)
    : QObject(parent), m_shares(sharesModule), m_settings(settings) {
    if (m_shares != nullptr) {
        connect(m_shares, &SharesModule::countsChanged, this, &TrayManager::rebuildMenu);
    }
    if (m_settings != nullptr) {
        connect(m_settings, &SettingsStore::trayEnabledChanged, this,
                [this] { setEnabled(m_settings->trayEnabled()); });
        setEnabled(m_settings->trayEnabled());
    }
}

TrayManager::~TrayManager() = default;

void TrayManager::setEnabled(bool enabled) {
    if (enabled == (m_sni != nullptr)) {
        return;
    }

    if (!enabled) {
        // KStatusNotifierItem owns the context QMenu and deletes it on destruction.
        m_sni.reset();
        return;
    }

    m_sni = std::make_unique<KStatusNotifierItem>(QStringLiteral("io.github.joshjarm.plasmaqol"));
    m_sni->setCategory(KStatusNotifierItem::SystemServices);
    m_sni->setTitle(i18n("PlasmaQoL — Network Shares"));
    m_sni->setIconByPixmap(QIcon(QStringLiteral(":/qt/qml/io/github/joshjarm/plasmaqol/icons/"
                                                "io.github.joshjarm.plasmaqol.svg")));
    m_sni->setStandardActionsEnabled(false);

    connect(m_sni.get(), &KStatusNotifierItem::activateRequested, this,
            [this](bool /*active*/, const QPoint& /*pos*/) { Q_EMIT openWindowRequested(); });

    auto* menu = new QMenu();
    m_menu = menu;
    m_sni->setContextMenu(menu);
    rebuildMenu();
}

void TrayManager::rebuildMenu() {
    if (!m_sni || !m_menu || m_shares == nullptr) {
        return;
    }

    m_menu->clear();

    const int problemCount = m_shares->problemCount();
    m_sni->setStatus(problemCount > 0 ? KStatusNotifierItem::NeedsAttention : KStatusNotifierItem::Active);
    m_sni->setToolTipTitle(i18n("PlasmaQoL — Network Shares"));
    m_sni->setToolTipSubTitle(
        problemCount > 0
            ? i18np("%2 mounted · 1 problem", "%2 mounted · %1 problems", problemCount, m_shares->mountedCount())
            : i18n("%1 mounted · %2 managed", m_shares->mountedCount(), m_shares->managedCount()));

    auto* headerAction =
        m_menu->addAction(QIcon::fromTheme(QStringLiteral("network-server-symbolic")), i18n("Network Shares"));
    headerAction->setEnabled(false);
    m_menu->addSeparator();

    const QVariantList shares = m_shares->managedSummaryList();
    if (shares.isEmpty()) {
        auto* emptyAct = m_menu->addAction(i18n("No managed shares"));
        emptyAct->setEnabled(false);
    } else {
        for (const QVariant& itemVar : shares) {
            const QVariantMap item = itemVar.toMap();
            const QString shareId = item.value(QStringLiteral("shareId")).toString();
            const QString name = item.value(QStringLiteral("displayName")).toString();
            const QString mountPoint = item.value(QStringLiteral("mountPoint")).toString();
            const QString statusLabel = item.value(QStringLiteral("statusLabel")).toString();
            const bool isMounted = item.value(QStringLiteral("isMounted")).toBool();
            const bool isProblem = item.value(QStringLiteral("isProblem")).toBool();

            QString dot = QStringLiteral("○ ");
            if (isProblem) {
                dot = QStringLiteral("! ");
            } else if (isMounted) {
                dot = QStringLiteral("● ");
            }
            QString escapedName = name;
            escapedName.replace(QLatin1Char('&'), QStringLiteral("&&"));
            auto* sub = m_menu->addMenu(dot + i18n("%1 (%2)", escapedName, statusLabel));

            if (isProblem) {
                auto* fixAct = sub->addAction(QIcon::fromTheme(QStringLiteral("tools-wizard")), i18n("Fix…"));
                connect(fixAct, &QAction::triggered, this,
                        [this, shareId] { Q_EMIT openShareDetailsRequested(shareId); });
            } else {
                auto* openAct =
                    sub->addAction(QIcon::fromTheme(QStringLiteral("folder-open-symbolic")), i18n("Open in Dolphin"));
                connect(openAct, &QAction::triggered, this,
                        [this, mountPoint] { m_shares->openInDolphin(mountPoint); });
            }

            auto* toggleAct =
                sub->addAction(QIcon::fromTheme(isMounted ? QStringLiteral("media-eject-symbolic")
                                                          : QStringLiteral("media-playback-start-symbolic")),
                               isMounted ? i18n("Unmount") : i18n("Mount"));
            connect(toggleAct, &QAction::triggered, this,
                    [this, shareId, isMounted] { m_shares->toggleMount(shareId, isMounted); });
        }
    }

    m_menu->addSeparator();

    if (!shares.isEmpty()) {
        auto* mountAllAct =
            m_menu->addAction(QIcon::fromTheme(QStringLiteral("media-playback-start-symbolic")), i18n("Mount all"));
        connect(mountAllAct, &QAction::triggered, m_shares, &SharesModule::mountAll);
    }

    auto* refreshAct = m_menu->addAction(QIcon::fromTheme(QStringLiteral("view-refresh")), i18n("Refresh"));
    connect(refreshAct, &QAction::triggered, m_shares, &SharesModule::refresh);

    auto* openAppAct = m_menu->addAction(i18n("Open PlasmaQoL"));
    connect(openAppAct, &QAction::triggered, this, &TrayManager::openWindowRequested);

    m_menu->addSeparator();
    auto* quitAct = m_menu->addAction(QIcon::fromTheme(QStringLiteral("application-exit")), i18n("Quit"));
    connect(quitAct, &QAction::triggered, this, &TrayManager::quitRequested);
}

} // namespace PlasmaQoL
