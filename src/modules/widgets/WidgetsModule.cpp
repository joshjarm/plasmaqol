// SPDX-License-Identifier: GPL-3.0-or-later

#include "WidgetsModule.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

#include <KLocalizedString>

#include "FileUtils.h"
#include "ModuleRegistry.h"

namespace PlasmaQoL {

WidgetsModule::WidgetsModule(ModuleRegistry* registry, QString userPlasmoidsDir, bool runSycoca, QObject* parent)
    : QObject(parent), m_registry(registry), m_userPlasmoidsDir(std::move(userPlasmoidsDir)), m_runSycoca(runSycoca) {
    if (m_userPlasmoidsDir.isEmpty()) {
        const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        m_userPlasmoidsDir = QDir(dataHome).filePath(QStringLiteral("plasma/plasmoids"));
    }

    refresh();
}

const CompanionWidgetSpec* WidgetsModule::findCompanion(const QString& pluginId) const {
    for (const CompanionWidgetSpec& spec : m_catalog) {
        if (spec.id == pluginId) {
            return &spec;
        }
    }
    return nullptr;
}

void WidgetsModule::triggerPlasmaCacheRefresh() const {
    if (!m_runSycoca) {
        return;
    }
    const QString sycoca = QStandardPaths::findExecutable(QStringLiteral("kbuildsycoca6"));
    if (!sycoca.isEmpty()) {
        QProcess::startDetached(sycoca, {});
    }
}

void WidgetsModule::rebuildVariants() {
    m_companionVariant.clear();
    m_installedCompanionCount = 0;

    for (const CompanionWidgetSpec& spec : m_catalog) {
        if (spec.installed) {
            ++m_installedCompanionCount;
        }
        m_companionVariant.append(QVariantMap{
            {QStringLiteral("id"), spec.id},
            {QStringLiteral("name"), spec.name},
            {QStringLiteral("description"), spec.description},
            {QStringLiteral("iconName"), spec.iconName},
            {QStringLiteral("version"), spec.version},
            {QStringLiteral("metadataJson"), spec.metadataJson},
            {QStringLiteral("mainQml"), spec.mainQml},
            {QStringLiteral("installed"), spec.installed},
            {QStringLiteral("updateAvailable"), spec.updateAvailable},
        });
    }

    m_installedVariant.clear();
    for (const InstalledPlasmoidInfo& info : m_installed) {
        m_installedVariant.append(QVariantMap{
            {QStringLiteral("id"), info.id},
            {QStringLiteral("name"), info.name},
            {QStringLiteral("description"), info.description},
            {QStringLiteral("iconName"), info.iconName},
            {QStringLiteral("version"), info.version},
            {QStringLiteral("path"), info.path},
            {QStringLiteral("isCompanion"), info.isCompanion},
        });
    }
}

void WidgetsModule::refresh() {
    m_catalog = WidgetsCatalog::loadCompanionCatalog(m_userPlasmoidsDir);
    m_installed = WidgetsCatalog::scanInstalledPlasmoids(m_userPlasmoidsDir);
    rebuildVariants();

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("widgets"), m_installedCompanionCount);
    }

    Q_EMIT stateChanged();
}

bool WidgetsModule::installWidget(const QString& pluginId) {
    const CompanionWidgetSpec* spec = findCompanion(pluginId);
    if (spec == nullptr) {
        Q_EMIT statusBannerRequested(i18n("Unknown companion widget."), true);
        return false;
    }

    QString err;
    if (!WidgetsCatalog::installCompanion(m_userPlasmoidsDir, *spec, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    const QString name = spec->name;
    triggerPlasmaCacheRefresh();
    refresh();
    Q_EMIT statusBannerRequested(
        i18n("Installed \"%1\" into ~/.local/share/plasma/plasmoids/. Add it to any Plasma panel via Add Widgets…",
             name),
        false);
    return true;
}

bool WidgetsModule::uninstallWidget(const QString& pluginId) {
    const CompanionWidgetSpec* spec = findCompanion(pluginId);
    const QString label = spec != nullptr ? spec->name : pluginId;

    QString err;
    if (!WidgetsCatalog::uninstallPlasmoid(m_userPlasmoidsDir, pluginId, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    triggerPlasmaCacheRefresh();
    refresh();
    Q_EMIT statusBannerRequested(i18n("Uninstalled widget \"%1\".", label), false);
    return true;
}

bool WidgetsModule::installAllCompanions() {
    int installed = 0;
    QString err;
    for (const CompanionWidgetSpec& spec : std::as_const(m_catalog)) {
        installed += static_cast<int>(WidgetsCatalog::installCompanion(m_userPlasmoidsDir, spec, &err));
    }

    triggerPlasmaCacheRefresh();
    refresh();
    if (!err.isEmpty()) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    Q_EMIT statusBannerRequested(
        i18np("Installed 1 PlasmaQoL companion widget.", "Installed %1 PlasmaQoL companion widgets.", installed),
        false);
    return true;
}

bool WidgetsModule::uninstallAllCompanions() {
    int removed = 0;
    QString err;
    for (const CompanionWidgetSpec& spec : std::as_const(m_catalog)) {
        if (spec.installed && WidgetsCatalog::uninstallPlasmoid(m_userPlasmoidsDir, spec.id, &err)) {
            ++removed;
        }
    }

    triggerPlasmaCacheRefresh();
    refresh();
    if (!err.isEmpty()) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    Q_EMIT statusBannerRequested(
        i18np("Uninstalled 1 PlasmaQoL companion widget.", "Uninstalled %1 PlasmaQoL companion widgets.", removed),
        false);
    return true;
}

void WidgetsModule::openPlasmoidsFolder() const {
    QDir().mkpath(m_userPlasmoidsDir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(m_userPlasmoidsDir));
}

void WidgetsModule::openWidgetExplorer() const {
    QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/PlasmaShell"),
                                       QStringLiteral("org.kde.PlasmaShell"), QStringLiteral("toggleWidgetExplorer")));
}

QVariantMap WidgetsModule::exportToFile(const QString& filePathOrUrl) const {
    const QString path = localPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    const QByteArray payload = WidgetsCatalog::exportToJson(m_catalog);
    QString err;
    if (!writeWholeFile(path, payload, &err)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), path},
        {QStringLiteral("count"), m_installedCompanionCount},
    };
}

QVariantMap WidgetsModule::importFromFile(const QString& filePathOrUrl) {
    const QString path = localPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No import file selected.")}};
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read file: %1", f.errorString())}};
    }

    const WidgetsImportResult parsed = WidgetsCatalog::parseImportJson(f.readAll());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    int installed = 0;
    int skipped = 0;
    for (const QString& id : parsed.enabledWidgetIds) {
        const CompanionWidgetSpec* spec = findCompanion(id);
        if (spec == nullptr) {
            ++skipped;
            continue;
        }
        if (WidgetsCatalog::installCompanion(m_userPlasmoidsDir, *spec)) {
            ++installed;
        }
    }

    triggerPlasmaCacheRefresh();
    refresh();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("installed"), installed},
        {QStringLiteral("skipped"), skipped},
    };
}

} // namespace PlasmaQoL
