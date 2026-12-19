// SPDX-License-Identifier: GPL-3.0-or-later

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>

#include "HelperEngine.h"

class TestHelperSmoke : public QObject {
    Q_OBJECT

  private Q_SLOTS:
    void engineExecutesPingAgainstFakeRoot() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());
        const QByteArray tx = QByteArrayLiteral(R"({"version":2,"ops":[{"op":"ping"}]})");
        const auto result = engine.executeTransaction(tx);

        QVERIFY(result.ok);
        QCOMPARE(result.payload.value(QStringLiteral("ok")).toBool(), true);
        const QJsonArray results = result.payload.value(QStringLiteral("results")).toArray();
        QCOMPARE(results.size(), 1);
        QCOMPARE(results.at(0).toObject().value(QStringLiteral("root")).toString(), fakeRoot.path());
    }

    void engineRejectsMalformedAndUnknownTransactions() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());
        const PlasmaQoL::Helper::HelperEngine engine(fakeRoot.path());

        QVERIFY(!engine.executeTransaction(QByteArrayLiteral("not json")).ok);
        QVERIFY(!engine.executeTransaction(QByteArrayLiteral(R"({"version":1,"ops":[{"op":"ping"}]})")).ok);
        QVERIFY(!engine.executeTransaction(QByteArrayLiteral(R"({"version":99,"ops":[{"op":"ping"}]})")).ok);
        QVERIFY(!engine.executeTransaction(QByteArrayLiteral(R"({"version":2,"ops":[]})")).ok);
        QVERIFY(!engine.executeTransaction(QByteArrayLiteral(R"({"version":2,"ops":[{"op":"rm_rf"}]})")).ok);
        QVERIFY(
            !engine
                 .executeTransaction(QByteArrayLiteral(
                     R"({"version":2,"ops":[{"op":"write_unit","unit":"var-mnt-x.mount","content":"[Unit]\nX-PlasmaQoL-Id=1\n"}]})"))
                 .ok);

        const PlasmaQoL::Helper::HelperEngine badRoot(QStringLiteral("/nonexistent/plasmaqol/fake/root"));
        QVERIFY(!badRoot.executeTransaction(QByteArrayLiteral(R"({"version":2,"ops":[{"op":"ping"}]})")).ok);
    }

    void helperBinaryRunsAgainstFakeRootSubprocess() {
        QVERIFY(PlasmaQoL::Helper::HelperEngine::fakeRootSupportEnabled());

        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("PLASMAQOL_ROOT"), fakeRoot.path());
        proc.setProcessEnvironment(env);
        proc.start(QStringLiteral(PLASMAQOL_HELPER_BIN));
        QVERIFY(proc.waitForStarted(5000));

        proc.write(QByteArrayLiteral(R"({"version":2,"ops":[{"op":"ping"}]})"));
        proc.closeWriteChannel();
        QVERIFY(proc.waitForFinished(5000));

        QCOMPARE(proc.exitCode(), 0);
        const QJsonDocument outDoc = QJsonDocument::fromJson(proc.readAllStandardOutput());
        QVERIFY(outDoc.isObject());
        QCOMPARE(outDoc.object().value(QStringLiteral("ok")).toBool(), true);
        QCOMPARE(outDoc.object()
                     .value(QStringLiteral("results"))
                     .toArray()
                     .at(0)
                     .toObject()
                     .value(QStringLiteral("root"))
                     .toString(),
                 fakeRoot.path());
    }

    void helperBinaryReturnsNonZeroOnInvalidOp() {
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());

        QProcess proc;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("PLASMAQOL_ROOT"), fakeRoot.path());
        proc.setProcessEnvironment(env);
        proc.start(QStringLiteral(PLASMAQOL_HELPER_BIN));
        QVERIFY(proc.waitForStarted(5000));

        proc.write(QByteArrayLiteral(R"({"version":2,"ops":[{"op":"unknown_op"}]})"));
        proc.closeWriteChannel();
        QVERIFY(proc.waitForFinished(5000));

        QCOMPARE(proc.exitCode(), 1);
        const QJsonDocument outDoc = QJsonDocument::fromJson(proc.readAllStandardOutput());
        QVERIFY(outDoc.isObject());
        QCOMPARE(outDoc.object().value(QStringLiteral("ok")).toBool(), false);
    }
};

QTEST_MAIN(TestHelperSmoke)
#include "TestHelperSmoke.moc"
