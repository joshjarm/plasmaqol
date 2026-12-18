// SPDX-License-Identifier: GPL-3.0-or-later

#include "HelperEngine.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace PlasmaQoL::Helper {

HelperEngine::HelperEngine(const QString& rootDir)
    : m_rootDir(QDir::cleanPath(rootDir.isEmpty() ? QStringLiteral("/") : rootDir)) {}

QString HelperEngine::resolveRootFromEnvironment() {
#ifdef PLASMAQOL_ENABLE_FAKE_ROOT
    const QString envRoot = qEnvironmentVariable("PLASMAQOL_ROOT").trimmed();
    if (!envRoot.isEmpty()) {
        return QDir::cleanPath(envRoot);
    }
#endif
    return QStringLiteral("/");
}

bool HelperEngine::fakeRootSupportEnabled() {
#ifdef PLASMAQOL_ENABLE_FAKE_ROOT
    return true;
#else
    return false;
#endif
}

QJsonObject HelperEngine::makeError(const QString& message) {
    return {
        {QStringLiteral("ok"), false},
        {QStringLiteral("version"), kProtocolVersion},
        {QStringLiteral("error"), message},
    };
}

ExecutionResult HelperEngine::executeTransaction(const QByteArray& rawJson) const {
    const QFileInfo rootInfo(m_rootDir);
    if (!rootInfo.isAbsolute() || !rootInfo.exists() || !rootInfo.isDir()) {
        return {.ok = false, .payload = makeError(QStringLiteral("Invalid root directory: %1").arg(m_rootDir))};
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(rawJson, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return {
            .ok = false,
            .payload = makeError(QStringLiteral("Invalid transaction JSON: %1").arg(parseError.errorString())),
        };
    }

    const QJsonObject rootObj = doc.object();
    const QJsonValue versionVal = rootObj.value(QStringLiteral("version"));
    if (!versionVal.isDouble() || versionVal.toInt(-1) != kProtocolVersion) {
        return {.ok = false, .payload = makeError(QStringLiteral("Unsupported transaction protocol version"))};
    }

    const QJsonValue opsVal = rootObj.value(QStringLiteral("ops"));
    if (!opsVal.isArray()) {
        return {.ok = false, .payload = makeError(QStringLiteral("Transaction must include an 'ops' array"))};
    }

    const QJsonArray ops = opsVal.toArray();
    if (ops.isEmpty()) {
        return {.ok = false, .payload = makeError(QStringLiteral("Transaction 'ops' array must not be empty"))};
    }

    // Phase 1: Validate every operation before executing anything.
    for (int i = 0; i < ops.size(); ++i) {
        if (!ops.at(i).isObject()) {
            return {.ok = false, .payload = makeError(QStringLiteral("Operation %1 is not a JSON object").arg(i))};
        }
        const QString opName = ops.at(i).toObject().value(QStringLiteral("op")).toString();
        if (opName != QLatin1StringView("ping")) {
            return {.ok = false, .payload = makeError(QStringLiteral("Unsupported operation: %1").arg(opName))};
        }
    }

    // Phase 2: Execute validated operations.
    QJsonArray results;
    for (const auto& opVal : ops) {
        const QString opName = opVal.toObject().value(QStringLiteral("op")).toString();
        if (opName == QLatin1StringView("ping")) {
            results.append(QJsonObject{
                {QStringLiteral("op"), QStringLiteral("ping")},
                {QStringLiteral("status"), QStringLiteral("ok")},
                {QStringLiteral("root"), m_rootDir},
                {QStringLiteral("fakeRootEnabled"), fakeRootSupportEnabled()},
            });
        }
    }

    return {
        .ok = true,
        .payload =
            QJsonObject{
                {QStringLiteral("ok"), true},
                {QStringLiteral("version"), kProtocolVersion},
                {QStringLiteral("results"), results},
            },
    };
}

} // namespace PlasmaQoL::Helper
