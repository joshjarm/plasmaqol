// SPDX-License-Identifier: GPL-3.0-or-later

#include "DesktopEntryItem.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"

namespace PlasmaQoL {

namespace {

QStringList parseSemicolonList(const QString& raw) {
    QStringList out;
    for (const QString& part : raw.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString trimmed = part.trimmed();
        if (!trimmed.isEmpty()) {
            out.append(trimmed);
        }
    }
    out.removeDuplicates();
    return out;
}

std::optional<DesktopAppEntry> readEntry(const QString& filePath) {
    const KConfig cfg(filePath, KConfig::SimpleConfig);
    const KConfigGroup grp = cfg.group(QStringLiteral("Desktop Entry"));
    const QString name = grp.readEntry(QStringLiteral("Name"), QString()).trimmed();
    if (name.isEmpty() || grp.readEntry(QStringLiteral("Type"), QString()) != QLatin1StringView("Application")) {
        return std::nullopt;
    }

    DesktopAppEntry item;
    item.name = name;
    item.comment = grp.readEntry(QStringLiteral("Comment"), QString()).trimmed();
    item.iconName = grp.readEntry(QStringLiteral("Icon"), QString()).trimmed();
    item.execLine = grp.readEntry(QStringLiteral("Exec"), QString()).trimmed();
    item.windowClass = grp.readEntry(QStringLiteral("StartupWMClass"), QString()).trimmed();
    item.categories = parseSemicolonList(grp.readEntry(QStringLiteral("Categories"), QString()));
    item.primaryCategory = DesktopEntryIO::primaryCategoryLabel(item.categories);
    item.hidden = grp.readEntry(QStringLiteral("NoDisplay"), false) || grp.readEntry(QStringLiteral("Hidden"), false);
    return item;
}

} // namespace

bool DesktopEntryIO::isSafeDesktopId(const QString& id) {
    return id.endsWith(QLatin1StringView(".desktop")) && !id.contains(QLatin1Char('/')) &&
           !id.contains(QLatin1Char('\\')) && !id.contains(QLatin1StringView(".."));
}

QStringList DesktopEntryIO::systemAppDirs(const QString& userAppsDir) {
    // The folders that KDE searches come first, in the same order. The rest is for a session without XDG_DATA_DIRS.
    QStringList candidates = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    candidates.append({
        QDir::home().filePath(QStringLiteral(".local/share/flatpak/exports/share")),
        QStringLiteral("/var/lib/flatpak/exports/share"),
        QStringLiteral("/usr/local/share"),
        QStringLiteral("/usr/share"),
    });
    QStringList dirs;
    const QString cleanUser = QDir::cleanPath(userAppsDir);
    for (const QString& c : std::as_const(candidates)) {
        const QString clean = QDir::cleanPath(c + QStringLiteral("/applications"));
        if (clean != cleanUser && !dirs.contains(clean)) {
            dirs.append(clean);
        }
    }
    return dirs;
}

QStringList DesktopEntryIO::standardXdgCategories() {
    return {
        QStringLiteral("AudioVideo"), QStringLiteral("Development"), QStringLiteral("Education"),
        QStringLiteral("Game"),       QStringLiteral("Graphics"),    QStringLiteral("Network"),
        QStringLiteral("Office"),     QStringLiteral("Science"),     QStringLiteral("Settings"),
        QStringLiteral("System"),     QStringLiteral("Utility"),
    };
}

QString DesktopEntryIO::friendlyCategoryName(const QString& xdgToken) {
    if (xdgToken == QLatin1StringView("AudioVideo") || xdgToken == QLatin1StringView("Audio") ||
        xdgToken == QLatin1StringView("Video")) {
        return i18n("Multimedia");
    }
    if (xdgToken == QLatin1StringView("Development")) {
        return i18n("Development");
    }
    if (xdgToken == QLatin1StringView("Education")) {
        return i18n("Education");
    }
    if (xdgToken == QLatin1StringView("Game")) {
        return i18n("Games");
    }
    if (xdgToken == QLatin1StringView("Graphics")) {
        return i18n("Graphics");
    }
    if (xdgToken == QLatin1StringView("Network")) {
        return i18n("Internet");
    }
    if (xdgToken == QLatin1StringView("Office")) {
        return i18n("Office");
    }
    if (xdgToken == QLatin1StringView("Science")) {
        return i18n("Science & Math");
    }
    if (xdgToken == QLatin1StringView("Settings")) {
        return i18n("Settings");
    }
    if (xdgToken == QLatin1StringView("System")) {
        return i18n("System");
    }
    if (xdgToken == QLatin1StringView("Utility")) {
        return i18n("Utilities");
    }
    return i18n("Other");
}

QString DesktopEntryIO::primaryCategoryLabel(const QStringList& categories) {
    if (categories.contains(QLatin1StringView("X-Waydroid-App"), Qt::CaseInsensitive) ||
        categories.contains(QLatin1StringView("Waydroid"), Qt::CaseInsensitive)) {
        return QStringLiteral("Waydroid");
    }
    // Check main XDG categories in priority order
    static const QStringList kPriority = {
        QStringLiteral("Game"),    QStringLiteral("Development"), QStringLiteral("Graphics"),
        QStringLiteral("Office"),  QStringLiteral("Network"),     QStringLiteral("AudioVideo"),
        QStringLiteral("Science"), QStringLiteral("Education"),   QStringLiteral("Settings"),
        QStringLiteral("System"),  QStringLiteral("Utility"),
    };
    for (const QString& key : kPriority) {
        if (categories.contains(key, Qt::CaseInsensitive)) {
            return friendlyCategoryName(key);
        }
    }
    return i18n("Lost & Found");
}

std::optional<DesktopAppEntry> DesktopEntryIO::parseDesktopFile(const QString& filePath, const QString& desktopId,
                                                                const QString& sourceKind) {
    if (!isSafeDesktopId(desktopId)) {
        return std::nullopt;
    }
    // Flatpak and Fedora Atomic give every file the same time stamp, but each update has a folder of its own.
    const QFileInfo info(filePath);
    const QString realPath = info.canonicalFilePath();
    if (realPath.isEmpty()) {
        return std::nullopt;
    }

    // Several pages list the installed applications, so read each file only once.
    struct ReadFile {
        qint64 changed = 0;
        qint64 size = 0;
        std::optional<DesktopAppEntry> entry;
    };
    static QHash<QString, ReadFile> known;
    const qint64 changed = info.lastModified().toMSecsSinceEpoch();
    auto it = known.find(realPath);
    if (it == known.end() || it->changed != changed || it->size != info.size()) {
        it = known.insert(realPath, ReadFile{.changed = changed, .size = info.size(), .entry = readEntry(filePath)});
    }

    std::optional<DesktopAppEntry> item = it->entry;
    if (item.has_value()) {
        item->desktopId = desktopId;
        item->sourceKind = sourceKind;
        item->effectivePath = filePath;
    }
    return item;
}

QVector<DesktopAppEntry> DesktopEntryIO::scanDirectories(const QString& userAppsDir,
                                                         const QStringList& systemAppsDirs) {
    QHash<QString, DesktopAppEntry> byId;

    // 1. Scan lower-precedence system / Flatpak directories first (highest precedence wins on collision)
    for (const QString& dirPath : systemAppsDirs) {
        const QDir dir(dirPath);
        if (!dir.exists()) {
            continue;
        }
        const QString sourceKind =
            dirPath.contains(QLatin1StringView("flatpak"), Qt::CaseInsensitive) ? i18n("Flatpak") : i18n("System");
        const QStringList files =
            dir.entryList({QStringLiteral("*.desktop")}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QString& fileName : files) {
            if (byId.contains(fileName)) {
                continue;
            }
            if (auto parsed = parseDesktopFile(dir.filePath(fileName), fileName, sourceKind)) {
                parsed->systemBasePath = parsed->effectivePath;
                byId.insert(fileName, *parsed);
            }
        }
    }

    // 2. Scan user applications directory (overrides existing entries OR adds user-only entries)
    const QDir userDir(userAppsDir);
    if (userDir.exists()) {
        const QStringList files =
            userDir.entryList({QStringLiteral("*.desktop")}, QDir::Files | QDir::Readable, QDir::Name);
        for (const QString& fileName : files) {
            auto parsed = parseDesktopFile(userDir.filePath(fileName), fileName, i18n("User"));
            if (!parsed.has_value()) {
                continue;
            }
            if (byId.contains(fileName)) {
                const DesktopAppEntry& base = byId.value(fileName);
                parsed->hasOverride = true;
                parsed->isUserOnly = false;
                parsed->sourceKind = base.sourceKind;
                parsed->systemBasePath = base.systemBasePath;
                byId.insert(fileName, *parsed);
            } else {
                parsed->hasOverride = false;
                parsed->isUserOnly = true;
                parsed->sourceKind = i18n("User");
                byId.insert(fileName, *parsed);
            }
        }
    }

    QVector<DesktopAppEntry> out;
    out.reserve(byId.size());
    for (auto it = byId.cbegin(); it != byId.cend(); ++it) {
        out.push_back(it.value());
    }
    std::ranges::sort(out, [](const DesktopAppEntry& a, const DesktopAppEntry& b) {
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return out;
}

bool DesktopEntryIO::writeUserOverride(const QString& userAppsDir, const DesktopAppEntry& baseEntry,
                                       const QString& newName, const QString& newComment, const QString& newIcon,
                                       const QStringList& newCategories, bool hidden, QString* errorOut) {
    if (!isSafeDesktopId(baseEntry.desktopId)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid desktop entry identifier.");
        }
        return false;
    }
    if (newName.trimmed().isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Application name cannot be empty.");
        }
        return false;
    }

    QDir dir(userAppsDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create user applications directory: %1", userAppsDir);
        }
        return false;
    }

    const QString destPath = dir.filePath(baseEntry.desktopId);
    if (!QFileInfo::exists(destPath)) {
        const QString copySrc =
            !baseEntry.systemBasePath.isEmpty() ? baseEntry.systemBasePath : baseEntry.effectivePath;
        if (!copySrc.isEmpty() && QFileInfo::exists(copySrc)) {
            if (!QFile::copy(copySrc, destPath)) {
                if (errorOut != nullptr) {
                    *errorOut = i18n("Could not create local override for %1.", baseEntry.desktopId);
                }
                return false;
            }
            // Copied ostree/Flatpak .desktop files can preserve 0444 read-only mode; ensure writable.
            QFile::setPermissions(destPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup |
                                                QFileDevice::ReadOther);
        }
    }

    KConfig cfg(destPath, KConfig::SimpleConfig);
    KConfigGroup grp = cfg.group(QStringLiteral("Desktop Entry"));

    // Remove localized Name[xx]/Comment[xx] keys copied from system defaults so user edits take effect on all locales.
    const QStringList existingKeys = grp.keyList();
    for (const QString& key : existingKeys) {
        if (key.startsWith(QLatin1StringView("Name[")) || key.startsWith(QLatin1StringView("Comment["))) {
            grp.deleteEntry(key);
        }
    }

    grp.writeEntry(QStringLiteral("Type"), QStringLiteral("Application"));
    grp.writeEntry(QStringLiteral("Name"), newName.trimmed());
    if (newComment.trimmed().isEmpty()) {
        grp.deleteEntry(QStringLiteral("Comment"));
    } else {
        grp.writeEntry(QStringLiteral("Comment"), newComment.trimmed());
    }
    if (newIcon.trimmed().isEmpty()) {
        grp.deleteEntry(QStringLiteral("Icon"));
    } else {
        grp.writeEntry(QStringLiteral("Icon"), newIcon.trimmed());
    }
    QStringList cleanCats;
    for (const QString& c : newCategories) {
        const QString trimmed = c.trimmed();
        if (!trimmed.isEmpty()) {
            cleanCats.append(trimmed);
        }
    }
    cleanCats.removeDuplicates();
    if (cleanCats.isEmpty()) {
        grp.deleteEntry(QStringLiteral("Categories"));
    } else {
        const QString catsStr = cleanCats.join(QLatin1Char(';')) + QLatin1Char(';');
        grp.writeEntry(QStringLiteral("Categories"), catsStr);
    }
    grp.writeEntry(QStringLiteral("NoDisplay"), hidden);
    grp.deleteEntry(QStringLiteral("Hidden"));
    return saveSettings(cfg, errorOut);
}

bool DesktopEntryIO::revertUserOverride(const QString& userAppsDir, const DesktopAppEntry& baseEntry,
                                        QString* errorOut) {
    if (!isSafeDesktopId(baseEntry.desktopId)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Invalid desktop entry identifier.");
        }
        return false;
    }
    if (!baseEntry.hasOverride || baseEntry.isUserOnly || baseEntry.systemBasePath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("This entry is user-only and has no underlying system default to revert to.");
        }
        return false;
    }

    const QString destPath = QDir(userAppsDir).filePath(baseEntry.desktopId);
    if (QFileInfo::exists(destPath) && !QFile::remove(destPath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not remove override file %1.", destPath);
        }
        return false;
    }
    return true;
}

QByteArray DesktopEntryIO::exportOverridesToJson(const QVector<DesktopAppEntry>& entries) {
    QJsonArray arr;
    for (const DesktopAppEntry& e : entries) {
        if (!e.hasOverride) {
            continue;
        }
        QJsonArray cats;
        for (const QString& c : e.categories) {
            cats.append(c);
        }
        arr.append(QJsonObject{
            {QStringLiteral("desktopId"), e.desktopId},
            {QStringLiteral("name"), e.name},
            {QStringLiteral("comment"), e.comment},
            {QStringLiteral("iconName"), e.iconName},
            {QStringLiteral("categories"), cats},
            {QStringLiteral("hidden"), e.hidden},
        });
    }

    const QJsonObject root{
        {QStringLiteral("format"), QString::fromLatin1(kFormatId)},
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("exportedAtUtc"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {QStringLiteral("overrides"), arr},
    };
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

StartMenuImportResult DesktopEntryIO::parseImportJson(const QByteArray& jsonBytes) {
    StartMenuImportResult res;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        res.errorMessage = i18n("Could not parse Start Menu JSON: %1", err.errorString());
        return res;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("format")).toString() != QLatin1StringView(kFormatId)) {
        res.errorMessage = i18n("This file is not a PlasmaQoL Start Menu export.");
        return res;
    }
    if (root.value(QStringLiteral("schemaVersion")).toInt(0) != kSchemaVersion) {
        res.errorMessage = i18n("Unsupported Start Menu export schema version.");
        return res;
    }

    for (const auto& val : root.value(QStringLiteral("overrides")).toArray()) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        const QString id = obj.value(QStringLiteral("desktopId")).toString().trimmed();
        const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (!isSafeDesktopId(id) || name.isEmpty()) {
            continue;
        }
        QStringList cats;
        for (const auto& cv : obj.value(QStringLiteral("categories")).toArray()) {
            const QString c = cv.toString().trimmed();
            if (!c.isEmpty()) {
                cats.append(c);
            }
        }
        res.overrides.push_back(StartMenuOverrideRecord{
            .desktopId = id,
            .name = name,
            .comment = obj.value(QStringLiteral("comment")).toString().trimmed(),
            .iconName = obj.value(QStringLiteral("iconName")).toString().trimmed(),
            .categories = std::move(cats),
            .hidden = obj.value(QStringLiteral("hidden")).toBool(false),
        });
    }

    res.ok = true;
    return res;
}

} // namespace PlasmaQoL
