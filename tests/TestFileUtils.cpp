// SPDX-License-Identifier: GPL-3.0-or-later

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"

using namespace PlasmaQoL;

class TestFileUtils : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void initTestCase() { KLocalizedString::setApplicationDomain(QByteArrayLiteral("plasmaqol")); }

    void acceptsPathsAndUrls() {
        QCOMPARE(localPath(QStringLiteral("file:///home/me/My%20shares.json")),
                 QStringLiteral("/home/me/My shares.json"));
        QCOMPARE(localPath(QStringLiteral(" /home/me/100%25.json ")), QStringLiteral("/home/me/100%25.json"));
        QCOMPARE(localPath(QString()), QString());
    }

    void writesIntoNewFoldersAndThroughLinks() {
        const QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("a/b/file"));
        QVERIFY(writeWholeFile(path, "one", nullptr));

        // People keep their settings in a dotfiles folder and link to them.
        const QString link = dir.filePath(QStringLiteral("link"));
        QVERIFY(QFile::link(path, link));
        QVERIFY(writeWholeFile(link, "two", nullptr));
        QVERIFY(QFileInfo(link).isSymLink());
        QCOMPARE(read(path), "two");
    }

    void reportsWhatCouldNotBeSaved() {
        const QTemporaryDir dir;
        QVERIFY(writeWholeFile(dir.filePath(QStringLiteral("file")), "x", nullptr));
        const QString below = dir.filePath(QStringLiteral("file/settings")); // A file cannot contain another one

        QString error;
        QVERIFY(!writeWholeFile(below, "x", &error));
        QVERIFY2(error.contains(below), qPrintable(error));

        error.clear();
        KConfig config(below, KConfig::SimpleConfig);
        config.group(QStringLiteral("Group")).writeEntry("Key", 1);
        QVERIFY(!saveSettings(config, &error));
        QVERIFY2(error.contains(below), qPrintable(error));
    }

    void installsOnlyWhatChanged() {
        const QTemporaryDir dir;
        const QString source = dir.filePath(QStringLiteral("source"));
        const QString target = dir.filePath(QStringLiteral("target"));
        QVERIFY(writeWholeFile(source + QStringLiteral("/metadata.json"), "{}", nullptr));
        QVERIFY(writeWholeFile(source + QStringLiteral("/ui/main.qml"), "new", nullptr));
        QVERIFY(writeWholeFile(target + QStringLiteral("/metadata.json"), "{}", nullptr));
        QVERIFY(writeWholeFile(target + QStringLiteral("/ui/main.qml"), "old", nullptr));
        QVERIFY(writeWholeFile(target + QStringLiteral("/settings.ini"), "mine", nullptr));
        const QString unchanged = target + QStringLiteral("/metadata.json");
        QVERIFY(QFile::setPermissions(unchanged, QFile::ReadOwner)); // Writing would replace it

        QVERIFY(installFolder(source, target, nullptr));
        QCOMPARE(read(target + QStringLiteral("/ui/main.qml")), "new");
        QCOMPARE(read(target + QStringLiteral("/settings.ini")), "mine");
        QVERIFY(!QFileInfo(unchanged).permission(QFile::WriteOwner));
    }

  private:
    static QByteArray read(const QString& path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
};

QTEST_GUILESS_MAIN(TestFileUtils)
#include "TestFileUtils.moc"
