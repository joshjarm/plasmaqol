// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "DesktopEntryItem.h"
#include "ModuleRegistry.h"
#include "StartMenuLayoutIO.h"
#include "StartMenuModule.h"

class TestStartMenu : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void scansOverridesHidesRevertsAndExportsImports() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString userDir = root.filePath(QStringLiteral("user-apps"));
        const QString sysDir = root.filePath(QStringLiteral("sys-apps"));
        const QString flatpakDir = root.filePath(QStringLiteral("flatpak-apps"));
        QVERIFY(QDir().mkpath(userDir));
        QVERIFY(QDir().mkpath(sysDir));
        QVERIFY(QDir().mkpath(flatpakDir));

        auto writeFile = [](const QString& path, const QByteArray& content) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(content);
        };

        writeFile(QDir(sysDir).filePath(QStringLiteral("org.kde.konsole.desktop")),
                  "[Desktop Entry]\n"
                  "Type=Application\n"
                  "Name=Konsole\n"
                  "Comment=Terminal\n"
                  "Icon=utilities-terminal\n"
                  "Exec=konsole\n"
                  "Categories=System;TerminalEmulator;\n");

        writeFile(QDir(flatpakDir).filePath(QStringLiteral("org.videolan.VLC.desktop")),
                  "[Desktop Entry]\n"
                  "Type=Application\n"
                  "Name=VLC media player\n"
                  "Comment=Play movies\n"
                  "Icon=vlc\n"
                  "Exec=vlc\n"
                  "Categories=AudioVideo;Player;\n");

        writeFile(QDir(userDir).filePath(QStringLiteral("my-custom-game.desktop")), "[Desktop Entry]\n"
                                                                                    "Type=Application\n"
                                                                                    "Name=My Indie Game\n"
                                                                                    "Icon=applications-games\n"
                                                                                    "Exec=/opt/game\n"
                                                                                    "Categories=Game;\n");

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::StartMenuModule mod(&registry, userDir, {flatpakDir, sysDir}, false);

        QCOMPARE(mod.totalCount(), 3);
        QCOMPARE(mod.visibleCount(), 3);
        QCOMPARE(mod.hiddenCount(), 0);
        QCOMPARE(mod.customizedCount(), 0);

        // Hide Konsole -> creates user override in userDir without touching sysDir!
        QVERIFY(mod.toggleHidden(QStringLiteral("org.kde.konsole.desktop")));
        QCOMPARE(mod.visibleCount(), 2);
        QCOMPARE(mod.hiddenCount(), 1);
        QCOMPARE(mod.customizedCount(), 1);
        QVERIFY(QFileInfo::exists(QDir(userDir).filePath(QStringLiteral("org.kde.konsole.desktop"))));

        // Rename & recategorize VLC -> creates user override
        QVERIFY(mod.saveEntryEdit(QStringLiteral("org.videolan.VLC.desktop"), QStringLiteral("VLC Player"),
                                  QStringLiteral("Video player"), QStringLiteral("vlc"), {QStringLiteral("Utility")},
                                  false));
        QCOMPARE(mod.customizedCount(), 2);

        // Export customizations to JSON
        const QString exportPath = root.filePath(QStringLiteral("startmenu.json"));
        const QVariantMap expRes = mod.exportOverridesToFile(exportPath);
        QVERIFY(expRes.value(QStringLiteral("ok")).toBool());

        // Revert Konsole back to system default -> removes user override, leaves sysDir intact
        QVERIFY(mod.revertOverride(QStringLiteral("org.kde.konsole.desktop")));
        QVERIFY(!QFileInfo::exists(QDir(userDir).filePath(QStringLiteral("org.kde.konsole.desktop"))));
        QVERIFY(QFileInfo::exists(QDir(sysDir).filePath(QStringLiteral("org.kde.konsole.desktop"))));
        QCOMPARE(mod.hiddenCount(), 0);
        QCOMPARE(mod.customizedCount(), 1);

        // Refuse to revert user-only entry (protects user's only copy from deletion!)
        QVERIFY(!mod.revertOverride(QStringLiteral("my-custom-game.desktop")));
        QVERIFY(QFileInfo::exists(QDir(userDir).filePath(QStringLiteral("my-custom-game.desktop"))));

        // Re-import JSON -> restores Konsole hidden override!
        const QVariantMap impRes = mod.importOverridesFromFile(exportPath);
        QVERIFY(impRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(impRes.value(QStringLiteral("applied")).toInt(), 2);
        QCOMPARE(mod.hiddenCount(), 1);
    }

    void managesKickoffFavoritesAndCustomCategories() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString userDir = root.filePath(QStringLiteral("user-apps"));
        const QString sysDir = root.filePath(QStringLiteral("sys-apps"));
        const QString statsRc = root.filePath(QStringLiteral("kactivitymanagerd-statsrc"));
        const QString menuXml = root.filePath(QStringLiteral("menus/applications-kmenuedit.menu"));
        const QString dirsPath = root.filePath(QStringLiteral("desktop-directories"));
        QVERIFY(QDir().mkpath(userDir));
        QVERIFY(QDir().mkpath(sysDir));

        auto writeFile = [](const QString& path, const QByteArray& content) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(content);
        };

        writeFile(QDir(sysDir).filePath(QStringLiteral("steam.desktop")), "[Desktop Entry]\n"
                                                                          "Type=Application\n"
                                                                          "Name=Steam\n"
                                                                          "Icon=steam\n"
                                                                          "Exec=steam\n"
                                                                          "Categories=Game;\n");
        writeFile(QDir(sysDir).filePath(QStringLiteral("org.kde.konsole.desktop")), "[Desktop Entry]\n"
                                                                                    "Type=Application\n"
                                                                                    "Name=Konsole\n"
                                                                                    "Icon=utilities-terminal\n"
                                                                                    "Exec=konsole\n"
                                                                                    "Categories=System;\n");
        writeFile(statsRc, "[Favorites-org.kde.plasma.kickoff.favorites.instance-1-global]\n"
                           "ordering=applications:steam.desktop\n");

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::StartMenuModule mod(&registry, userDir, {sysDir}, false, statsRc, menuXml, dirsPath);

        QCOMPARE(mod.favoritesCount(), 1);
        QVERIFY(mod.addFavorite(QStringLiteral("org.kde.konsole.desktop")));
        QCOMPARE(mod.favoritesCount(), 2);

        // Reorder Konsole above Steam
        QVERIFY(mod.moveFavorite(1, 0));
        const QVariantList favs = mod.favorites();
        QCOMPARE(favs.at(0).toMap().value(QStringLiteral("desktopId")).toString(),
                 QStringLiteral("org.kde.konsole.desktop"));

        // Remove Steam from favorites
        QVERIFY(mod.removeFavorite(QStringLiteral("steam.desktop")));
        QCOMPARE(mod.favoritesCount(), 1);

        // Create a custom Start Menu category, add Konsole, rename + change icon, then delete cleanly
        QVERIFY(mod.createCustomCategory(QStringLiteral("Streaming"), QStringLiteral("package")));
        QVERIFY(QFileInfo::exists(QDir(dirsPath).filePath(QStringLiteral("Streaming.directory"))));
        QVERIFY(mod.moveAppToCategory(QStringLiteral("org.kde.konsole.desktop"), QStringLiteral("custom:Streaming")));

        QVERIFY(mod.editCategory(QStringLiteral("custom:Streaming"), QStringLiteral("Broadcast"),
                                 QStringLiteral("camera-video"), QStringLiteral("Streaming tools")));
        bool foundBroadcast = false;
        for (const QVariant& locVal : mod.menuLocations()) {
            const QVariantMap loc = locVal.toMap();
            if (loc.value(QStringLiteral("id")).toString() == QLatin1StringView("custom:Streaming")) {
                QCOMPARE(loc.value(QStringLiteral("label")).toString(), QStringLiteral("Broadcast"));
                QCOMPARE(loc.value(QStringLiteral("icon")).toString(), QStringLiteral("camera-video"));
                foundBroadcast = true;
            }
        }
        QVERIFY(foundBroadcast);

        mod.setCategoryFilter(QStringLiteral("custom:Streaming"));
        auto* listModel = qobject_cast<PlasmaQoL::StartMenuListModel*>(mod.model());
        QVERIFY(listModel != nullptr);
        QCOMPARE(listModel->count(), 1);

        // Customize a built-in category ("Games") -> creates kf5-games.directory override, then revert it!
        QVERIFY(mod.editCategory(QStringLiteral("Games"), QStringLiteral("Gaming Hub"), QStringLiteral("input-gaming"),
                                 QStringLiteral("My games")));
        QVERIFY(QFileInfo::exists(QDir(dirsPath).filePath(QStringLiteral("kf5-games.directory"))));
        bool foundGamingHub = false;
        for (const QVariant& locVal : mod.menuLocations()) {
            const QVariantMap loc = locVal.toMap();
            if (loc.value(QStringLiteral("id")).toString() == QLatin1StringView("Games")) {
                QCOMPARE(loc.value(QStringLiteral("label")).toString(), QStringLiteral("Gaming Hub"));
                QCOMPARE(loc.value(QStringLiteral("icon")).toString(), QStringLiteral("input-gaming"));
                QCOMPARE(loc.value(QStringLiteral("hasOverride")).toBool(), true);
                foundGamingHub = true;
            }
        }
        QVERIFY(foundGamingHub);

        QVERIFY(mod.revertCategoryOverride(QStringLiteral("Games")));
        QVERIFY(!QFileInfo::exists(QDir(dirsPath).filePath(QStringLiteral("kf5-games.directory"))));

        // Delete custom category cleanly
        QVERIFY(mod.deleteCustomCategory(QStringLiteral("Streaming")));
        QVERIFY(!QFileInfo::exists(QDir(dirsPath).filePath(QStringLiteral("Streaming.directory"))));
    }

    void customCategoryNamesKeepMenuFileValid() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString menuXml = root.filePath(QStringLiteral("menus/applications-kmenuedit.menu"));
        const QString dirsPath = root.filePath(QStringLiteral("desktop-directories"));
        using IO = PlasmaQoL::StartMenuLayoutIO;

        const QStringList names = {QStringLiteral("Seed"), QStringLiteral("My -- Apps"), QStringLiteral("Tail-"),
                                   QStringLiteral("A --> B"), QStringLiteral("R&D <tools>")};
        for (const QString& name : names) {
            QString err;
            QVERIFY2(IO::createCustomCategory(menuXml, dirsPath, name, QString(), &err), qPrintable(err));
        }

        QFile f(menuXml);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QXmlStreamReader xml(&f);
        while (!xml.atEnd()) {
            xml.readNext();
        }
        QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
        QCOMPARE(IO::readCustomCategories(menuXml, dirsPath).size(), names.size());

        for (const QString& name : names) {
            QVERIFY(IO::deleteCustomCategory(menuXml, dirsPath, name));
        }
        QVERIFY(IO::readCustomCategories(menuXml, dirsPath).isEmpty());

        // "/" separates submenu paths, so such a menu could never be listed or removed again.
        QVERIFY(!IO::createCustomCategory(menuXml, dirsPath, QStringLiteral("Audio/Video"), QString()));
    }

    void customCategoriesDoNotShareDirectoryFiles() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString menuXml = root.filePath(QStringLiteral("menus/applications-kmenuedit.menu"));
        const QString dirsPath = root.filePath(QStringLiteral("desktop-directories"));
        using IO = PlasmaQoL::StartMenuLayoutIO;

        const QStringList names = {QStringLiteral("Work"), QStringLiteral("Work!"), QStringLiteral("Игры"),
                                   QStringLiteral("工具")};
        for (const QString& name : names) {
            QVERIFY(IO::createCustomCategory(menuXml, dirsPath, name, QString()));
        }
        QStringList found;
        for (const auto& cat : IO::readCustomCategories(menuXml, dirsPath)) {
            found.append(cat.name);
        }
        found.sort();
        QStringList expected = names;
        expected.sort();
        QCOMPARE(found, expected);

        // Creating the same category again updates it in place.
        QVERIFY(IO::createCustomCategory(menuXml, dirsPath, QStringLiteral("Work"), QStringLiteral("folder")));
        QCOMPARE(IO::readCustomCategories(menuXml, dirsPath).size(), names.size());
        QCOMPARE(QDir(dirsPath).entryList(QDir::Files).size(), names.size());
    }

    void unreadableMenuFileIsNotOverwritten() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString menuXml = root.filePath(QStringLiteral("applications-kmenuedit.menu"));
        const QByteArray original = "<Menu><Menu><Name>Mine</Name><Include/></Menu></Menu>";
        QFile f(menuXml);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(original);
        f.close();
        QVERIFY(f.setPermissions(QFileDevice::WriteOwner));
        if (QFileInfo(menuXml).isReadable()) {
            QSKIP("Running as a user that ignores file permissions.");
        }

        QString err;
        QVERIFY(!PlasmaQoL::StartMenuLayoutIO::createCustomCategory(menuXml, root.filePath(QStringLiteral("dirs")),
                                                                    QStringLiteral("Other"), QString(), &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), original);
    }

    void categoryEditsPreserveOtherMenuContent() {
        QTemporaryDir root;
        const QString menuXml = root.filePath(QStringLiteral("applications-kmenuedit.menu"));
        const QString dirsPath = root.filePath(QStringLiteral("desktop-directories"));
        using IO = PlasmaQoL::StartMenuLayoutIO;
        const auto write = [&menuXml](const QByteArray& content) {
            QFile f(menuXml);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(content);
        };
        const auto read = [&menuXml] {
            QFile f(menuXml);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };

        // A category deleted in KMenuEdit can be created again.
        write("<Menu><Menu><Name>Work</Name><Deleted/></Menu></Menu>");
        QVERIFY(IO::createCustomCategory(menuXml, dirsPath, QStringLiteral("Work"), QString()));
        QCOMPARE(IO::readCustomCategories(menuXml, dirsPath).size(), 1);

        // One with a submenu can be changed, and its submenu, category rules and exclusions survive.
        write("<Menu><Menu><Name>Work</Name>"
              "<Include><And><Category>Office</Category></And></Include>"
              "<Exclude><Filename>a.desktop</Filename><Filename>b.desktop</Filename></Exclude>"
              "<Menu><Name>Inner</Name></Menu></Menu></Menu>");
        QVERIFY(
            IO::setAppInCustomCategory(menuXml, dirsPath, QStringLiteral("Work"), QStringLiteral("a.desktop"), true));
        const auto work = IO::readCustomCategories(menuXml, dirsPath);
        QCOMPARE(work.size(), 1);
        QCOMPARE(work.at(0).includedDesktopIds, QStringList{QStringLiteral("a.desktop")});
        QCOMPARE(work.at(0).excludedDesktopIds, QStringList{QStringLiteral("b.desktop")});
        QVERIFY(read().contains(QStringLiteral("<Category>Office</Category>")));
        QVERIFY(read().contains(QStringLiteral("<Name>Inner</Name>")));

        // Deleting a category leaves a submenu of the same name elsewhere alone.
        write("<Menu><Menu><Name>Games</Name><Menu><Name>Retro</Name></Menu></Menu>"
              "<Menu><Name>Retro</Name><Include><Filename>a.desktop</Filename></Include></Menu></Menu>");
        QVERIFY(IO::deleteCustomCategory(menuXml, dirsPath, QStringLiteral("Retro")));
        QVERIFY(IO::readCustomCategories(menuXml, dirsPath).isEmpty());
        QVERIFY(read().contains(QStringLiteral("<Name>Retro</Name>")));

        // A category that KMenuEdit moved to the top level stays deleted too.
        write("<Menu><Menu><Name>Games</Name><Menu><Name>Old</Name><Include><Filename>a.desktop</Filename></Include>"
              "</Menu></Menu><Move><Old>Games/Old</Old><New>Mine</New></Move></Menu>");
        QCOMPARE(IO::readCustomCategories(menuXml, dirsPath).size(), 1);
        QVERIFY(IO::deleteCustomCategory(menuXml, dirsPath, QStringLiteral("Mine")));
        QVERIFY(IO::readCustomCategories(menuXml, dirsPath).isEmpty());

        // A damaged file is reported, not rewritten.
        write("<Menu><Menu>");
        QString err;
        QVERIFY(!IO::createCustomCategory(menuXml, dirsPath, QStringLiteral("New"), QString(), &err));
        QVERIFY(!err.isEmpty());
        QCOMPARE(read(), QStringLiteral("<Menu><Menu>"));
    }

    void favoriteChangesKeepEveryLaunchersOwnList() {
        QTemporaryDir root;
        const QString path = root.filePath(QStringLiteral("statsrc"));
        const QString first = QStringLiteral("Favorites-org.kde.plasma.kickoff.favorites.instance-1-global");
        const QString second = QStringLiteral("Favorites-org.kde.plasma.kickoff.favorites.instance-2-global");
        const auto ordering = [&path](const QString& group) {
            return KConfig(path, KConfig::SimpleConfig).group(group).readEntry("ordering", QStringList());
        };
        {
            KConfig cfg(path, KConfig::SimpleConfig);
            cfg.group(first).writeEntry("ordering", QStringList{QStringLiteral("applications:a.desktop"),
                                                                QStringLiteral("file:///home/me/Music"),
                                                                QStringLiteral("applications:b.desktop"),
                                                                QStringLiteral("applications:s.desktop?action=Record"),
                                                                QStringLiteral("applications:c.desktop")});
            cfg.group(second).writeEntry("ordering", QStringList{QStringLiteral("applications:c.desktop"),
                                                                 QStringLiteral("applications:a.desktop")});
        }
        using IO = PlasmaQoL::StartMenuLayoutIO;
        const QString a = QStringLiteral("a.desktop");
        const QString b = QStringLiteral("b.desktop");
        const QString c = QStringLiteral("c.desktop");
        const QString d = QStringLiteral("d.desktop");
        const QStringList secondBefore = ordering(second);

        QVERIFY(IO::writeFavoriteDesktopIds(path, {c, a, b}));
        QCOMPARE(ordering(first),
                 (QStringList{QStringLiteral("applications:c.desktop"), QStringLiteral("file:///home/me/Music"),
                              QStringLiteral("applications:a.desktop"),
                              QStringLiteral("applications:s.desktop?action=Record"),
                              QStringLiteral("applications:b.desktop")}));
        QCOMPARE(ordering(second), secondBefore);

        QVERIFY(IO::writeFavoriteDesktopIds(path, {c, b, d}));
        QCOMPARE(ordering(second),
                 (QStringList{QStringLiteral("applications:c.desktop"), QStringLiteral("applications:d.desktop")}));
        QCOMPARE(IO::readFavoriteDesktopIds(path), (QStringList{c, b, d}));
    }

    void changedLaunchersAreReadAgain() {
        QTemporaryDir dir;
        const QString id = QStringLiteral("app.desktop");
        const auto save = [&](const QByteArray& name) {
            QSaveFile file(dir.filePath(id));
            return file.open(QIODevice::WriteOnly) &&
                   file.write("[Desktop Entry]\nType=Application\nName=" + name + "\n") > 0 && file.commit();
        };
        const auto nameNow = [&] {
            const auto entry =
                PlasmaQoL::DesktopEntryIO::parseDesktopFile(dir.filePath(id), id, QStringLiteral("User"));
            return entry.has_value() ? entry->name : QString();
        };
        QVERIFY(nameNow().isEmpty());
        QVERIFY(save("One"));
        QCOMPARE(nameNow(), QStringLiteral("One"));
        QTest::qWait(5); // Same size, so only the time differs
        QVERIFY(save("Two"));
        QCOMPARE(nameNow(), QStringLiteral("Two"));
        QVERIFY(QFile::remove(dir.filePath(id)));
        QVERIFY(nameNow().isEmpty());
    }
};

QTEST_MAIN(TestStartMenu)
#include "TestStartMenu.moc"
