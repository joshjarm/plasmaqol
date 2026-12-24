// SPDX-License-Identifier: GPL-3.0-or-later

#include "OverviewEffect.h"

#include <algorithm>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedString>

namespace PlasmaQoL {

namespace {

constexpr int kElectricNone = 9; // KWin's number for "no screen edge"

void setError(QString* errorOut, const QString& message) {
    if (errorOut != nullptr) {
        *errorOut = message;
    }
}

QString sourceRoot() {
    return QStringLiteral(":/plasmaqol/overview");
}

QString effectRoot(const QString& kwinEffectsDir) {
    return QDir(kwinEffectsDir).filePath(QString::fromLatin1(OverviewEffect::kPluginId));
}

QStringList sourceFiles() {
    QStringList out;
    QDirIterator it(sourceRoot(), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        out.append(it.next().mid(sourceRoot().size() + 1));
    }
    out.sort();
    return out;
}

QByteArray readAll(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString settingsGroup() {
    return QStringLiteral("Effect-") + QString::fromLatin1(OverviewEffect::kPluginId);
}

QString enabledKey() {
    return QString::fromLatin1(OverviewEffect::kPluginId) + QStringLiteral("Enabled");
}

void pickOne(QString& target, const QVariant& value, const QStringList& allowed) {
    if (allowed.contains(value.toString())) {
        target = value.toString();
    }
}

void pickNumber(int& target, const QVariant& value, int min, int max) {
    bool ok = false;
    const int number = value.toInt(&ok);
    if (ok) {
        target = std::clamp(number, min, max);
    }
}

void pickFlag(bool& target, const QVariant& value) {
    if (value.canConvert<bool>()) {
        target = value.toBool();
    }
}

} // namespace

QVariantMap OverviewSettings::toVariantMap() const {
    return {
        {QStringLiteral("barEdge"), barEdge},       {QStringLiteral("barSize"), barSize},
        {QStringLiteral("scope"), scope},           {QStringLiteral("allMonitors"), allMonitors},
        {QStringLiteral("groupBy"), groupBy},       {QStringLiteral("gap"), gap},
        {QStringLiteral("background"), background}, {QStringLiteral("showTitles"), showTitles},
        {QStringLiteral("showSearch"), showSearch}, {QStringLiteral("showNumbers"), showNumbers},
        {QStringLiteral("largeIcons"), largeIcons}, {QStringLiteral("ignoreMinimized"), ignoreMinimized},
        {QStringLiteral("screenEdge"), screenEdge},
    };
}

OverviewSettings OverviewSettings::with(const QVariantMap& changes) const {
    OverviewSettings out = *this;
    pickOne(out.barEdge, changes.value(QStringLiteral("barEdge")),
            {QStringLiteral("top"), QStringLiteral("bottom"), QStringLiteral("left"), QStringLiteral("right"),
             QStringLiteral("off")});
    pickNumber(out.barSize, changes.value(QStringLiteral("barSize")), 100, 320);
    pickOne(out.scope, changes.value(QStringLiteral("scope")), {QStringLiteral("all"), QStringLiteral("current")});
    pickFlag(out.allMonitors, changes.value(QStringLiteral("allMonitors")));
    pickOne(out.groupBy, changes.value(QStringLiteral("groupBy")), {QStringLiteral("desktop"), QStringLiteral("app")});
    pickNumber(out.gap, changes.value(QStringLiteral("gap")), 4, 80);
    pickOne(out.background, changes.value(QStringLiteral("background")),
            {QStringLiteral("blur"), QStringLiteral("dim"), QStringLiteral("plain")});
    pickFlag(out.showTitles, changes.value(QStringLiteral("showTitles")));
    pickFlag(out.showSearch, changes.value(QStringLiteral("showSearch")));
    pickFlag(out.showNumbers, changes.value(QStringLiteral("showNumbers")));
    pickFlag(out.largeIcons, changes.value(QStringLiteral("largeIcons")));
    pickFlag(out.ignoreMinimized, changes.value(QStringLiteral("ignoreMinimized")));
    pickNumber(out.screenEdge, changes.value(QStringLiteral("screenEdge")), -1, 7);
    return out;
}

bool OverviewEffect::install(const QString& kwinEffectsDir, QString* errorOut) {
    if (kwinEffectsDir.isEmpty()) {
        setError(errorOut, i18n("No KWin effects directory configured."));
        return false;
    }
    const QDir root(effectRoot(kwinEffectsDir));
    const QStringList files = sourceFiles();
    for (const QString& name : files) {
        const QString path = root.filePath(name);
        const QByteArray content = readAll(sourceRoot() + QLatin1Char('/') + name);
        QSaveFile file(path);
        if (!QDir().mkpath(QFileInfo(path).path()) || !file.open(QIODevice::WriteOnly) ||
            file.write(content) != content.size() || !file.commit()) {
            setError(errorOut, i18n("Could not write %1: %2", path, file.errorString()));
            return false;
        }
    }
    return !files.isEmpty();
}

bool OverviewEffect::isInstalled(const QString& kwinEffectsDir) {
    return QFileInfo::exists(QDir(effectRoot(kwinEffectsDir)).filePath(QStringLiteral("metadata.json")));
}

bool OverviewEffect::isUpToDate(const QString& kwinEffectsDir) {
    const QDir root(effectRoot(kwinEffectsDir));
    return std::ranges::all_of(sourceFiles(), [&root](const QString& name) {
        return readAll(root.filePath(name)) == readAll(sourceRoot() + QLatin1Char('/') + name);
    });
}

bool OverviewEffect::isEnabled(const QString& kwinRcPath) {
    const KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    return cfg.group(QStringLiteral("Plugins")).readEntry(enabledKey(), false);
}

OverviewSettings OverviewEffect::readSettings(const QString& kwinRcPath) {
    const KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    const KConfigGroup group = cfg.group(settingsGroup());
    QVariantMap saved;
    const auto entries = group.entryMap();
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        const QString key = it.key() == QLatin1StringView("BorderActivate")
                                ? QStringLiteral("screenEdge")
                                : it.key().left(1).toLower() + it.key().mid(1);
        saved.insert(key, it.value());
    }
    return OverviewSettings().with(saved);
}

bool OverviewEffect::writeSettings(const QString& kwinRcPath, const OverviewSettings& settings, QString* errorOut) {
    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    KConfigGroup group = cfg.group(settingsGroup());
    const QVariantMap values = settings.toVariantMap();
    for (auto it = values.begin(); it != values.end(); ++it) {
        if (it.key() != QLatin1StringView("screenEdge")) {
            group.writeEntry(it.key().left(1).toUpper() + it.key().mid(1), it.value());
        }
    }
    if (settings.screenEdge >= 0) {
        group.writeEntry("BorderActivate", settings.screenEdge);
    } else {
        group.deleteEntry("BorderActivate");
    }
    if (!cfg.sync()) {
        setError(errorOut, i18n("Could not write overview settings to %1.", kwinRcPath));
        return false;
    }
    return true;
}

bool OverviewEffect::writeEnabled(const QString& kwinRcPath, bool enabled, const PlasmaOverviewTriggers& plasma,
                                  QString* errorOut) {
    KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    cfg.group(QStringLiteral("Plugins")).writeEntry(enabledKey(), enabled);
    KConfigGroup overview = cfg.group(QStringLiteral("Effect-overview"));
    if (enabled) {
        overview.writeEntry("BorderActivate", kElectricNone);
    } else if (plasma.screenEdge.isNull()) {
        overview.deleteEntry("BorderActivate");
    } else {
        overview.writeEntry("BorderActivate", plasma.screenEdge);
    }
    if (!cfg.sync()) {
        setError(errorOut, i18n("Could not write overview settings to %1.", kwinRcPath));
        return false;
    }
    return true;
}

QString OverviewEffect::readPlasmaScreenEdge(const QString& kwinRcPath) {
    const KConfig cfg(kwinRcPath, KConfig::SimpleConfig);
    const KConfigGroup group = cfg.group(QStringLiteral("Effect-overview"));
    return group.hasKey("BorderActivate") ? group.readEntry("BorderActivate", QString()) : QString();
}

int OverviewEffect::screenEdgeFromPlasma(const QString& raw) {
    if (raw.isNull()) {
        return 7;
    }
    bool ok = false;
    const int edge = raw.section(QLatin1Char(','), 0, 0).toInt(&ok);
    return ok && edge >= 0 && edge <= 7 ? edge : -1;
}

PlasmaOverviewTriggers OverviewEffect::loadTriggers(const QString& path) {
    const QJsonObject obj = QJsonDocument::fromJson(readAll(path)).object();
    PlasmaOverviewTriggers out;
    if (obj.value(QStringLiteral("plasmaKeys")).isArray()) {
        out.keys.clear();
        const QJsonArray keys = obj.value(QStringLiteral("plasmaKeys")).toArray();
        for (const auto& key : keys) {
            out.keys.append(key.toString());
        }
    }
    if (obj.value(QStringLiteral("plasmaScreenEdge")).isString()) {
        out.screenEdge = obj.value(QStringLiteral("plasmaScreenEdge")).toString();
    }
    return out;
}

PlasmaOverviewTriggers OverviewEffect::withHeldTriggers(PlasmaOverviewTriggers current, const QString& path) {
    if (!QFileInfo::exists(path)) {
        return current;
    }
    const PlasmaOverviewTriggers held = loadTriggers(path);
    if (current.keys.isEmpty()) {
        current.keys = held.keys;
    }
    if (current.screenEdge == QString::number(kElectricNone)) {
        current.screenEdge = held.screenEdge;
    }
    return current;
}

bool OverviewEffect::saveTriggers(const QString& path, const PlasmaOverviewTriggers& triggers, QString* errorOut) {
    QJsonObject obj{
        {QStringLiteral("schemaVersion"), 1},
        {QStringLiteral("plasmaKeys"), QJsonArray::fromStringList(triggers.keys)},
    };
    if (!triggers.screenEdge.isNull()) {
        obj.insert(QStringLiteral("plasmaScreenEdge"), triggers.screenEdge);
    }
    const QByteArray bytes = QJsonDocument(obj).toJson();
    QSaveFile file(path);
    if (!QDir().mkpath(QFileInfo(path).path()) || !file.open(QIODevice::WriteOnly) ||
        file.write(bytes) != bytes.size() || !file.commit()) {
        setError(errorOut, i18n("Could not write %1: %2", path, file.errorString()));
        return false;
    }
    return true;
}

} // namespace PlasmaQoL
