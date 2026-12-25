// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

#include <QCoreApplication>
#include <QJsonDocument>

#include "HelperEngine.h"

namespace {

using PlasmaQoL::Helper::ExecutionResult;
using PlasmaQoL::Helper::HelperEngine;

ExecutionResult readAndExecute(QByteArray& input) {
    constexpr qsizetype kMaxStdinBytes = 4LL * 1024 * 1024;
    constexpr qsizetype kChunkBytes = 64LL * 1024;

    // A short pipe read is not EOF. At the limit, probe for just one more byte.
    while (input.size() <= kMaxStdinBytes) {
        const auto offset = input.size();
        const auto chunk = std::min(kChunkBytes, kMaxStdinBytes + 1 - offset);
        input.resize(offset + chunk);
        ssize_t count;
        do {
            count = ::read(STDIN_FILENO, input.data() + offset, static_cast<std::size_t>(chunk));
        } while (count < 0 && errno == EINTR);
        if (count < 0) {
            input.resize(offset);
            break;
        }
        input.resize(offset + count);
        if (count == 0) {
            const HelperEngine engine(HelperEngine::resolveRootFromEnvironment());
            return engine.executeTransaction(input);
        }
    }

    return {.ok = false,
            .payload = {{QStringLiteral("ok"), false},
                        {QStringLiteral("version"), HelperEngine::kProtocolVersion},
                        {QStringLiteral("error"), input.size() > kMaxStdinBytes
                                                      ? QStringLiteral("Transaction payload exceeds 4 MiB limit")
                                                      : QStringLiteral("Failed to read transaction")}}};
}

} // namespace

int main(int argc, char* argv[]) {
    // Files that the application must read would be closed to it under a stricter umask of the user
    ::umask(022);
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("plasmaqol-helper"));
    QCoreApplication::setApplicationVersion(QStringLiteral(PLASMAQOL_VERSION));

    QByteArray input;
    const auto result = readAndExecute(input);
    input.fill('\0');

    const QByteArray encoded = QJsonDocument(result.payload).toJson(QJsonDocument::Compact) + '\n';
    std::fwrite(encoded.constData(), 1, static_cast<std::size_t>(encoded.size()), stdout);
    std::fflush(stdout);

    return result.ok ? 0 : 1;
}
