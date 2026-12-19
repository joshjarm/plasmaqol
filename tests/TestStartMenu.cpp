// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>

#include <KLocalizedString>

#include "DesktopEntryItem.h"
#include "ModuleRegistry.h"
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
};

QTEST_MAIN(TestStartMenu)
#include "TestStartMenu.moc"
