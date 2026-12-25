// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"
#include "ModuleRegistry.h"
#include "TerminalConfig.h"
#include "TerminalKeysModule.h"

class TestTerminalKeys : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void managesKonsoleProfilesAndProtectsSystemFiles() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString userDir = root.filePath(QStringLiteral("user-konsole"));
        const QString sysDir = root.filePath(QStringLiteral("sys-konsole"));
        const QString rcPath = root.filePath(QStringLiteral("konsolerc"));
        const QString inputRc = root.filePath(QStringLiteral(".inputrc"));
        const QString bashRc = root.filePath(QStringLiteral(".bashrc"));
        QVERIFY(QDir().mkpath(userDir));
        QVERIFY(QDir().mkpath(sysDir));

        // Seed a system profile + custom colorscheme
        {
            QFile pf(QDir(sysDir).filePath(QStringLiteral("Vapor.profile")));
            QVERIFY(pf.open(QIODevice::WriteOnly));
            pf.write("[General]\nName=Vapor\n[Appearance]\nColorScheme=Vapor\n");

            QFile cs(QDir(sysDir).filePath(QStringLiteral("Vapor.colorscheme")));
            QVERIFY(cs.open(QIODevice::WriteOnly));
            cs.write("[General]\nDescription=Vapor\n");
        }

        PlasmaQoL::ModuleRegistry registry;
        registry.registerDefaultModules();
        PlasmaQoL::TerminalKeysModule mod(&registry, userDir, {sysDir}, rcPath, inputRc, bashRc);

        QCOMPARE(mod.profileCount(), 1);
        QVERIFY(mod.colorSchemeChoices().contains(QStringLiteral("Vapor")));

        // Refuse to delete system-only profile or traversal filename
        QVERIFY(!mod.deleteProfile(QStringLiteral("Vapor.profile")));
        QVERIFY(!mod.deleteProfile(QStringLiteral("../evil.profile")));

        // Create a user profile and set it as default
        QVERIFY(mod.saveProfile(QVariantMap{
            {QStringLiteral("name"), QStringLiteral("Dev Box")},
            {QStringLiteral("command"), QStringLiteral("distrobox enter plasmaqol-dev")},
            {QStringLiteral("directory"), QStringLiteral("/var/home/dev")},
            {QStringLiteral("colorScheme"), QStringLiteral("Vapor")},
            {QStringLiteral("fontFamily"), QStringLiteral("Hack")},
            {QStringLiteral("fontSize"), 12},
            {QStringLiteral("cursorShape"), 1},
            {QStringLiteral("blinkingCursor"), true},
            {QStringLiteral("historyMode"), 2},
            {QStringLiteral("terminalMargin"), 4},
            {QStringLiteral("setAsDefault"), true},
        }));

        QCOMPARE(mod.profileCount(), 2);
        QCOMPARE(mod.defaultProfileName(), QStringLiteral("Dev Box"));
        QVERIFY(QFileInfo::exists(QDir(userDir).filePath(QStringLiteral("Dev Box.profile"))));

        // Duplicate & delete user profile
        QVERIFY(mod.duplicateProfile(QStringLiteral("Dev Box.profile")));
        QCOMPARE(mod.profileCount(), 3);
        QVERIFY(mod.deleteProfile(QStringLiteral("Dev Box (Copy).profile")));
        QCOMPARE(mod.profileCount(), 2);
    }

    void safelyManagesFencedShellSnippetsAndRoundTripsJson() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        const QString userDir = root.filePath(QStringLiteral("user-konsole"));
        const QString rcPath = root.filePath(QStringLiteral("konsolerc"));
        const QString inputRc = root.filePath(QStringLiteral(".inputrc"));
        const QString bashRc = root.filePath(QStringLiteral(".bashrc"));

        // Pre-populate user shell files with custom content that MUST survive intact!
        {
            QFile f1(inputRc);
            QVERIFY(f1.open(QIODevice::WriteOnly));
            f1.write("# My custom readline line\nset editing-mode emacs\n");

            QFile f2(bashRc);
            QVERIFY(f2.open(QIODevice::WriteOnly));
            f2.write("# My custom bash alias\nalias ll='ls -la'\n");
        }

        PlasmaQoL::TerminalKeysModule mod(nullptr, userDir, {}, rcPath, inputRc, bashRc);
        QCOMPARE(mod.activeKeybindCount(), 0);

        // Apply recommended pack
        QVERIFY(mod.applyRecommendedKeybinds());
        QCOMPARE(mod.activeKeybindCount(), 8);

        auto readText = [](const QString& path) -> QString {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly)) {
                return {};
            }
            return QString::fromUtf8(f.readAll());
        };

        const QString inputContent = readText(inputRc);
        QVERIFY(inputContent.contains(QLatin1StringView("set editing-mode emacs")));
        QVERIFY(inputContent.contains(QLatin1StringView(PlasmaQoL::TerminalConfigIO::kBlockStart)));
        QVERIFY(inputContent.contains(QLatin1StringView("history-search-backward")));

        const QString bashContent = readText(bashRc);
        QVERIFY(bashContent.contains(QLatin1StringView("alias ll='ls -la'")));
        QVERIFY(bashContent.contains(QLatin1StringView("HISTCONTROL=ignoreboth:erasedups")));

        // Re-read from disk in a fresh instance
        PlasmaQoL::TerminalKeysModule reloaded(nullptr, userDir, {}, rcPath, inputRc, bashRc);
        QCOMPARE(reloaded.activeKeybindCount(), 8);
        QCOMPARE(reloaded.historyPrefixSearch(), true);
        QCOMPARE(reloaded.enhancedBashHistory(), true);

        // Export to JSON
        const QString exportPath = root.filePath(QStringLiteral("terminal.json"));
        QVERIFY(reloaded.exportToFile(exportPath).value(QStringLiteral("ok")).toBool());

        // Clear all managed snippets -> removes fenced blocks, preserves user lines!
        QVERIFY(reloaded.clearAllManagedKeybinds());
        QCOMPARE(reloaded.activeKeybindCount(), 0);
        const QString cleanedInput = readText(inputRc);
        QVERIFY(cleanedInput.contains(QLatin1StringView("set editing-mode emacs")));
        QVERIFY(!cleanedInput.contains(QLatin1StringView(PlasmaQoL::TerminalConfigIO::kBlockStart)));

        const QString cleanedBash = readText(bashRc);
        QVERIFY(cleanedBash.contains(QLatin1StringView("alias ll='ls -la'")));
        QVERIFY(!cleanedBash.contains(QLatin1StringView(PlasmaQoL::TerminalConfigIO::kBlockStart)));

        // Re-import JSON -> restores all 8 helpers!
        const QVariantMap impRes = reloaded.importFromFile(exportPath);
        QVERIFY(impRes.value(QStringLiteral("ok")).toBool());
        QCOMPARE(impRes.value(QStringLiteral("keybindsApplied")).toBool(), true);
        QCOMPARE(reloaded.activeKeybindCount(), 8);

        // Reject invalid format
        const PlasmaQoL::TerminalImportResult bad =
            PlasmaQoL::TerminalConfigIO::parseImportJson(QByteArrayLiteral(R"({"format":"bad","version":1})"));
        QVERIFY(!bad.ok);

        // Orphan start marker must NOT delete user lines below it on subsequent writes
        const QString orphanRc = root.filePath(QStringLiteral(".orphan_inputrc"));
        {
            QFile f(orphanRc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray(PlasmaQoL::TerminalConfigIO::kBlockStart) + "\n# user custom line must survive\n");
        }
        PlasmaQoL::ShellKeybindOptions oneOpt;
        oneOpt.disableBell = true;
        QVERIFY(PlasmaQoL::TerminalConfigIO::writeShellKeybinds(orphanRc, bashRc, oneOpt));
        QVERIFY(PlasmaQoL::TerminalConfigIO::writeShellKeybinds(orphanRc, bashRc, PlasmaQoL::ShellKeybindOptions{}));
        QVERIFY(readText(orphanRc).contains(QLatin1StringView("# user custom line must survive")));

        // sanitizeProfileFileName("...") must never contain ".."
        const QString sanitizedDots = PlasmaQoL::TerminalConfigIO::sanitizeProfileFileName(QStringLiteral("..."));
        QVERIFY(!sanitizedDots.contains(QLatin1StringView("..")));
        QVERIFY(sanitizedDots.endsWith(QLatin1StringView(".profile")));
    }

    void keepsProfileSettingsItDoesNotShow() {
        const QTemporaryDir root;
        const QDir dir(root.path());
        const QString work = dir.filePath(QStringLiteral("Work.profile"));
        const QByteArray content =
            "[Appearance]\nFont=" + QFont(QStringLiteral("Hack"), 10, QFont::Bold).toString().toUtf8() +
            "\n\n[General]\nName=Work\n"
            "Parent=/home/me/Base.profile\n\n[Keyboard]\nKeyBindings=linux\n";
        QVERIFY(PlasmaQoL::writeWholeFile(work, content, nullptr));
        PlasmaQoL::TerminalKeysModule mod(nullptr, root.path(), {}, dir.filePath(QStringLiteral("konsolerc")),
                                          dir.filePath(QStringLiteral(".inputrc")),
                                          dir.filePath(QStringLiteral(".bashrc")));

        // Saving without a change must not replace what the profile gets from its parent.
        QVERIFY(mod.saveProfile(mod.profiles().first().toMap()));
        QCOMPARE(read(work), content);

        QVariantMap edited = mod.profiles().first().toMap();
        edited.insert(QStringLiteral("fontSize"), 14);
        QVERIFY(mod.saveProfile(edited));
        QFont font;
        const KConfig cfg(work, KConfig::SimpleConfig);
        QVERIFY(font.fromString(cfg.group(QStringLiteral("Appearance")).readEntry("Font", QString())));
        QCOMPARE(font.pointSize(), 14);
        QCOMPARE(font.weight(), QFont::Bold);
        QVERIFY(!cfg.group(QStringLiteral("Appearance")).hasKey("ColorScheme"));

        QVERIFY(mod.duplicateProfile(QStringLiteral("Work.profile")));
        QVERIFY(read(dir.filePath(QStringLiteral("Work (Copy).profile"))).contains("KeyBindings=linux"));
    }

    void neverReplacesAnotherProfile() {
        const QTemporaryDir root;
        const QDir dir(root.path());
        PlasmaQoL::TerminalKeysModule mod(nullptr, root.path(), {}, dir.filePath(QStringLiteral("konsolerc")),
                                          dir.filePath(QStringLiteral(".inputrc")),
                                          dir.filePath(QStringLiteral(".bashrc")));
        const auto save = [&mod](const QString& name, const QString& file, const QString& command) {
            return mod.saveProfile({{QStringLiteral("name"), name},
                                    {QStringLiteral("fileName"), file},
                                    {QStringLiteral("command"), command}});
        };
        const QString workFile = QStringLiteral("Work.profile");
        QVERIFY(save(QStringLiteral("Work"), {}, QStringLiteral("one")));
        QVERIFY(!save(QStringLiteral("Work"), {}, QStringLiteral("two"))); // Same name

        // The renamed profile still uses Work.profile.
        QVERIFY(save(QStringLiteral("Home"), workFile, QStringLiteral("one")));
        QVERIFY(save(QStringLiteral("Work"), {}, QStringLiteral("two")));
        QVERIFY(read(dir.filePath(workFile)).contains("Command=one"));
        QVERIFY(read(dir.filePath(QStringLiteral("Work 2.profile"))).contains("Command=two"));

        QVERIFY(mod.duplicateProfile(workFile));
        QVERIFY(mod.duplicateProfile(workFile));
        QCOMPARE(mod.profileCount(), 4);
    }

    void shellFilesAreLeftAsTheyWere() {
        const QTemporaryDir root;
        const QString inputRc = root.filePath(QStringLiteral(".inputrc"));
        const QString bashRc = root.filePath(QStringLiteral(".bashrc"));
        const QByteArray latin1 = "alias caf\xe9='true'\r\n"; // Not valid UTF-8
        QVERIFY(PlasmaQoL::writeWholeFile(bashRc, latin1, nullptr));

        PlasmaQoL::ShellKeybindOptions opts;
        opts.disableBell = true;
        opts.enhancedBashHistory = true;
        QVERIFY(PlasmaQoL::TerminalConfigIO::writeShellKeybinds(inputRc, bashRc, opts));
        QVERIFY(read(bashRc).startsWith(latin1));
        // A new ~/.inputrc replaces the system's file, so it has to include it.
        QVERIFY(read(inputRc).contains("\n$include /etc/inputrc\nset bell-style none\n"));

        QVERIFY(PlasmaQoL::TerminalConfigIO::writeShellKeybinds(inputRc, bashRc, {}));
        QCOMPARE(read(bashRc), latin1);
        QVERIFY(!QFileInfo::exists(inputRc));
    }

  private:
    static QByteArray read(const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_MAIN(TestTerminalKeys)
#include "TestTerminalKeys.moc"
