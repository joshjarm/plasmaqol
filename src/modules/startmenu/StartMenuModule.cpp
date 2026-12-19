// SPDX-License-Identifier: GPL-3.0-or-later

#include "StartMenuModule.h"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#include <KLocalizedString>

#include "ModuleRegistry.h"

namespace PlasmaQoL {

namespace {

QString normalizeLocalPath(const QString& pathOrUrl) {
    QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith(QLatin1StringView("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

QStringList defaultSystemAppDirs(const QString& userAppsDir) {
    QStringList dirs;
    const QString home = QDir::homePath();
    const QStringList candidates = {
        QDir(home).filePath(QStringLiteral(".local/share/flatpak/exports/share/applications")),
        QStringLiteral("/var/lib/flatpak/exports/share/applications"),
        QStringLiteral("/usr/local/share/applications"),
        QStringLiteral("/usr/share/applications"),
    };
    const QString cleanUser = QDir::cleanPath(userAppsDir);
    for (const QString& c : candidates) {
        const QString clean = QDir::cleanPath(c);
        if (clean != cleanUser && !dirs.contains(clean)) {
            dirs.append(clean);
        }
    }
    return dirs;
}

} // namespace

StartMenuModule::StartMenuModule(ModuleRegistry* registry, QString userAppsDir, QStringList systemAppsDirs,
                                 bool runSycoca, QObject* parent)
    : QObject(parent), m_registry(registry), m_userAppsDir(std::move(userAppsDir)),
      m_systemAppsDirs(std::move(systemAppsDirs)), m_runSycoca(runSycoca), m_model(this) {
    if (m_userAppsDir.isEmpty()) {
        const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        m_userAppsDir = QDir(dataHome).filePath(QStringLiteral("applications"));
    }
    if (m_systemAppsDirs.isEmpty()) {
        m_systemAppsDirs = defaultSystemAppDirs(m_userAppsDir);
    }

    refresh();
}

QVariantList StartMenuModule::editableCategories() const {
    QVariantList list;
    for (const QString& token : DesktopEntryIO::standardXdgCategories()) {
        list.append(QVariantMap{
            {QStringLiteral("token"), token},
            {QStringLiteral("label"), DesktopEntryIO::friendlyCategoryName(token)},
        });
    }
    return list;
}

void StartMenuModule::setFilterMode(const QString& mode) {
    if (m_filterMode == mode) {
        return;
    }
    m_filterMode = mode;
    applyFilters();
    Q_EMIT filterChanged();
}

void StartMenuModule::setCategoryFilter(const QString& category) {
    if (m_categoryFilter == category) {
        return;
    }
    m_categoryFilter = category;
    applyFilters();
    Q_EMIT filterChanged();
}

void StartMenuModule::setSearchQuery(const QString& query) {
    if (m_searchQuery == query) {
        return;
    }
    m_searchQuery = query;
    applyFilters();
    Q_EMIT filterChanged();
}

void StartMenuModule::refresh() {
    m_allEntries = DesktopEntryIO::scanDirectories(m_userAppsDir, m_systemAppsDirs);

    int visible = 0;
    int hidden = 0;
    int customized = 0;
    QSet<QString> categories;

    for (const DesktopAppEntry& item : m_allEntries) {
        if (item.hidden) {
            ++hidden;
        } else {
            ++visible;
        }
        if (item.hasOverride) {
            ++customized;
        }
        categories.insert(item.primaryCategory);
    }

    m_visibleCount = visible;
    m_hiddenCount = hidden;
    m_customizedCount = customized;

    QStringList sortedCats(categories.cbegin(), categories.cend());
    std::ranges::sort(
        sortedCats, [](const QString& a, const QString& b) { return QString::compare(a, b, Qt::CaseInsensitive) < 0; });

    m_categoryChoices.clear();
    m_categoryChoices.append(QVariantMap{
        {QStringLiteral("id"), QStringLiteral("__all__")},
        {QStringLiteral("name"), i18n("All categories (%1)", sortedCats.size())},
    });
    for (const QString& cat : sortedCats) {
        m_categoryChoices.append(QVariantMap{
            {QStringLiteral("id"), cat},
            {QStringLiteral("name"), cat},
        });
    }

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("start-menu"), m_customizedCount);
    }

    applyFilters();
    Q_EMIT countsChanged();
}

void StartMenuModule::applyFilters() {
    m_model.setFilteredEntries(m_allEntries, m_filterMode, m_categoryFilter, m_searchQuery);
}

void StartMenuModule::triggerMenuCacheRebuild() const {
    if (!m_runSycoca) {
        return;
    }
    const QString sycoca = QStandardPaths::findExecutable(QStringLiteral("kbuildsycoca6"));
    if (!sycoca.isEmpty()) {
        QProcess::startDetached(sycoca, {});
    }
}

const DesktopAppEntry* StartMenuModule::findEntry(const QString& desktopId) const {
    for (const DesktopAppEntry& item : m_allEntries) {
        if (item.desktopId == desktopId) {
            return &item;
        }
    }
    return nullptr;
}

bool StartMenuModule::toggleHidden(const QString& desktopId) {
    const DesktopAppEntry* entry = findEntry(desktopId);
    if (entry == nullptr) {
        return false;
    }
    return saveEntryEdit(desktopId, entry->name, entry->comment, entry->iconName, entry->categories, !entry->hidden);
}

bool StartMenuModule::saveEntryEdit(const QString& desktopId, const QString& newName, const QString& newComment,
                                    const QString& newIcon, const QStringList& newCategories, bool hidden) {
    const DesktopAppEntry* entry = findEntry(desktopId);
    if (entry == nullptr) {
        Q_EMIT statusBannerRequested(i18n("Application entry not found."), true);
        return false;
    }

    QString err;
    if (!DesktopEntryIO::writeUserOverride(m_userAppsDir, *entry, newName, newComment, newIcon, newCategories, hidden,
                                           &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(hidden ? i18n("Hidden \"%1\" from the Start Menu.", newName.trimmed())
                                        : i18n("Updated Start Menu entry for \"%1\".", newName.trimmed()),
                                 false);
    refresh();
    return true;
}

bool StartMenuModule::revertOverride(const QString& desktopId) {
    const DesktopAppEntry* entry = findEntry(desktopId);
    if (entry == nullptr) {
        return false;
    }
    const QString name = entry->name;
    QString err;
    if (!DesktopEntryIO::revertUserOverride(m_userAppsDir, *entry, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(i18n("Reverted \"%1\" back to its system default.", name), false);
    refresh();
    return true;
}

QVariantMap StartMenuModule::exportOverridesToFile(const QString& filePathOrUrl) const {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    const QByteArray payload = DesktopEntryIO::exportOverridesToJson(m_allEntries);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not write export file: %1", f.errorString())}};
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), path},
        {QStringLiteral("count"), m_customizedCount},
    };
}

QVariantMap StartMenuModule::importOverridesFromFile(const QString& filePathOrUrl) {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No import file selected.")}};
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read file: %1", f.errorString())}};
    }

    const StartMenuImportResult parsed = DesktopEntryIO::parseImportJson(f.readAll());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    int applied = 0;
    int skipped = 0;
    for (const StartMenuOverrideRecord& rec : parsed.overrides) {
        const DesktopAppEntry* existing = findEntry(rec.desktopId);
        if (existing == nullptr) {
            ++skipped;
            continue;
        }
        QString err;
        if (DesktopEntryIO::writeUserOverride(m_userAppsDir, *existing, rec.name, rec.comment, rec.iconName,
                                              rec.categories, rec.hidden, &err)) {
            ++applied;
        }
    }

    triggerMenuCacheRebuild();
    refresh();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("applied"), applied},
        {QStringLiteral("skipped"), skipped},
    };
}

} // namespace PlasmaQoL
