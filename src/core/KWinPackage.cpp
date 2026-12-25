// SPDX-License-Identifier: GPL-3.0-or-later

#include "KWinPackage.h"

#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

#include "FileUtils.h"

namespace PlasmaQoL {

bool KWinPackage::install(const QString& baseDir, const QByteArray& code, QString* errorOut) const {
    if (baseDir.isEmpty()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("No folder for KWin packages configured.");
        }
        return false;
    }

    const bool isQml = mainFile.endsWith(QLatin1StringView(".qml"));
    const QJsonObject metadata{
        {QStringLiteral("KPackageStructure"), QStringLiteral("KWin/Script")},
        {QStringLiteral("X-Plasma-API"), isQml ? QStringLiteral("declarativescript") : QStringLiteral("javascript")},
        {QStringLiteral("X-Plasma-MainScript"), mainFile},
        {QStringLiteral("KPlugin"),
         QJsonObject{
             {QStringLiteral("Id"), id},
             {QStringLiteral("Name"), name},
             {QStringLiteral("Description"), description},
             {QStringLiteral("Version"), QStringLiteral("1.0")},
             {QStringLiteral("License"), QStringLiteral("GPL-3.0-or-later")},
         }},
    };

    const QDir root(QDir(baseDir).filePath(id));
    return writeWholeFile(root.filePath(QStringLiteral("contents/") + mainFile), code, errorOut) &&
           writeWholeFile(root.filePath(QStringLiteral("metadata.json")), QJsonDocument(metadata).toJson(), errorOut);
}

bool KWinPackage::setEnabled(const QString& kwinRcPath, bool enabled, QString* errorOut) const {
    if (kwinRcPath.isEmpty()) {
        return true;
    }
    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    cfg.group(QStringLiteral("Plugins")).writeEntry(id + QStringLiteral("Enabled"), enabled);
    return saveSettings(cfg, errorOut);
}

} // namespace PlasmaQoL
