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

    void helperBinaryHonorsBuildMode() {
        const bool fakeRootEnabled = PlasmaQoL::Helper::HelperEngine::fakeRootSupportEnabled();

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
        const auto ping = outDoc.object().value(QStringLiteral("results")).toArray().at(0).toObject();
        QCOMPARE(ping.value(QStringLiteral("fakeRootEnabled")), QJsonValue(fakeRootEnabled));
        QCOMPARE(ping.value(QStringLiteral("root")).toString(),
                 fakeRootEnabled ? fakeRoot.path() : QStringLiteral("/"));
    }

    void pipedTransaction_data() {
        QTest::addColumn<int>("size");
        QTest::addColumn<bool>("accepted");
        QTest::newRow("multiple reads") << 128 * 1024 << true;
        QTest::newRow("exact limit") << 4 * 1024 * 1024 << true;
        QTest::newRow("one byte over") << 4 * 1024 * 1024 + 1 << false;
    }

    void pipedTransaction() {
        QFETCH(int, size);
        QFETCH(bool, accepted);
        QTemporaryDir fakeRoot;
        QVERIFY(fakeRoot.isValid());
        QProcess proc;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("PLASMAQOL_ROOT"), fakeRoot.path());
        proc.setProcessEnvironment(env);
        proc.start(QStringLiteral(PLASMAQOL_HELPER_BIN));
        QVERIFY(proc.waitForStarted());

        const QByteArray prefix = QByteArrayLiteral(R"({"version":2,"description":")");
        const QByteArray suffix = QByteArrayLiteral(R"(","ops":[{"op":"ping"}]})");
        const QByteArray request = prefix + QByteArray(size - prefix.size() - suffix.size(), 'x') + suffix;
        QCOMPARE(proc.write(request), size);
        proc.closeWriteChannel();
        QVERIFY(proc.waitForFinished());
        QCOMPARE(proc.exitStatus(), QProcess::NormalExit);
        QCOMPARE(proc.exitCode(), accepted ? 0 : 1);
        const auto reply = QJsonDocument::fromJson(proc.readAllStandardOutput()).object();
        QCOMPARE(reply.value(QStringLiteral("ok")), QJsonValue(accepted));
        if (!accepted) {
            QVERIFY(reply.value(QStringLiteral("error")).toString().contains(QStringLiteral("4 MiB")));
        }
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
