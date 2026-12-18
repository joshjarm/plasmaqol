// SPDX-License-Identifier: GPL-3.0-or-later

#include "Notifier.h"

#include <KLocalizedString>
#include <KNotification>

namespace PlasmaQoL {

Notifier::Notifier(QObject* parent) : QObject(parent) {}

void Notifier::notifyMountFailed(const QString& shareId, const QString& shareName, const QString& summary) {
    auto* notif = new KNotification(QStringLiteral("mountFailed"), KNotification::CloseOnTimeout, this);
    notif->setComponentName(QStringLiteral("plasmaqol"));
    notif->setIconName(QStringLiteral("network-server-symbolic"));
    notif->setTitle(i18n("%1 couldn't mount", shareName));
    notif->setText(summary);
    notif->setUrgency(KNotification::HighUrgency);

    auto* fixAction = notif->addAction(i18n("Fix…"));
    connect(fixAction, &KNotificationAction::activated, this, [this, shareId] { Q_EMIT fixActionTriggered(shareId); });

    notif->sendEvent();
}

void Notifier::notifyShareDropped(const QString& shareId, const QString& shareName, const QString& summary) {
    auto* notif = new KNotification(QStringLiteral("shareDropped"), KNotification::CloseOnTimeout, this);
    notif->setComponentName(QStringLiteral("plasmaqol"));
    notif->setIconName(QStringLiteral("network-server-symbolic"));
    notif->setTitle(i18n("%1 disconnected", shareName));
    notif->setText(summary);
    notif->setUrgency(KNotification::NormalUrgency);

    auto* fixAction = notif->addAction(i18n("Fix…"));
    connect(fixAction, &KNotificationAction::activated, this, [this, shareId] { Q_EMIT fixActionTriggered(shareId); });

    notif->sendEvent();
}

void Notifier::notifyShareRecovered(const QString& shareId, const QString& shareName) {
    auto* notif = new KNotification(QStringLiteral("shareRecovered"), KNotification::CloseOnTimeout, this);
    notif->setComponentName(QStringLiteral("plasmaqol"));
    notif->setIconName(QStringLiteral("network-server-symbolic"));
    notif->setTitle(i18n("%1 is back online", shareName));
    notif->setText(i18n("The network share mounted cleanly."));
    notif->setUrgency(KNotification::LowUrgency);

    auto* openAction = notif->addAction(i18n("Open"));
    connect(openAction, &KNotificationAction::activated, this, [this, shareId] { Q_EMIT openShareTriggered(shareId); });

    notif->sendEvent();
}

} // namespace PlasmaQoL
