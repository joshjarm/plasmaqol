// SPDX-License-Identifier: GPL-3.0-or-later

#include "StartMenuLayoutIO.h"

#include <algorithm>

#include <QCryptographicHash>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QXmlStreamReader>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

constexpr QLatin1StringView kAppsPrefix("applications:");

bool isStandardMenuName(const QString& name) {
    static const QSet<QString> kBuiltIns = {
        QStringLiteral(".hidden"),
        QStringLiteral("Applications"),
        QStringLiteral("Development"),
        QStringLiteral("Education"),
        QStringLiteral("Games"),
        QStringLiteral("Graphics"),
        QStringLiteral("Help"),
        QStringLiteral("Internet"),
        QStringLiteral("Lost & Found"),
        QStringLiteral("More"),
        QStringLiteral("Multimedia"),
        QStringLiteral("Office"),
        QStringLiteral("Science"),
        QStringLiteral("Science & Math"),
        QStringLiteral("Settings"),
        QStringLiteral("System"),
        QStringLiteral("Translation"),
        QStringLiteral("Utilities"),
        QStringLiteral("Web Development"),
        QStringLiteral("webapps-webapps"),
    };
    return kBuiltIns.contains(name);
}

QString sanitizeSlug(const QString& raw) {
    QString slug = raw.trimmed();
    static const QRegularExpression kBad(QStringLiteral("[^A-Za-z0-9_-]+"));
    slug.replace(kBad, QStringLiteral("-"));
    slug.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (slug.isEmpty()) {
        slug = QStringLiteral("custom-category");
    }
    return slug;
}

/// Different names can share a slug ("Work" and "Work!", or any two non-Latin names).
QString uniqueDirectoryFile(const QString& name, const QString& desktopDirsPath,
                            const QVector<CustomMenuCategory>& existing) {
    const QString slug = sanitizeSlug(name);
    QString candidate = slug + QStringLiteral(".directory");
    const bool taken =
        (!desktopDirsPath.isEmpty() && QFileInfo::exists(QDir(desktopDirsPath).filePath(candidate))) ||
        std::ranges::any_of(existing, [&](const CustomMenuCategory& cat) { return cat.directoryFile == candidate; });
    if (taken) {
        const QByteArray hash = QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex().left(8);
        candidate = slug + QLatin1Char('-') + QString::fromLatin1(hash) + QStringLiteral(".directory");
    }
    return candidate;
}

QString normalizeDesktopToken(const QString& token) {
    QString t = token.trimmed();
    if (t.startsWith(kAppsPrefix)) {
        t = t.mid(kAppsPrefix.size());
    }
    // Strip optional desktop action suffixes like "org.kde.spectacle.desktop?action=RecordScreen"
    const qsizetype qIdx = t.indexOf(QLatin1Char('?'));
    if (qIdx >= 0) {
        return {};
    }
    if (!t.endsWith(QLatin1StringView(".desktop")) || t.contains(QLatin1Char('/'))) {
        return {};
    }
    return t;
}

struct ParsedMenuNode {
    QString path;
    QString name;
    QString directoryFile;
    QStringList includes;
    QStringList excludes;
    bool deleted = false;
    bool notDeleted = false;
};

struct MoveOp {
    QString oldPath;
    QString newPath;
};

void parseMenuElement(QXmlStreamReader& xml, const QString& parentPath, QVector<ParsedMenuNode>& nodes,
                      QVector<MoveOp>& moves) {
    ParsedMenuNode node;
    QVector<ParsedMenuNode> childNodes;
    QString currentSection;

    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::EndElement && xml.name() == QLatin1StringView("Menu")) {
            break;
        }
        if (token != QXmlStreamReader::StartElement) {
            continue;
        }
        const QStringView tag = xml.name();
        if (tag == QLatin1StringView("Name")) {
            node.name = xml.readElementText().trimmed();
        } else if (tag == QLatin1StringView("Directory")) {
            node.directoryFile = xml.readElementText().trimmed();
        } else if (tag == QLatin1StringView("Deleted")) {
            node.deleted = true;
            xml.skipCurrentElement();
        } else if (tag == QLatin1StringView("NotDeleted")) {
            node.notDeleted = true;
            xml.skipCurrentElement();
        } else if (tag == QLatin1StringView("Include")) {
            while (!xml.atEnd()) {
                const auto sub = xml.readNext();
                if (sub == QXmlStreamReader::EndElement && xml.name() == QLatin1StringView("Include")) {
                    break;
                }
                if (sub == QXmlStreamReader::StartElement && xml.name() == QLatin1StringView("Filename")) {
                    const QString fn = xml.readElementText().trimmed();
                    if (!fn.isEmpty() && !node.includes.contains(fn)) {
                        node.includes.append(fn);
                    }
                }
            }
        } else if (tag == QLatin1StringView("Exclude")) {
            while (!xml.atEnd()) {
                const auto sub = xml.readNext();
                if (sub == QXmlStreamReader::EndElement && xml.name() == QLatin1StringView("Exclude")) {
                    break;
                }
                if (sub == QXmlStreamReader::StartElement && xml.name() == QLatin1StringView("Filename")) {
                    const QString fn = xml.readElementText().trimmed();
                    if (!fn.isEmpty() && !node.excludes.contains(fn)) {
                        node.excludes.append(fn);
                    }
                }
            }
        } else if (tag == QLatin1StringView("Move")) {
            MoveOp mv;
            while (!xml.atEnd()) {
                const auto sub = xml.readNext();
                if (sub == QXmlStreamReader::EndElement && xml.name() == QLatin1StringView("Move")) {
                    break;
                }
                if (sub == QXmlStreamReader::StartElement && xml.name() == QLatin1StringView("Old")) {
                    mv.oldPath = xml.readElementText().trimmed();
                } else if (sub == QXmlStreamReader::StartElement && xml.name() == QLatin1StringView("New")) {
                    mv.newPath = xml.readElementText().trimmed();
                }
            }
            if (!mv.oldPath.isEmpty() && !mv.newPath.isEmpty()) {
                moves.push_back(std::move(mv));
            }
        } else if (tag == QLatin1StringView("Menu")) {
            QString childParent = parentPath;
            if (parentPath.isEmpty()) {
                childParent = node.name;
            } else if (!node.name.isEmpty()) {
                childParent = parentPath + QLatin1Char('/') + node.name;
            }
            parseMenuElement(xml, childParent, childNodes, moves);
        } else {
            xml.skipCurrentElement();
        }
    }

    if (!node.name.isEmpty()) {
        node.path = parentPath.isEmpty() ? node.name : (parentPath + QLatin1Char('/') + node.name);
        nodes.push_back(std::move(node));
    }
    for (ParsedMenuNode& c : childNodes) {
        nodes.push_back(std::move(c));
    }
}

void readDirectoryMetadata(const QString& desktopDirsPath, const QString& directoryFile, QString& displayName,
                           QString& iconName, QString& comment) {
    if (directoryFile.isEmpty() || desktopDirsPath.isEmpty()) {
        return;
    }
    const QString fullPath = QDir(desktopDirsPath).filePath(directoryFile);
    if (!QFileInfo::exists(fullPath)) {
        return;
    }
    const KConfig cfg(fullPath, KConfig::SimpleConfig);
    const KConfigGroup grp = cfg.group(QStringLiteral("Desktop Entry"));
    const QString name = grp.readEntry(QStringLiteral("Name"), QString()).trimmed();
    const QString icon = grp.readEntry(QStringLiteral("Icon"), QString()).trimmed();
    const QString desc = grp.readEntry(QStringLiteral("Comment"), QString()).trimmed();
    if (!name.isEmpty()) {
        displayName = name;
    }
    if (!icon.isEmpty()) {
        iconName = icon;
    }
    if (!desc.isEmpty()) {
        comment = desc;
    }
}

QList<QDomElement> childElements(const QDomElement& parent, const QString& tag) {
    QList<QDomElement> out;
    for (QDomElement e = parent.firstChildElement(tag); !e.isNull(); e = e.nextSiblingElement(tag)) {
        out.append(e);
    }
    return out;
}

void appendTextElement(QDomDocument& doc, QDomElement& parent, const QString& tag, const QString& text) {
    QDomElement e = doc.createElement(tag);
    e.appendChild(doc.createTextNode(text));
    parent.appendChild(e);
}

/// Remove the <Filename> rules of every <Include>/<Exclude> in `menu` that `matches` accepts, keeping other rules.
template <typename Predicate> void removeFilenames(QDomElement& menu, const QString& ruleTag, Predicate matches) {
    for (QDomElement& rule : childElements(menu, ruleTag)) {
        for (const QDomElement& file : childElements(rule, QStringLiteral("Filename"))) {
            if (matches(file.text().trimmed())) {
                rule.removeChild(file);
            }
        }
        if (rule.firstChildElement().isNull()) {
            menu.removeChild(rule);
        }
    }
}

/// Make `menu`, one of possibly several same-named <Menu> elements that the menu system merges, describe `cat`.
void writeCategory(QDomDocument& doc, QDomElement& menu, const CustomMenuCategory& cat) {
    if (!cat.directoryFile.isEmpty()) {
        appendTextElement(doc, menu, QStringLiteral("Directory"), cat.directoryFile);
    }
    QDomElement include = doc.createElement(QStringLiteral("Include"));
    for (const QString& id : cat.includedDesktopIds) {
        appendTextElement(doc, include, QStringLiteral("Filename"), id);
    }
    menu.appendChild(include);
}

/// Replace, append or remove one top-level category, leaving every other KDE menu edit (<Move>, <Layout>, submenus…)
/// in the file untouched.
bool upsertCategoryInMenuXml(const QString& menuFilePath, const CustomMenuCategory& cat, bool removeCategory,
                             QString* errorOut) {
    const auto fail = [errorOut](const QString& message) {
        if (errorOut != nullptr) {
            *errorOut = message;
        }
        return false;
    };

    QByteArray content;
    if (QFileInfo::exists(menuFilePath)) {
        QFile f(menuFilePath);
        if (!f.open(QIODevice::ReadOnly)) {
            return fail(i18n("Could not read menu layout %1: %2", menuFilePath, f.errorString()));
        }
        content = f.readAll();
    }
    if (content.trimmed().isEmpty()) {
        content = QByteArrayLiteral("<!DOCTYPE Menu PUBLIC '-//freedesktop//DTD Menu 1.0//EN' "
                                    "'http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd'>\n<Menu/>");
    }

    QDomDocument doc;
    if (const auto parsed = doc.setContent(content); !parsed) {
        return fail(
            i18n("The menu layout %1 is damaged and was left unchanged: %2", menuFilePath, parsed.errorMessage));
    }
    QDomElement root = doc.documentElement();
    if (root.tagName() != QLatin1StringView("Menu")) {
        return fail(i18n("The menu layout %1 is not a menu file and was left unchanged.", menuFilePath));
    }

    const QString xmlName = cat.menuName.isEmpty() ? cat.name : cat.menuName;
    QList<QDomElement> matches = childElements(root, QStringLiteral("Menu"));
    matches.removeIf([&xmlName](const QDomElement& menu) {
        return menu.firstChildElement(QStringLiteral("Name")).text().trimmed() != xmlName;
    });

    if (removeCategory) {
        for (const QDomElement& menu : std::as_const(matches)) {
            root.removeChild(menu);
        }
        const bool movedHere =
            std::ranges::any_of(childElements(root, QStringLiteral("Move")), [&xmlName](const QDomElement& move) {
                return std::ranges::any_of(
                    childElements(move, QStringLiteral("New")),
                    [&xmlName](const QDomElement& to) { return to.text().trimmed() == xmlName; });
            });
        if (movedHere) {
            // Its contents live elsewhere and are moved in by name, so only an explicit marker hides it.
            QDomElement hidden = doc.createElement(QStringLiteral("Menu"));
            appendTextElement(doc, hidden, QStringLiteral("Name"), xmlName);
            hidden.appendChild(doc.createElement(QStringLiteral("Deleted")));
            root.appendChild(hidden);
        }
    } else {
        for (QDomElement& menu : matches) {
            for (const QString& tag : {QStringLiteral("Directory"), QStringLiteral("Deleted")}) {
                for (const QDomElement& old : childElements(menu, tag)) {
                    menu.removeChild(old);
                }
            }
            removeFilenames(menu, QStringLiteral("Include"), [](const QString&) { return true; });
            removeFilenames(menu, QStringLiteral("Exclude"),
                            [&cat](const QString& id) { return cat.includedDesktopIds.contains(id); });
        }
        if (matches.isEmpty()) {
            QDomElement menu = doc.createElement(QStringLiteral("Menu"));
            appendTextElement(doc, menu, QStringLiteral("Name"), xmlName);
            root.appendChild(menu);
            matches.append(menu);
        }
        writeCategory(doc, matches.last(), cat);
    }

    // Keep the top-level <Layout>, if there is one, aware of the category.
    for (QDomElement& layout : childElements(root, QStringLiteral("Layout"))) {
        bool listed = false;
        for (const QDomElement& entry : childElements(layout, QStringLiteral("Menuname"))) {
            if (entry.text().trimmed() != xmlName) {
                continue;
            }
            listed = true;
            if (removeCategory) {
                layout.removeChild(entry);
            }
        }
        if (!removeCategory && !listed) {
            appendTextElement(doc, layout, QStringLiteral("Menuname"), xmlName);
        }
    }

    const QFileInfo fi(menuFilePath);
    if (!QDir().mkpath(fi.absolutePath())) {
        return fail(i18n("Could not create menu config directory %1.", fi.absolutePath()));
    }
    QSaveFile out(menuFilePath);
    const QByteArray bytes = doc.toByteArray(1);
    if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() || !out.commit()) {
        return fail(i18n("Could not write menu layout %1: %2", menuFilePath, out.errorString()));
    }
    return true;
}

} // namespace

QString StartMenuLayoutIO::defaultStatsRcPath() {
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return QDir(cfg).filePath(QStringLiteral("kactivitymanagerd-statsrc"));
}

QString StartMenuLayoutIO::defaultMenuFilePath() {
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    return QDir(cfg).filePath(QStringLiteral("menus/applications-kmenuedit.menu"));
}

QString StartMenuLayoutIO::defaultDesktopDirectoriesDir() {
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return QDir(data).filePath(QStringLiteral("desktop-directories"));
}

QStringList StartMenuLayoutIO::readFavoriteDesktopIds(const QString& statsRcPath) {
    if (statsRcPath.isEmpty() || !QFileInfo::exists(statsRcPath)) {
        return {};
    }

    const KConfig cfg(statsRcPath, KConfig::SimpleConfig);
    const QStringList groups = cfg.groupList();

    QStringList bestList;
    int bestScore = -1;

    for (const QString& grpName : groups) {
        if (!grpName.startsWith(QLatin1StringView("Favorites-org.kde.plasma."))) {
            continue;
        }
        const KConfigGroup grp = cfg.group(grpName);
        const QStringList raw = grp.readEntry(QStringLiteral("ordering"), QStringList());
        QStringList parsed;
        for (const QString& token : raw) {
            const QString id = normalizeDesktopToken(token);
            if (!id.isEmpty() && !parsed.contains(id)) {
                parsed.append(id);
            }
        }
        if (parsed.isEmpty()) {
            continue;
        }
        int score = static_cast<int>(parsed.size()) * 10;
        if (grpName.contains(QLatin1StringView("kickoff"), Qt::CaseInsensitive)) {
            score += 50;
        }
        if (grpName.endsWith(QLatin1StringView("-global"))) {
            score += 5;
        }
        if (score > bestScore) {
            bestScore = score;
            bestList = std::move(parsed);
        }
    }

    return bestList;
}

bool StartMenuLayoutIO::writeFavoriteDesktopIds(const QString& statsRcPath, const QStringList& orderedDesktopIds,
                                                QString* errorOut) {
    if (statsRcPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No Kickoff favorites config path configured.");
        }
        return false;
    }

    const QFileInfo fi(statsRcPath);
    if (!QDir().mkpath(fi.absolutePath())) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create config directory %1.", fi.absolutePath());
        }
        return false;
    }

    KConfig cfg(statsRcPath, KConfig::SimpleConfig);
    QStringList targetGroups;
    for (const QString& grpName : cfg.groupList()) {
        if (grpName.startsWith(QLatin1StringView("Favorites-org.kde.plasma."))) {
            targetGroups.append(grpName);
        }
    }
    if (targetGroups.isEmpty()) {
        targetGroups.append(QStringLiteral("Favorites-org.kde.plasma.kickoff.favorites.instance-1-global"));
    }

    QStringList wanted;
    for (const QString& id : orderedDesktopIds) {
        const QString clean = id.trimmed();
        if (!clean.isEmpty() && !wanted.contains(clean)) {
            wanted.append(clean);
        }
    }
    const QStringList shown = readFavoriteDesktopIds(statsRcPath);

    // Every launcher keeps its own list. Apply the same change to each one instead of making them all identical.
    for (const QString& grpName : targetGroups) {
        KConfigGroup grp = cfg.group(grpName);
        const QStringList tokens = grp.readEntry(QStringLiteral("ordering"), QStringList());
        QStringList current;
        for (const QString& token : tokens) {
            const QString id = normalizeDesktopToken(token);
            if (!id.isEmpty() && !current.contains(id)) {
                current.append(id);
            }
        }

        QStringList next = wanted;
        if (current != shown) {
            next = current;
            next.removeIf([&](const QString& id) { return shown.contains(id) && !wanted.contains(id); });
            for (const QString& id : wanted) {
                if (!shown.contains(id) && !next.contains(id)) {
                    next.append(id);
                }
            }
        }

        // Places, contacts and app actions such as "...desktop?action=RecordScreen" stay where they are.
        QStringList merged;
        for (const QString& token : tokens) {
            if (normalizeDesktopToken(token).isEmpty()) {
                merged.append(token);
            } else if (!next.isEmpty()) {
                merged.append(QString(kAppsPrefix) + next.takeFirst());
            }
        }
        for (const QString& id : std::as_const(next)) {
            merged.append(QString(kAppsPrefix) + id);
        }
        grp.writeEntry(QStringLiteral("ordering"), merged);
    }

    cfg.sync();
    return cfg.accessMode() != KConfigBase::NoAccess;
}

QVector<CustomMenuCategory> StartMenuLayoutIO::readCustomCategories(const QString& menuFilePath,
                                                                    const QString& desktopDirsPath) {
    QHash<QString, CustomMenuCategory> byPath;

    if (!menuFilePath.isEmpty() && QFileInfo::exists(menuFilePath)) {
        QFile f(menuFilePath);
        if (f.open(QIODevice::ReadOnly)) {
            QXmlStreamReader xml(&f);
            QVector<ParsedMenuNode> nodes;
            QVector<MoveOp> moves;
            while (!xml.atEnd()) {
                if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1StringView("Menu")) {
                    parseMenuElement(xml, QString(), nodes, moves);
                    break;
                }
            }

            // Merge parsed nodes by path
            for (const ParsedMenuNode& n : nodes) {
                CustomMenuCategory& cat = byPath[n.path];
                if (cat.name.isEmpty()) {
                    cat.name = n.name;
                }
                if (!n.directoryFile.isEmpty()) {
                    cat.directoryFile = n.directoryFile;
                }
                for (const QString& inc : n.includes) {
                    if (!cat.includedDesktopIds.contains(inc)) {
                        cat.includedDesktopIds.append(inc);
                    }
                }
                for (const QString& exc : n.excludes) {
                    if (!cat.excludedDesktopIds.contains(exc)) {
                        cat.excludedDesktopIds.append(exc);
                    }
                }
                if (n.deleted) {
                    cat.deleted = true;
                }
                if (n.notDeleted) {
                    cat.deleted = false;
                }
            }

            // Apply <Move><Old>...</Old><New>...</New></Move> promotions (e.g. Development/Custom -> Custom)
            for (const MoveOp& mv : moves) {
                if (!byPath.contains(mv.oldPath)) {
                    continue;
                }
                const CustomMenuCategory moved = byPath.take(mv.oldPath);
                CustomMenuCategory& target = byPath[mv.newPath];
                if (target.name.isEmpty()) {
                    target.name = mv.newPath.section(QLatin1Char('/'), -1);
                }
                if (target.directoryFile.isEmpty()) {
                    target.directoryFile = moved.directoryFile;
                }
                for (const QString& inc : moved.includedDesktopIds) {
                    if (!target.includedDesktopIds.contains(inc)) {
                        target.includedDesktopIds.append(inc);
                    }
                }
                if (moved.deleted && !target.deleted) {
                    target.deleted = false;
                }
            }
        }
    }

    QVector<CustomMenuCategory> result;
    for (auto it = byPath.begin(); it != byPath.end(); ++it) {
        CustomMenuCategory& cat = it.value();
        if (cat.deleted || cat.name.isEmpty() || isStandardMenuName(cat.name) || it.key().contains(QLatin1Char('/'))) {
            continue;
        }
        cat.menuName = cat.name;
        cat.iconName = QStringLiteral("folder-bookmark");
        readDirectoryMetadata(desktopDirsPath, cat.directoryFile, cat.name, cat.iconName, cat.comment);
        if (cat.iconName.isEmpty()) {
            cat.iconName = QStringLiteral("folder-bookmark");
        }
        result.push_back(cat);
    }

    std::ranges::sort(result, [](const CustomMenuCategory& a, const CustomMenuCategory& b) {
        return QString::compare(a.name, b.name, Qt::CaseInsensitive) < 0;
    });
    return result;
}

bool StartMenuLayoutIO::createCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath,
                                             const QString& name, const QString& iconName, QString* errorOut) {
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Enter a name for the custom Start Menu category.");
        }
        return false;
    }
    if (isStandardMenuName(cleanName)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("\"%1\" is already a built-in Start Menu category.", cleanName);
        }
        return false;
    }

    if (cleanName.contains(QLatin1Char('/'))) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Category names cannot contain \"/\".");
        }
        return false;
    }

    CustomMenuCategory cat;
    cat.menuName = cleanName;
    cat.name = cleanName;
    cat.iconName = iconName.trimmed().isEmpty() ? QStringLiteral("folder-bookmark") : iconName.trimmed();

    // Preserve existing apps if category already exists
    const QVector<CustomMenuCategory> existing = readCustomCategories(menuFilePath, desktopDirsPath);
    for (const CustomMenuCategory& ex : existing) {
        if (QString::compare(ex.menuName, cleanName, Qt::CaseInsensitive) == 0 ||
            QString::compare(ex.name, cleanName, Qt::CaseInsensitive) == 0) {
            cat.menuName = ex.menuName;
            cat.directoryFile = ex.directoryFile;
            cat.includedDesktopIds = ex.includedDesktopIds;
            break;
        }
    }
    if (cat.directoryFile.isEmpty()) {
        cat.directoryFile = uniqueDirectoryFile(cleanName, desktopDirsPath, existing);
    }

    if (!desktopDirsPath.isEmpty() && !QDir().mkpath(desktopDirsPath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create desktop-directories folder %1.", desktopDirsPath);
        }
        return false;
    }
    if (!upsertCategoryInMenuXml(menuFilePath, cat, false, errorOut)) {
        return false;
    }

    if (!desktopDirsPath.isEmpty()) {
        KConfig dirCfg(QDir(desktopDirsPath).filePath(cat.directoryFile), KConfig::SimpleConfig);
        KConfigGroup grp = dirCfg.group(QStringLiteral("Desktop Entry"));
        grp.writeEntry(QStringLiteral("Type"), QStringLiteral("Directory"));
        grp.writeEntry(QStringLiteral("Name"), cleanName);
        grp.writeEntry(QStringLiteral("Icon"), cat.iconName);
        dirCfg.sync();
    }
    return true;
}

bool StartMenuLayoutIO::restoreCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath,
                                              const CustomMenuCategory& wanted, QString* errorOut) {
    const QString menuName = wanted.menuName.trimmed();
    if (!createCustomCategory(menuFilePath, desktopDirsPath, menuName, wanted.iconName, errorOut)) {
        return false;
    }

    // Like createCustomCategory(), which may have reused a category that is only displayed under this name.
    QVector<CustomMenuCategory> existing = readCustomCategories(menuFilePath, desktopDirsPath);
    auto target = std::ranges::find_if(existing, [&menuName](const CustomMenuCategory& cat) {
        return QString::compare(cat.menuName, menuName, Qt::CaseInsensitive) == 0;
    });
    if (target == existing.end()) {
        target = std::ranges::find_if(existing, [&menuName](const CustomMenuCategory& cat) {
            return QString::compare(cat.name, menuName, Qt::CaseInsensitive) == 0;
        });
    }
    if (target == existing.end()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Custom category \"%1\" was not found.", menuName);
        }
        return false;
    }

    const qsizetype before = target->includedDesktopIds.size();
    for (const QString& id : wanted.includedDesktopIds) {
        if (!target->includedDesktopIds.contains(id)) {
            target->includedDesktopIds.append(id);
        }
    }
    if (target->includedDesktopIds.size() != before &&
        !upsertCategoryInMenuXml(menuFilePath, *target, false, errorOut)) {
        return false;
    }
    return updateCategoryMetadata(menuFilePath, desktopDirsPath, QStringLiteral("custom:") + target->menuName,
                                  wanted.name, wanted.iconName, wanted.comment, errorOut);
}

bool StartMenuLayoutIO::deleteCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath,
                                             const QString& name, QString* errorOut) {
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty() || isStandardMenuName(cleanName)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Cannot delete built-in Start Menu categories.");
        }
        return false;
    }

    const QVector<CustomMenuCategory> existing = readCustomCategories(menuFilePath, desktopDirsPath);
    CustomMenuCategory target;
    target.menuName = cleanName;
    target.name = cleanName;
    for (const CustomMenuCategory& ex : existing) {
        if (QString::compare(ex.menuName, cleanName, Qt::CaseInsensitive) == 0 ||
            QString::compare(ex.name, cleanName, Qt::CaseInsensitive) == 0) {
            target = ex;
            break;
        }
    }

    if (!upsertCategoryInMenuXml(menuFilePath, target, true, errorOut)) {
        return false;
    }

    if (!desktopDirsPath.isEmpty() && !target.directoryFile.isEmpty() &&
        !target.directoryFile.contains(QLatin1Char('/')) && !target.directoryFile.contains(QLatin1StringView(".."))) {
        const QString dirPath = QDir(desktopDirsPath).filePath(target.directoryFile);
        if (QFileInfo::exists(dirPath)) {
            QFile::remove(dirPath);
        }
    }
    return true;
}

bool StartMenuLayoutIO::setAppInCustomCategory(const QString& menuFilePath, const QString& desktopDirsPath,
                                               const QString& categoryName, const QString& desktopId, bool include,
                                               QString* errorOut) {
    const QString cleanCat = categoryName.trimmed();
    const QString cleanId = desktopId.trimmed();
    if (cleanCat.isEmpty() || cleanId.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Category name and application ID are required.");
        }
        return false;
    }

    const QVector<CustomMenuCategory> existing = readCustomCategories(menuFilePath, desktopDirsPath);
    CustomMenuCategory target;
    bool found = false;
    for (const CustomMenuCategory& ex : existing) {
        if (QString::compare(ex.menuName, cleanCat, Qt::CaseInsensitive) == 0 ||
            QString::compare(ex.name, cleanCat, Qt::CaseInsensitive) == 0) {
            target = ex;
            found = true;
            break;
        }
    }
    if (!found) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Custom category \"%1\" was not found.", cleanCat);
        }
        return false;
    }

    if (include) {
        if (!target.includedDesktopIds.contains(cleanId)) {
            target.includedDesktopIds.append(cleanId);
        }
    } else {
        target.includedDesktopIds.removeAll(cleanId);
    }

    return upsertCategoryInMenuXml(menuFilePath, target, false, errorOut);
}

QStringList StartMenuLayoutIO::builtInCategoryLabels() {
    return {
        QStringLiteral("Development"),  QStringLiteral("Education"), QStringLiteral("Games"),
        QStringLiteral("Graphics"),     QStringLiteral("Help"),      QStringLiteral("Internet"),
        QStringLiteral("Multimedia"),   QStringLiteral("Office"),    QStringLiteral("Science & Math"),
        QStringLiteral("Settings"),     QStringLiteral("System"),    QStringLiteral("Utilities"),
        QStringLiteral("Lost & Found"),
    };
}

QString StartMenuLayoutIO::directoryFileForBuiltInCategory(const QString& categoryLabel) {
    if (categoryLabel == QLatin1StringView("Development")) {
        return QStringLiteral("kf5-development.directory");
    }
    if (categoryLabel == QLatin1StringView("Education")) {
        return QStringLiteral("kf5-education.directory");
    }
    if (categoryLabel == QLatin1StringView("Games")) {
        return QStringLiteral("kf5-games.directory");
    }
    if (categoryLabel == QLatin1StringView("Graphics")) {
        return QStringLiteral("kf5-graphics.directory");
    }
    if (categoryLabel == QLatin1StringView("Help")) {
        return QStringLiteral("kf5-help.directory");
    }
    if (categoryLabel == QLatin1StringView("Internet")) {
        return QStringLiteral("kf5-internet.directory");
    }
    if (categoryLabel == QLatin1StringView("Multimedia")) {
        return QStringLiteral("kf5-multimedia.directory");
    }
    if (categoryLabel == QLatin1StringView("Office")) {
        return QStringLiteral("kf5-office.directory");
    }
    if (categoryLabel == QLatin1StringView("Science & Math")) {
        return QStringLiteral("kf5-science.directory");
    }
    if (categoryLabel == QLatin1StringView("Settings")) {
        return QStringLiteral("kf5-settingsmenu.directory");
    }
    if (categoryLabel == QLatin1StringView("System")) {
        return QStringLiteral("kf5-system.directory");
    }
    if (categoryLabel == QLatin1StringView("Utilities")) {
        return QStringLiteral("kf5-utilities.directory");
    }
    if (categoryLabel == QLatin1StringView("Lost & Found")) {
        return QStringLiteral("kf5-unknown.directory");
    }
    return {};
}

CategoryMetadataOverride StartMenuLayoutIO::readBuiltInCategoryOverride(const QString& desktopDirsPath,
                                                                        const QString& categoryLabel) {
    CategoryMetadataOverride out;
    out.displayName = categoryLabel;
    out.iconName = iconForCategoryLabel(categoryLabel);

    const QString dirFile = directoryFileForBuiltInCategory(categoryLabel);
    if (dirFile.isEmpty() || desktopDirsPath.isEmpty()) {
        return out;
    }
    const QString fullPath = QDir(desktopDirsPath).filePath(dirFile);
    if (!QFileInfo::exists(fullPath)) {
        return out;
    }
    out.hasUserOverride = true;
    readDirectoryMetadata(desktopDirsPath, dirFile, out.displayName, out.iconName, out.comment);
    return out;
}

bool StartMenuLayoutIO::revertBuiltInCategoryOverride(const QString& desktopDirsPath, const QString& categoryLabel,
                                                      QString* errorOut) {
    const QString dirFile = directoryFileForBuiltInCategory(categoryLabel);
    if (dirFile.isEmpty() || desktopDirsPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No built-in directory mapping exists for \"%1\".", categoryLabel);
        }
        return false;
    }
    const QString fullPath = QDir(desktopDirsPath).filePath(dirFile);
    if (QFileInfo::exists(fullPath) && !QFile::remove(fullPath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not remove category override %1.", fullPath);
        }
        return false;
    }
    return true;
}

bool StartMenuLayoutIO::updateCategoryMetadata(const QString& menuFilePath, const QString& desktopDirsPath,
                                               const QString& categoryId, const QString& newName,
                                               const QString& newIcon, const QString& newComment, QString* errorOut) {
    const QString cleanName = newName.trimmed();
    const QString cleanIcon = newIcon.trimmed();
    const QString cleanComment = newComment.trimmed();
    if (cleanName.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Category display name cannot be empty.");
        }
        return false;
    }
    if (desktopDirsPath.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No desktop-directories folder configured.");
        }
        return false;
    }
    if (!QDir().mkpath(desktopDirsPath)) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Could not create desktop-directories folder %1.", desktopDirsPath);
        }
        return false;
    }

    // 1. Custom category: update its .directory file (Name=, Icon=, Comment=)
    if (categoryId.startsWith(QLatin1StringView("custom:"))) {
        const QString origName = categoryId.mid(7).trimmed();
        const QVector<CustomMenuCategory> existing = readCustomCategories(menuFilePath, desktopDirsPath);
        CustomMenuCategory target;
        bool found = false;
        for (const CustomMenuCategory& ex : existing) {
            if (QString::compare(ex.menuName, origName, Qt::CaseInsensitive) == 0 ||
                QString::compare(ex.name, origName, Qt::CaseInsensitive) == 0) {
                target = ex;
                found = true;
                break;
            }
        }
        if (!found) {
            if (errorOut != nullptr) {
                *errorOut = i18n("Custom category \"%1\" was not found.", origName);
            }
            return false;
        }
        if (target.directoryFile.isEmpty()) {
            target.directoryFile = uniqueDirectoryFile(origName, desktopDirsPath, existing);
            if (!upsertCategoryInMenuXml(menuFilePath, target, false, errorOut)) {
                return false;
            }
        }
        const QString dirPath = QDir(desktopDirsPath).filePath(target.directoryFile);
        KConfig dirCfg(dirPath, KConfig::SimpleConfig);
        KConfigGroup grp = dirCfg.group(QStringLiteral("Desktop Entry"));
        // Strip localized Name[xx]/Comment[xx] so user edit takes effect everywhere
        for (const QString& key : grp.keyList()) {
            if (key.startsWith(QLatin1StringView("Name[")) || key.startsWith(QLatin1StringView("Comment["))) {
                grp.deleteEntry(key);
            }
        }
        grp.writeEntry(QStringLiteral("Type"), QStringLiteral("Directory"));
        grp.writeEntry(QStringLiteral("Name"), cleanName);
        grp.writeEntry(QStringLiteral("Icon"), cleanIcon.isEmpty() ? QStringLiteral("folder-bookmark") : cleanIcon);
        if (cleanComment.isEmpty()) {
            grp.deleteEntry(QStringLiteral("Comment"));
        } else {
            grp.writeEntry(QStringLiteral("Comment"), cleanComment);
        }
        dirCfg.sync();
        return dirCfg.accessMode() != KConfigBase::NoAccess;
    }

    // 2. Built-in Start Menu category: write safe per-user override in
    // ~/.local/share/desktop-directories/kf5-*.directory
    const QString dirFile = directoryFileForBuiltInCategory(categoryId);
    if (dirFile.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("This category does not have an editable .directory definition.");
        }
        return false;
    }

    const QString dirPath = QDir(desktopDirsPath).filePath(dirFile);
    KConfig dirCfg(dirPath, KConfig::SimpleConfig);
    KConfigGroup grp = dirCfg.group(QStringLiteral("Desktop Entry"));
    for (const QString& key : grp.keyList()) {
        if (key.startsWith(QLatin1StringView("Name[")) || key.startsWith(QLatin1StringView("Comment["))) {
            grp.deleteEntry(key);
        }
    }
    grp.writeEntry(QStringLiteral("Type"), QStringLiteral("Directory"));
    grp.writeEntry(QStringLiteral("Name"), cleanName);
    grp.writeEntry(QStringLiteral("Icon"), cleanIcon.isEmpty() ? iconForCategoryLabel(categoryId) : cleanIcon);
    if (cleanComment.isEmpty()) {
        grp.deleteEntry(QStringLiteral("Comment"));
    } else {
        grp.writeEntry(QStringLiteral("Comment"), cleanComment);
    }
    dirCfg.sync();
    return dirCfg.accessMode() != KConfigBase::NoAccess;
}

QString StartMenuLayoutIO::iconForCategoryLabel(const QString& categoryLabel) {
    if (categoryLabel == QLatin1StringView("Development")) {
        return QStringLiteral("applications-development");
    }
    if (categoryLabel == QLatin1StringView("Education")) {
        return QStringLiteral("applications-education");
    }
    if (categoryLabel == QLatin1StringView("Games")) {
        return QStringLiteral("applications-games");
    }
    if (categoryLabel == QLatin1StringView("Graphics")) {
        return QStringLiteral("applications-graphics");
    }
    if (categoryLabel == QLatin1StringView("Help")) {
        return QStringLiteral("help-contents");
    }
    if (categoryLabel == QLatin1StringView("Internet")) {
        return QStringLiteral("applications-internet");
    }
    if (categoryLabel == QLatin1StringView("Multimedia")) {
        return QStringLiteral("applications-multimedia");
    }
    if (categoryLabel == QLatin1StringView("Office")) {
        return QStringLiteral("applications-office");
    }
    if (categoryLabel == QLatin1StringView("Science & Math")) {
        return QStringLiteral("applications-science");
    }
    if (categoryLabel == QLatin1StringView("Settings")) {
        return QStringLiteral("preferences-system");
    }
    if (categoryLabel == QLatin1StringView("System")) {
        return QStringLiteral("applications-system");
    }
    if (categoryLabel == QLatin1StringView("Utilities")) {
        return QStringLiteral("applications-utilities");
    }
    if (categoryLabel == QLatin1StringView("Waydroid")) {
        return QStringLiteral("waydroid");
    }
    return QStringLiteral("applications-other");
}

QString StartMenuLayoutIO::xdgTokenForCategoryLabel(const QString& categoryLabel) {
    if (categoryLabel == QLatin1StringView("Development")) {
        return QStringLiteral("Development");
    }
    if (categoryLabel == QLatin1StringView("Education")) {
        return QStringLiteral("Education");
    }
    if (categoryLabel == QLatin1StringView("Games")) {
        return QStringLiteral("Game");
    }
    if (categoryLabel == QLatin1StringView("Graphics")) {
        return QStringLiteral("Graphics");
    }
    if (categoryLabel == QLatin1StringView("Internet")) {
        return QStringLiteral("Network");
    }
    if (categoryLabel == QLatin1StringView("Multimedia")) {
        return QStringLiteral("AudioVideo");
    }
    if (categoryLabel == QLatin1StringView("Office")) {
        return QStringLiteral("Office");
    }
    if (categoryLabel == QLatin1StringView("Science & Math")) {
        return QStringLiteral("Science");
    }
    if (categoryLabel == QLatin1StringView("Settings")) {
        return QStringLiteral("Settings");
    }
    if (categoryLabel == QLatin1StringView("System")) {
        return QStringLiteral("System");
    }
    if (categoryLabel == QLatin1StringView("Utilities")) {
        return QStringLiteral("Utility");
    }
    return {};
}

} // namespace PlasmaQoL
