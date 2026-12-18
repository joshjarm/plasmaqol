// SPDX-License-Identifier: GPL-3.0-or-later

#include "PlacesManager.h"

#include <QUrl>

#include <KFilePlacesModel>

namespace PlasmaQoL {

PlacesManager::PlacesManager(QObject* parent) : QObject(parent) {}

void PlacesManager::addPlace(const QString& label, const QString& mountPoint) {
    if (mountPoint.isEmpty()) {
        return;
    }
    KFilePlacesModel model;
    const QUrl targetUrl = QUrl::fromLocalFile(mountPoint);

    // Avoid duplicating an existing entry for the same mount point.
    for (int row = 0; row < model.rowCount(); ++row) {
        const QModelIndex idx = model.index(row, 0);
        if (model.url(idx) == targetUrl) {
            return;
        }
    }

    model.addPlace(label.isEmpty() ? mountPoint : label, targetUrl, QStringLiteral("folder-network"));
}

void PlacesManager::removePlace(const QString& mountPoint) {
    if (mountPoint.isEmpty()) {
        return;
    }
    KFilePlacesModel model;
    const QUrl targetUrl = QUrl::fromLocalFile(mountPoint);

    for (int row = model.rowCount() - 1; row >= 0; --row) {
        const QModelIndex idx = model.index(row, 0);
        if (!model.isDevice(idx) && model.url(idx) == targetUrl) {
            model.removePlace(idx);
        }
    }
}

bool PlacesManager::hasPlace(const QString& mountPoint) const {
    if (mountPoint.isEmpty()) {
        return false;
    }
    KFilePlacesModel model;
    const QUrl targetUrl = QUrl::fromLocalFile(mountPoint);

    for (int row = 0; row < model.rowCount(); ++row) {
        const QModelIndex idx = model.index(row, 0);
        if (model.url(idx) == targetUrl) {
            return true;
        }
    }
    return false;
}

} // namespace PlasmaQoL
