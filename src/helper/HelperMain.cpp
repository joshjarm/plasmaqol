// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>

#include "HelperEngine.h"

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("plasmaqol-helper"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QFile stdinFile;
    if (!stdinFile.open(stdin, QIODevice::ReadOnly)) {
        return 2;
    }

    constexpr qint64 kMaxStdinBytes = 4LL * 1024LL * 1024LL; // 4 MiB hard cap
    QByteArray input = stdinFile.read(kMaxStdinBytes + 1);
    if (input.size() > kMaxStdinBytes) {
        const QByteArray errPayload =
            QJsonDocument(QJsonObject{
                              {QStringLiteral("ok"), false},
                              {QStringLiteral("version"), PlasmaQoL::Helper::HelperEngine::kProtocolVersion},
                              {QStringLiteral("error"), QStringLiteral("Transaction payload exceeds 4 MiB limit")},
                          })
                .toJson(QJsonDocument::Compact) +
            '\n';
        std::fwrite(errPayload.constData(), 1, static_cast<std::size_t>(errPayload.size()), stdout);
        std::fflush(stdout);
        return 1;
    }

    const QString rootDir = PlasmaQoL::Helper::HelperEngine::resolveRootFromEnvironment();
    const PlasmaQoL::Helper::HelperEngine engine(rootDir);
    const PlasmaQoL::Helper::ExecutionResult result = engine.executeTransaction(input);
    input.fill('\0');

    const QByteArray encoded = QJsonDocument(result.payload).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(encoded.constData(), 1, static_cast<std::size_t>(encoded.size()), stdout);
    std::fflush(stdout);

    return result.ok ? 0 : 1;
}
