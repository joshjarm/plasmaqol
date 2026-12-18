// SPDX-License-Identifier: GPL-3.0-or-later

#include "SystemdEscape.h"

#include <QByteArray>
#include <QDir>

namespace PlasmaQoL {

namespace {
bool isUnescapedUnitChar(unsigned char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == ':' ||
           ch == '.';
}

void appendHexEscaped(QString& out, unsigned char byte) {
    static constexpr char kHex[] = "0123456789abcdef";
    const auto val = static_cast<unsigned int>(byte);
    out.append(QStringLiteral("\\x"));
    out.append(QLatin1Char(kHex[(val >> 4U) & 0x0FU]));
    out.append(QLatin1Char(kHex[val & 0x0FU]));
}
} // namespace

QString systemdEscapePath(const QString& path) {
    QString cleaned = QDir::cleanPath(path.trimmed());
    while (cleaned.startsWith(QLatin1Char('/'))) {
        cleaned.remove(0, 1);
    }
    while (cleaned.endsWith(QLatin1Char('/'))) {
        cleaned.chop(1);
    }

    if (cleaned.isEmpty()) {
        return QStringLiteral("-");
    }

    const QByteArray utf8 = cleaned.toUtf8();
    QString result;
    result.reserve(utf8.size() * 2);

    for (qsizetype i = 0; i < utf8.size(); ++i) {
        const auto ch = static_cast<unsigned char>(utf8.at(i));
        if (ch == '/') {
            result.append(QLatin1Char('-'));
        } else if (i == 0 && ch == '.') {
            appendHexEscaped(result, ch);
        } else if (isUnescapedUnitChar(ch)) {
            result.append(QLatin1Char(static_cast<char>(ch)));
        } else {
            appendHexEscaped(result, ch);
        }
    }

    return result;
}

QString systemdUnitName(const QString& mountPoint, const QString& suffix) {
    return systemdEscapePath(mountPoint) + QLatin1Char('.') + suffix;
}

QString systemdEscapeSpecifiers(const QString& value) {
    QString escaped = value;
    escaped.replace(QLatin1Char('%'), QStringLiteral("%%"));
    return escaped;
}

} // namespace PlasmaQoL
