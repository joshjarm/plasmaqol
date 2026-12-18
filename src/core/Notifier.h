// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

namespace PlasmaQoL {

class Notifier : public QObject {
    Q_OBJECT

  public:
    explicit Notifier(QObject* parent = nullptr);

    void notifyMountFailed(const QString& shareId, const QString& shareName, const QString& summary);
    void notifyShareDropped(const QString& shareId, const QString& shareName, const QString& summary);
    void notifyShareRecovered(const QString& shareId, const QString& shareName);

  Q_SIGNALS:
    void fixActionTriggered(const QString& shareId);
    void openShareTriggered(const QString& shareId);
};

} // namespace PlasmaQoL
