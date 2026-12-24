// SPDX-License-Identifier: GPL-3.0-or-later

#include "KRunnerProvider.h"

#include <QDBusConnection>
#include <QDBusMetaType>

#include <KLocalizedString>

#include "DesktopGridModule.h"
#include "SharesModule.h"
#include "TerminalKeysModule.h"
#include "TitleBarsModule.h"

QDBusArgument& operator<<(QDBusArgument& argument, const PlasmaQoL::KRunnerRemoteMatch& match) {
    argument.beginStructure();
    argument << match.id << match.text << match.iconName << match.categoryRelevance << match.relevance
             << match.properties;
    argument.endStructure();
    return argument;
}

const QDBusArgument& operator>>(const QDBusArgument& argument, PlasmaQoL::KRunnerRemoteMatch& match) {
    argument.beginStructure();
    argument >> match.id >> match.text >> match.iconName >> match.categoryRelevance >> match.relevance >>
        match.properties;
    argument.endStructure();
    return argument; // NOLINT(bugprone-return-const-ref-from-parameter)
}

QDBusArgument& operator<<(QDBusArgument& argument, const PlasmaQoL::KRunnerRemoteAction& action) {
    argument.beginStructure();
    argument << action.id << action.text << action.iconName;
    argument.endStructure();
    return argument;
}

const QDBusArgument& operator>>(const QDBusArgument& argument, PlasmaQoL::KRunnerRemoteAction& action) {
    argument.beginStructure();
    argument >> action.id >> action.text >> action.iconName;
    argument.endStructure();
    return argument; // NOLINT(bugprone-return-const-ref-from-parameter)
}

namespace PlasmaQoL {

namespace {

bool matchesFilter(const QString& haystack, const QString& needle) {
    if (needle.isEmpty()) {
        return true;
    }
    return haystack.contains(needle, Qt::CaseInsensitive);
}

} // namespace

KRunnerProvider::KRunnerProvider(SuiteModules modules, QObject* parent) : QObject(parent), m_modules(modules) {
    qDBusRegisterMetaType<KRunnerRemoteMatch>();
    qDBusRegisterMetaType<KRunnerRemoteMatches>();
    qDBusRegisterMetaType<KRunnerRemoteAction>();
    qDBusRegisterMetaType<KRunnerRemoteActions>();
}

bool KRunnerProvider::registerOnSessionBus() {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return false;
    }
    return bus.registerObject(QStringLiteral("/krunner"), this, QDBusConnection::ExportAllSlots);
}

KRunnerRemoteActions KRunnerProvider::Actions() const {
    return {};
}

KRunnerRemoteMatches KRunnerProvider::Match(const QString& query) const {
    const QString trimmed = query.trimmed();
    QString subQuery;
    if (trimmed.compare(QLatin1StringView("qol"), Qt::CaseInsensitive) == 0 ||
        trimmed.compare(QLatin1StringView("plasmaqol"), Qt::CaseInsensitive) == 0) {
        subQuery.clear();
    } else if (trimmed.startsWith(QLatin1StringView("qol "), Qt::CaseInsensitive)) {
        subQuery = trimmed.mid(4).trimmed();
    } else if (trimmed.startsWith(QLatin1StringView("plasmaqol "), Qt::CaseInsensitive)) {
        subQuery = trimmed.mid(10).trimmed();
    } else {
        return {};
    }

    KRunnerRemoteMatches matches;

    auto addMatch = [&](const QString& id, const QString& text, const QString& subtitle, const QString& icon,
                        double relevance) {
        if (!matchesFilter(text + QLatin1Char(' ') + subtitle, subQuery)) {
            return;
        }
        matches.append(KRunnerRemoteMatch{
            .id = id,
            .text = text,
            .iconName = icon,
            .categoryRelevance = 50,
            .relevance = relevance,
            .properties =
                {
                    {QStringLiteral("subtext"), subtitle},
                    {QStringLiteral("category"), i18n("PlasmaQoL")},
                },
        });
    };

    if (m_modules.shares != nullptr) {
        const QVariantList shares = m_modules.shares->managedSummaryList();
        for (const QVariant& itemVar : shares) {
            const QVariantMap item = itemVar.toMap();
            const QString shareId = item.value(QStringLiteral("shareId")).toString();
            const QString name = item.value(QStringLiteral("displayName")).toString();
            const QString mountPoint = item.value(QStringLiteral("mountPoint")).toString();
            const bool mounted = item.value(QStringLiteral("isMounted")).toBool();

            addMatch(
                QStringLiteral("share-toggle:%1:%2").arg(mounted ? QStringLiteral("1") : QStringLiteral("0"), shareId),
                mounted ? i18n("Unmount share %1", name) : i18n("Mount share %1", name), mountPoint,
                mounted ? QStringLiteral("media-eject-symbolic") : QStringLiteral("media-playback-start-symbolic"),
                0.9);
            addMatch(QStringLiteral("share-open:%1").arg(mountPoint), i18n("Open share %1 in Dolphin", name),
                     mountPoint, QStringLiteral("folder-open-symbolic"), 0.85);
        }
    }

    if (m_modules.desktopGrid != nullptr) {
        for (const QVariant& pVar : m_modules.desktopGrid->profiles()) {
            const QVariantMap p = pVar.toMap();
            const QString id = p.value(QStringLiteral("id")).toString();
            const QString name = p.value(QStringLiteral("name")).toString();
            addMatch(QStringLiteral("grid-profile:%1").arg(id), i18n("Desktop setup: %1", name),
                     i18n("Switch to these virtual desktops and snap layouts"),
                     QStringLiteral("preferences-desktop-virtualdesktops"), 0.88);
        }
    }

    if (m_modules.terminalKeys != nullptr) {
        for (const QVariant& kVar : m_modules.terminalKeys->profiles()) {
            const QVariantMap kp = kVar.toMap();
            const QString name = kp.value(QStringLiteral("name")).toString();
            addMatch(QStringLiteral("konsole-profile:%1").arg(name), i18n("Launch Konsole: %1", name),
                     i18n("Open Konsole with this profile"), QStringLiteral("utilities-terminal"), 0.82);
        }
    }

    if (m_modules.titleBars != nullptr) {
        const bool enabled = m_modules.titleBars->borderlessMaximized();
        addMatch(QStringLiteral("titlebars-borderless"),
                 enabled ? i18n("Disable Borderless Maximized Windows") : i18n("Enable Borderless Maximized Windows"),
                 i18n("Toggle KWin BorderlessMaximizedWindows"), QStringLiteral("preferences-system-windows"), 0.8);
    }

    addMatch(QStringLiteral("open-section:shares"), i18n("Open PlasmaQoL"), i18n("Launch PlasmaQoL desktop suite"),
             QStringLiteral("io.github.joshjarm.plasmaqol"), 0.7);

    return matches;
}

void KRunnerProvider::Run(const QString& matchId, const QString& /*actionId*/) {
    if (matchId.startsWith(QLatin1StringView("share-toggle:"))) {
        if (m_modules.shares != nullptr) {
            const QString rest = matchId.mid(13);
            const bool mounted = rest.startsWith(QLatin1StringView("1:"));
            const QString shareId = rest.mid(2);
            m_modules.shares->toggleMount(shareId, mounted);
        }
        return;
    }
    if (matchId.startsWith(QLatin1StringView("share-open:"))) {
        if (m_modules.shares != nullptr) {
            m_modules.shares->openInDolphin(matchId.mid(11));
        }
        return;
    }
    if (matchId.startsWith(QLatin1StringView("grid-profile:"))) {
        if (m_modules.desktopGrid != nullptr) {
            m_modules.desktopGrid->applyProfile(matchId.mid(13));
        }
        return;
    }
    if (matchId.startsWith(QLatin1StringView("konsole-profile:"))) {
        if (m_modules.terminalKeys != nullptr) {
            m_modules.terminalKeys->launchProfile(matchId.mid(16));
        }
        return;
    }
    if (matchId == QLatin1StringView("titlebars-borderless")) {
        if (m_modules.titleBars != nullptr) {
            m_modules.titleBars->setBorderlessMaximized(!m_modules.titleBars->borderlessMaximized());
        }
        return;
    }
    if (matchId.startsWith(QLatin1StringView("open-section:"))) {
        Q_EMIT openSectionRequested(matchId.mid(13));
    }
}

} // namespace PlasmaQoL
