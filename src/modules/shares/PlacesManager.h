// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QString>

namespace PlasmaQoL {

class PlacesManager : public QObject {
    Q_OBJECT

  public:
    explicit PlacesManager(QObject* parent = nullptr);

    void addPlace(const QString& label, const QString& mountPoint);
    void removePlace(const QString& mountPoint);
    bool hasPlace(const QString& mountPoint) const;
};

} // namespace PlasmaQoL
