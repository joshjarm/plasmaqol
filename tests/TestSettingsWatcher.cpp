// SPDX-License-Identifier: GPL-3.0-or-later

#include <memory>

#include <QFile>
#include <QSaveFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "SettingsWatcher.h"

namespace {

/// Replace the file, as KConfig and most programs do.
bool save(const QString& path, const QByteArray& text) {
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(text) == text.size() && file.commit();
}

} // namespace

class TestSettingsWatcher : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void init() {
        m_dir = std::make_unique<QTemporaryDir>();
        QVERIFY(m_dir->isValid());
        m_path = m_dir->filePath(QStringLiteral("kwinrc"));
    }

    void reportsEveryReplacement() {
        QVERIFY(save(m_path, "a"));
        PlasmaQoL::SettingsWatcher watcher;
        watcher.setPaths({m_path});
        QSignalSpy changed(&watcher, &PlasmaQoL::SettingsWatcher::changed);

        QVERIFY(save(m_path, "ab"));
        QTRY_COMPARE(changed.count(), 1);
        // The file on disk is a new one now, so it has to be watched again.
        QVERIFY(save(m_path, "abc"));
        QTRY_COMPARE(changed.count(), 2);
    }

    void reportsNewAndRemovedFiles() {
        PlasmaQoL::SettingsWatcher watcher;
        watcher.setPaths({m_path});
        QSignalSpy changed(&watcher, &PlasmaQoL::SettingsWatcher::changed);

        QVERIFY(save(m_path, "a"));
        QTRY_COMPARE(changed.count(), 1);
        QVERIFY(QFile::remove(m_path));
        QTRY_COMPARE(changed.count(), 2);
    }

    void ignoresOtherFiles() {
        QVERIFY(save(m_path, "a"));
        PlasmaQoL::SettingsWatcher watcher;
        watcher.setPaths({m_path});
        QSignalSpy changed(&watcher, &PlasmaQoL::SettingsWatcher::changed);

        QVERIFY(save(m_dir->filePath(QStringLiteral("otherrc")), "a"));
        QTest::qWait(500);
        QCOMPARE(changed.count(), 0);
    }

    void ignoresWhatWasAlreadyRead() {
        QVERIFY(save(m_path, "a"));
        PlasmaQoL::SettingsWatcher watcher;
        watcher.setPaths({m_path});
        QSignalSpy changed(&watcher, &PlasmaQoL::SettingsWatcher::changed);

        QVERIFY(save(m_path, "ab"));
        watcher.markRead();
        QTest::qWait(500);
        QCOMPARE(changed.count(), 0);
    }

  private:
    std::unique_ptr<QTemporaryDir> m_dir;
    QString m_path;
};

QTEST_GUILESS_MAIN(TestSettingsWatcher)
#include "TestSettingsWatcher.moc"
