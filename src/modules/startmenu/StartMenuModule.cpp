// SPDX-License-Identifier: GPL-3.0-or-later

#include "StartMenuModule.h"

#include <algorithm>

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
                                 bool runSycoca, QString statsRcPath, QString menuFilePath, QString desktopDirsPath,
                                 QObject* parent)
    : QObject(parent), m_registry(registry), m_userAppsDir(std::move(userAppsDir)),
      m_systemAppsDirs(std::move(systemAppsDirs)), m_runSycoca(runSycoca), m_statsRcPath(std::move(statsRcPath)),
      m_menuFilePath(std::move(menuFilePath)), m_desktopDirsPath(std::move(desktopDirsPath)), m_model(this) {
    if (m_userAppsDir.isEmpty()) {
        const QString dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        m_userAppsDir = QDir(dataHome).filePath(QStringLiteral("applications"));
    }
    if (m_systemAppsDirs.isEmpty()) {
        m_systemAppsDirs = defaultSystemAppDirs(m_userAppsDir);
    }
    if (m_runSycoca) {
        if (m_statsRcPath.isEmpty()) {
            m_statsRcPath = StartMenuLayoutIO::defaultStatsRcPath();
        }
        if (m_menuFilePath.isEmpty()) {
            m_menuFilePath = StartMenuLayoutIO::defaultMenuFilePath();
        }
        if (m_desktopDirsPath.isEmpty()) {
            m_desktopDirsPath = StartMenuLayoutIO::defaultDesktopDirectoriesDir();
        }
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
    m_favoriteIds = StartMenuLayoutIO::readFavoriteDesktopIds(m_statsRcPath);
    m_customCategories = StartMenuLayoutIO::readCustomCategories(m_menuFilePath, m_desktopDirsPath);

    const QSet<QString> favSet(m_favoriteIds.cbegin(), m_favoriteIds.cend());

    int visible = 0;
    int hidden = 0;
    int customized = 0;
    QSet<QString> categories;

    for (DesktopAppEntry& item : m_allEntries) {
        item.isFavorite = favSet.contains(item.desktopId);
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

    rebuildFavoritesVariant();
    rebuildMenuLocations();

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("start-menu"), m_customizedCount);
    }

    applyFilters();
    Q_EMIT favoritesChanged();
    Q_EMIT countsChanged();
}

void StartMenuModule::rebuildFavoritesVariant() {
    QHash<QString, const DesktopAppEntry*> byId;
    byId.reserve(m_allEntries.size());
    for (const DesktopAppEntry& e : m_allEntries) {
        byId.insert(e.desktopId, &e);
    }

    QVariantList list;
    list.reserve(m_favoriteIds.size());
    int idx = 0;
    for (const QString& id : m_favoriteIds) {
        const DesktopAppEntry* entry = byId.value(id, nullptr);
        if (entry != nullptr) {
            list.append(QVariantMap{
                {QStringLiteral("index"), idx},
                {QStringLiteral("desktopId"), entry->desktopId},
                {QStringLiteral("name"), entry->name},
                {QStringLiteral("comment"), entry->comment},
                {QStringLiteral("iconName"),
                 entry->iconName.isEmpty() ? QStringLiteral("application-x-executable") : entry->iconName},
                {QStringLiteral("categories"), entry->categories},
                {QStringLiteral("primaryCategory"), entry->primaryCategory},
                {QStringLiteral("hidden"), entry->hidden},
                {QStringLiteral("hasOverride"), entry->hasOverride},
                {QStringLiteral("isUserOnly"), entry->isUserOnly},
                {QStringLiteral("isMissing"), false},
            });
        } else {
            // Keep uninstalled/flatpak-renamed favorite visible so user can unpin it
            QString fallbackName = id;
            fallbackName.chop(8); // strip ".desktop"
            list.append(QVariantMap{
                {QStringLiteral("index"), idx},
                {QStringLiteral("desktopId"), id},
                {QStringLiteral("name"), fallbackName},
                {QStringLiteral("comment"), i18n("Application not currently installed")},
                {QStringLiteral("iconName"), QStringLiteral("application-x-executable")},
                {QStringLiteral("categories"), QStringList{}},
                {QStringLiteral("primaryCategory"), i18n("Missing")},
                {QStringLiteral("hidden"), false},
                {QStringLiteral("hasOverride"), false},
                {QStringLiteral("isUserOnly"), false},
                {QStringLiteral("isMissing"), true},
            });
        }
        ++idx;
    }
    m_favoritesVariant = std::move(list);
}

void StartMenuModule::rebuildMenuLocations() {
    QHash<QString, int> visibleCountByCat;
    for (const DesktopAppEntry& e : m_allEntries) {
        if (!e.hidden) {
            visibleCountByCat[e.primaryCategory] += 1;
        }
    }

    QVariantList locs;
    QVariantList moveTargets;

    // 1. Custom categories first (matching Kickoff's top custom folder placement)
    for (const CustomMenuCategory& cat : m_customCategories) {
        int count = 0;
        for (const QString& id : cat.includedDesktopIds) {
            if (findEntry(id) != nullptr) {
                ++count;
            }
        }
        const QString stableName = cat.menuName.isEmpty() ? cat.name : cat.menuName;
        const QString catId = QStringLiteral("custom:") + stableName;
        locs.append(QVariantMap{
            {QStringLiteral("id"), catId},
            {QStringLiteral("label"), cat.name},
            {QStringLiteral("icon"), cat.iconName},
            {QStringLiteral("comment"), cat.comment},
            {QStringLiteral("count"), count},
            {QStringLiteral("isCustom"), true},
            {QStringLiteral("hasOverride"), false},
            {QStringLiteral("canEdit"), true},
        });
        moveTargets.append(QVariantMap{
            {QStringLiteral("id"), catId},
            {QStringLiteral("label"), i18n("%1 (Custom)", cat.name)},
            {QStringLiteral("icon"), cat.iconName},
            {QStringLiteral("isCustom"), true},
        });
    }

    // 2. Standard Kickoff categories in Kickoff's alphabetical order (Lost & Found last)
    QStringList stdCats = visibleCountByCat.keys();
    std::ranges::sort(stdCats, [](const QString& a, const QString& b) {
        const bool aLost = (a == QLatin1StringView("Lost & Found"));
        const bool bLost = (b == QLatin1StringView("Lost & Found"));
        if (aLost != bLost) {
            return !aLost;
        }
        return QString::compare(a, b, Qt::CaseInsensitive) < 0;
    });

    for (const QString& cat : stdCats) {
        const CategoryMetadataOverride meta = StartMenuLayoutIO::readBuiltInCategoryOverride(m_desktopDirsPath, cat);
        const bool editable = !StartMenuLayoutIO::directoryFileForBuiltInCategory(cat).isEmpty();
        locs.append(QVariantMap{
            {QStringLiteral("id"), cat},
            {QStringLiteral("label"), meta.displayName},
            {QStringLiteral("icon"), meta.iconName},
            {QStringLiteral("comment"), meta.comment},
            {QStringLiteral("count"), visibleCountByCat.value(cat)},
            {QStringLiteral("isCustom"), false},
            {QStringLiteral("hasOverride"), meta.hasUserOverride},
            {QStringLiteral("canEdit"), editable},
        });
    }

    for (const QString& token : DesktopEntryIO::standardXdgCategories()) {
        const QString label = DesktopEntryIO::friendlyCategoryName(token);
        const CategoryMetadataOverride meta = StartMenuLayoutIO::readBuiltInCategoryOverride(m_desktopDirsPath, label);
        moveTargets.append(QVariantMap{
            {QStringLiteral("id"), label},
            {QStringLiteral("label"), meta.displayName},
            {QStringLiteral("icon"), meta.iconName},
            {QStringLiteral("isCustom"), false},
        });
    }

    m_menuLocations = std::move(locs);
    m_moveCategoryTargets = std::move(moveTargets);
}

void StartMenuModule::applyFilters() {
    QStringList customIds;
    if (m_categoryFilter.startsWith(QLatin1StringView("custom:"))) {
        const QString customName = m_categoryFilter.mid(7);
        for (const CustomMenuCategory& cat : m_customCategories) {
            if (QString::compare(cat.menuName, customName, Qt::CaseInsensitive) == 0 ||
                QString::compare(cat.name, customName, Qt::CaseInsensitive) == 0) {
                customIds = cat.includedDesktopIds;
                break;
            }
        }
    }
    m_model.setFilteredEntries(m_allEntries, m_filterMode, m_categoryFilter, m_searchQuery, customIds);
}

void StartMenuModule::notifyActivityManagerFavorite(const QString& desktopId, bool link) const {
    if (!m_runSycoca) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.ActivityManager"), QStringLiteral("/ActivityManager/Resources/Linking"),
        QStringLiteral("org.kde.ActivityManager.ResourcesLinking"),
        link ? QStringLiteral("LinkResourceToActivity") : QStringLiteral("UnlinkResourceFromActivity"));
    const QString resourceUrl = QStringLiteral("applications:") + desktopId;
    msg << QStringLiteral("org.kde.plasma.favorites.applications") << resourceUrl << QStringLiteral(":global");
    bus.call(msg, QDBus::NoBlock);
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

bool StartMenuModule::toggleFavorite(const QString& desktopId) {
    if (m_favoriteIds.contains(desktopId)) {
        return removeFavorite(desktopId);
    }
    return addFavorite(desktopId);
}

bool StartMenuModule::addFavorite(const QString& desktopId) {
    const QString cleanId = desktopId.trimmed();
    if (cleanId.isEmpty() || m_favoriteIds.contains(cleanId)) {
        return false;
    }
    QStringList next = m_favoriteIds;
    next.append(cleanId);
    QString err;
    if (!StartMenuLayoutIO::writeFavoriteDesktopIds(m_statsRcPath, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    notifyActivityManagerFavorite(cleanId, true);
    const DesktopAppEntry* entry = findEntry(cleanId);
    const QString label = entry != nullptr ? entry->name : cleanId;
    Q_EMIT statusBannerRequested(i18n("Pinned \"%1\" to Start Menu Favorites.", label), false);
    refresh();
    return true;
}

bool StartMenuModule::removeFavorite(const QString& desktopId) {
    const QString cleanId = desktopId.trimmed();
    if (!m_favoriteIds.contains(cleanId)) {
        return false;
    }
    QStringList next = m_favoriteIds;
    next.removeAll(cleanId);
    QString err;
    if (!StartMenuLayoutIO::writeFavoriteDesktopIds(m_statsRcPath, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    notifyActivityManagerFavorite(cleanId, false);
    const DesktopAppEntry* entry = findEntry(cleanId);
    const QString label = entry != nullptr ? entry->name : cleanId;
    Q_EMIT statusBannerRequested(i18n("Removed \"%1\" from Start Menu Favorites.", label), false);
    refresh();
    return true;
}

bool StartMenuModule::moveFavorite(int fromIndex, int toIndex) {
    const int n = static_cast<int>(m_favoriteIds.size());
    if (fromIndex < 0 || fromIndex >= n || toIndex < 0 || toIndex >= n || fromIndex == toIndex) {
        return false;
    }
    QStringList next = m_favoriteIds;
    next.move(fromIndex, toIndex);
    QString err;
    if (!StartMenuLayoutIO::writeFavoriteDesktopIds(m_statsRcPath, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    m_favoriteIds = std::move(next);
    rebuildFavoritesVariant();
    Q_EMIT favoritesChanged();
    return true;
}

QVariantList StartMenuModule::searchInstallableApps(const QString& query, bool excludeFavorites) const {
    const QString q = query.trimmed();
    QVariantList out;
    for (const DesktopAppEntry& e : m_allEntries) {
        if (e.hidden) {
            continue;
        }
        if (excludeFavorites && e.isFavorite) {
            continue;
        }
        if (!q.isEmpty() && !e.name.contains(q, Qt::CaseInsensitive) && !e.comment.contains(q, Qt::CaseInsensitive) &&
            !e.desktopId.contains(q, Qt::CaseInsensitive) && !e.primaryCategory.contains(q, Qt::CaseInsensitive)) {
            continue;
        }
        out.append(QVariantMap{
            {QStringLiteral("desktopId"), e.desktopId},
            {QStringLiteral("name"), e.name},
            {QStringLiteral("comment"), e.comment},
            {QStringLiteral("iconName"),
             e.iconName.isEmpty() ? QStringLiteral("application-x-executable") : e.iconName},
            {QStringLiteral("primaryCategory"), e.primaryCategory},
            {QStringLiteral("isFavorite"), e.isFavorite},
        });
        if (out.size() >= 60) {
            break;
        }
    }
    return out;
}

bool StartMenuModule::createCustomCategory(const QString& name, const QString& iconName) {
    QString err;
    if (!StartMenuLayoutIO::createCustomCategory(m_menuFilePath, m_desktopDirsPath, name, iconName, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(i18n("Created custom Start Menu category \"%1\".", name.trimmed()), false);
    refresh();
    return true;
}

bool StartMenuModule::editCategory(const QString& categoryId, const QString& newName, const QString& newIcon,
                                   const QString& newComment) {
    QString err;
    if (!StartMenuLayoutIO::updateCategoryMetadata(m_menuFilePath, m_desktopDirsPath, categoryId, newName, newIcon,
                                                   newComment, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(i18n("Updated Start Menu category \"%1\".", newName.trimmed()), false);
    refresh();
    return true;
}

bool StartMenuModule::revertCategoryOverride(const QString& categoryId) {
    QString err;
    if (!StartMenuLayoutIO::revertBuiltInCategoryOverride(m_desktopDirsPath, categoryId, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(i18n("Reverted \"%1\" back to its Plasma default name and icon.", categoryId), false);
    refresh();
    return true;
}

bool StartMenuModule::deleteCustomCategory(const QString& name) {
    QString err;
    if (!StartMenuLayoutIO::deleteCustomCategory(m_menuFilePath, m_desktopDirsPath, name, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    if (m_categoryFilter == (QStringLiteral("custom:") + name.trimmed())) {
        m_categoryFilter = QStringLiteral("__all__");
        Q_EMIT filterChanged();
    }
    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(i18n("Deleted custom Start Menu category \"%1\".", name.trimmed()), false);
    refresh();
    return true;
}

bool StartMenuModule::moveAppToCategory(const QString& desktopId, const QString& categoryId) {
    const DesktopAppEntry* entry = findEntry(desktopId);
    if (entry == nullptr) {
        Q_EMIT statusBannerRequested(i18n("Application entry not found."), true);
        return false;
    }

    if (categoryId.startsWith(QLatin1StringView("custom:"))) {
        const QString customName = categoryId.mid(7);
        QString err;
        if (!StartMenuLayoutIO::setAppInCustomCategory(m_menuFilePath, m_desktopDirsPath, customName, desktopId, true,
                                                       &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
        triggerMenuCacheRebuild();
        Q_EMIT statusBannerRequested(i18n(R"(Added "%1" to "%2".)", entry->name, customName), false);
        refresh();
        return true;
    }

    const QString xdgToken = StartMenuLayoutIO::xdgTokenForCategoryLabel(categoryId);
    if (xdgToken.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Unsupported target category \"%1\".", categoryId), true);
        return false;
    }

    // Keep any secondary/non-main categories, replace main XDG category tokens with the chosen target
    const QStringList mainTokens = DesktopEntryIO::standardXdgCategories();
    QStringList nextCats;
    for (const QString& c : entry->categories) {
        if (!mainTokens.contains(c, Qt::CaseInsensitive) &&
            c.compare(QLatin1StringView("Audio"), Qt::CaseInsensitive) != 0 &&
            c.compare(QLatin1StringView("Video"), Qt::CaseInsensitive) != 0) {
            nextCats.append(c);
        }
    }
    nextCats.prepend(xdgToken);
    return saveEntryEdit(desktopId, entry->name, entry->comment, entry->iconName, nextCats, entry->hidden);
}

bool StartMenuModule::removeAppFromCustomCategory(const QString& desktopId, const QString& categoryName) {
    QString err;
    if (!StartMenuLayoutIO::setAppInCustomCategory(m_menuFilePath, m_desktopDirsPath, categoryName, desktopId, false,
                                                   &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    triggerMenuCacheRebuild();
    Q_EMIT statusBannerRequested(i18n("Removed app from \"%1\".", categoryName), false);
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

    if (parsed.overrides.isEmpty()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("No valid menu overrides found in this file.")}};
    }

    const int applied = applyOverrides(parsed.overrides);
    triggerMenuCacheRebuild();
    refresh();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("applied"), applied},
        {QStringLiteral("skipped"), static_cast<int>(parsed.overrides.size()) - applied},
    };
}

int StartMenuModule::applyOverrides(const QVector<StartMenuOverrideRecord>& overrides) {
    int applied = 0;
    for (const StartMenuOverrideRecord& rec : overrides) {
        const DesktopAppEntry* existing = findEntry(rec.desktopId);
        if (existing != nullptr && DesktopEntryIO::writeUserOverride(m_userAppsDir, *existing, rec.name, rec.comment,
                                                                     rec.iconName, rec.categories, rec.hidden)) {
            ++applied;
        }
    }
    return applied;
}

QJsonObject StartMenuModule::snapshot() const {
    QJsonArray custom;
    for (const CustomMenuCategory& cat : m_customCategories) {
        custom.append(QJsonObject{
            {QStringLiteral("menuName"), cat.menuName},
            {QStringLiteral("name"), cat.name},
            {QStringLiteral("iconName"), cat.iconName},
            {QStringLiteral("comment"), cat.comment},
            {QStringLiteral("apps"), QJsonArray::fromStringList(cat.includedDesktopIds)},
        });
    }
    QJsonArray renamed;
    for (const QString& label : StartMenuLayoutIO::builtInCategoryLabels()) {
        const CategoryMetadataOverride meta = StartMenuLayoutIO::readBuiltInCategoryOverride(m_desktopDirsPath, label);
        if (meta.hasUserOverride) {
            renamed.append(QJsonObject{
                {QStringLiteral("category"), label},
                {QStringLiteral("name"), meta.displayName},
                {QStringLiteral("iconName"), meta.iconName},
                {QStringLiteral("comment"), meta.comment},
            });
        }
    }

    QJsonObject out = QJsonDocument::fromJson(DesktopEntryIO::exportOverridesToJson(m_allEntries)).object();
    out.insert(QStringLiteral("favorites"), QJsonArray::fromStringList(m_favoriteIds));
    out.insert(QStringLiteral("customCategories"), custom);
    out.insert(QStringLiteral("renamedCategories"), renamed);
    return out;
}

QVariantMap StartMenuModule::restoreSnapshot(const QJsonObject& snapshot) {
    const StartMenuImportResult parsed = DesktopEntryIO::parseImportJson(QJsonDocument(snapshot).toJson());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }
    const auto text = [](const QJsonObject& obj, const QString& key) { return obj.value(key).toString().trimmed(); };
    // Applications that are missing here are kept: they show up in their place once they are installed.
    const auto appIds = [](const QJsonValue& list) {
        QStringList ids;
        for (const auto& val : list.toArray()) {
            const QString id = val.toString().trimmed();
            if (DesktopEntryIO::isSafeDesktopId(id) && !ids.contains(id)) {
                ids.append(id);
            }
        }
        return ids;
    };

    int skipped = static_cast<int>(parsed.overrides.size()) - applyOverrides(parsed.overrides);
    QStringList errors;
    QString err;

    for (const auto& val : snapshot.value(QStringLiteral("customCategories")).toArray()) {
        const QJsonObject obj = val.toObject();
        CustomMenuCategory cat;
        cat.menuName = text(obj, QStringLiteral("menuName"));
        cat.name = text(obj, QStringLiteral("name"));
        cat.iconName = text(obj, QStringLiteral("iconName"));
        cat.comment = text(obj, QStringLiteral("comment"));
        cat.includedDesktopIds = appIds(obj.value(QStringLiteral("apps")));
        if (!StartMenuLayoutIO::restoreCustomCategory(m_menuFilePath, m_desktopDirsPath, cat, &err)) {
            errors.append(err);
        }
    }
    for (const auto& val : snapshot.value(QStringLiteral("renamedCategories")).toArray()) {
        const QJsonObject obj = val.toObject();
        const QString category = text(obj, QStringLiteral("category"));
        if (!StartMenuLayoutIO::builtInCategoryLabels().contains(category)) {
            ++skipped;
            continue;
        }
        if (!StartMenuLayoutIO::updateCategoryMetadata(
                m_menuFilePath, m_desktopDirsPath, category, text(obj, QStringLiteral("name")),
                text(obj, QStringLiteral("iconName")), text(obj, QStringLiteral("comment")), &err)) {
            errors.append(err);
        }
    }

    // An empty list also means that Kickoff's favorites could not be read, so it never clears the ones here.
    const QStringList favorites = appIds(snapshot.value(QStringLiteral("favorites")));
    if (!favorites.isEmpty() && !restoreFavorites(favorites, &err)) {
        errors.append(err);
    }

    triggerMenuCacheRebuild();
    refresh();
    return {
        {QStringLiteral("ok"), errors.isEmpty()},
        {QStringLiteral("error"), errors.join(QStringLiteral("; "))},
        {QStringLiteral("skipped"), skipped},
    };
}

bool StartMenuModule::restoreFavorites(const QStringList& wanted, QString* errorOut) {
    if (wanted == m_favoriteIds) {
        return true;
    }
    if (!StartMenuLayoutIO::writeFavoriteDesktopIds(m_statsRcPath, wanted, errorOut)) {
        return false;
    }
    for (const QString& id : std::as_const(m_favoriteIds)) {
        if (!wanted.contains(id)) {
            notifyActivityManagerFavorite(id, false);
        }
    }
    for (const QString& id : wanted) {
        if (!m_favoriteIds.contains(id)) {
            notifyActivityManagerFavorite(id, true);
        }
    }
    return true;
}

} // namespace PlasmaQoL
