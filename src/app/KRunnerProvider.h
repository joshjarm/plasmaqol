// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QDBusArgument>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantMap>

#include "SuiteBundleManager.h"

namespace PlasmaQoL {

struct KRunnerRemoteMatch {
    QString id;
    QString text;
    QString iconName;
    int categoryRelevance = 0;
    double relevance = 0.0;
    QVariantMap properties;
};

struct KRunnerRemoteAction {
    QString id;
    QString text;
    QString iconName;
};

using KRunnerRemoteMatches = QList<KRunnerRemoteMatch>;
using KRunnerRemoteActions = QList<KRunnerRemoteAction>;

class KRunnerProvider : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.krunner1")

  public:
    explicit KRunnerProvider(SuiteModules modules, QObject* parent = nullptr);

    /// Register /krunner on the D-Bus session bus (service io.github.joshjarm.plasmaqol).
    bool registerOnSessionBus();

  public Q_SLOTS:
    PlasmaQoL::KRunnerRemoteActions Actions() const;
    PlasmaQoL::KRunnerRemoteMatches Match(const QString& query) const;
    void Run(const QString& matchId, const QString& actionId);

  Q_SIGNALS:
    void openSectionRequested(const QString& sectionId);

  private:
    SuiteModules m_modules;
};

} // namespace PlasmaQoL

Q_DECLARE_METATYPE(PlasmaQoL::KRunnerRemoteMatch)
Q_DECLARE_METATYPE(PlasmaQoL::KRunnerRemoteMatches)
Q_DECLARE_METATYPE(PlasmaQoL::KRunnerRemoteAction)
Q_DECLARE_METATYPE(PlasmaQoL::KRunnerRemoteActions)

QDBusArgument& operator<<(QDBusArgument& argument, const PlasmaQoL::KRunnerRemoteMatch& match);
const QDBusArgument& operator>>(const QDBusArgument& argument, PlasmaQoL::KRunnerRemoteMatch& match);
QDBusArgument& operator<<(QDBusArgument& argument, const PlasmaQoL::KRunnerRemoteAction& action);
const QDBusArgument& operator>>(const QDBusArgument& argument, PlasmaQoL::KRunnerRemoteAction& action);
