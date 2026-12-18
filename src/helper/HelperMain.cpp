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

    const QByteArray input = stdinFile.readAll();
    const QString rootDir = PlasmaQoL::Helper::HelperEngine::resolveRootFromEnvironment();
    const PlasmaQoL::Helper::HelperEngine engine(rootDir);
    const PlasmaQoL::Helper::ExecutionResult result = engine.executeTransaction(input);

    const QByteArray encoded = QJsonDocument(result.payload).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(encoded.constData(), 1, static_cast<std::size_t>(encoded.size()), stdout);
    std::fflush(stdout);

    return result.ok ? 0 : 1;
}
