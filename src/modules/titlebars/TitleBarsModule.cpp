// SPDX-License-Identifier: GPL-3.0-or-later

#include "TitleBarsModule.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <KLocalizedString>

#include "ModuleRegistry.h"

namespace PlasmaQoL {

namespace {

QString normalizeLocalPath(const QString& pathOrUrl) {
    QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith(QLatin1StringView("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

QString generateRuleId() {
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

} // namespace

TitleBarsModule::TitleBarsModule(ModuleRegistry* registry, QString kwinRulesPath, QString kwinRcPath,
                                 QString breezeRcPath, bool useDbus, QObject* parent)
    : QObject(parent), m_registry(registry), m_kwinRulesPath(std::move(kwinRulesPath)),
      m_kwinRcPath(std::move(kwinRcPath)), m_breezeRcPath(std::move(breezeRcPath)), m_useDbus(useDbus), m_model(this) {
    const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (m_kwinRulesPath.isEmpty()) {
        m_kwinRulesPath = QDir(cfgDir).filePath(QStringLiteral("kwinrulesrc"));
    }
    if (m_kwinRcPath.isEmpty()) {
        m_kwinRcPath = QDir(cfgDir).filePath(QStringLiteral("kwinrc"));
    }
    if (m_breezeRcPath.isEmpty()) {
        m_breezeRcPath = QDir(cfgDir).filePath(QStringLiteral("breezerc"));
    }

    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(200);
    connect(&m_reloadTimer, &QTimer::timeout, this, &TitleBarsModule::refresh);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfigFiles();
        m_reloadTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchConfigFiles();
        m_reloadTimer.start();
    });

    watchConfigFiles();
    refresh();
}

void TitleBarsModule::watchConfigFiles() {
    const QStringList paths = {m_kwinRulesPath, m_kwinRcPath, m_breezeRcPath};
    for (const QString& path : paths) {
        const QFileInfo info(path);
        const QString parentDir = info.absolutePath();
        if (!parentDir.isEmpty() && QDir(parentDir).exists() && !m_watcher.directories().contains(parentDir)) {
            m_watcher.addPath(parentDir);
        }
        if (info.exists() && !m_watcher.files().contains(path)) {
            m_watcher.addPath(path);
        }
    }
}

void TitleBarsModule::setFilterMode(const QString& mode) {
    if (m_filterMode == mode) {
        return;
    }
    m_filterMode = mode;
    applyFilters();
    Q_EMIT filterChanged();
}

void TitleBarsModule::setSearchQuery(const QString& query) {
    if (m_searchQuery == query) {
        return;
    }
    m_searchQuery = query;
    applyFilters();
    Q_EMIT filterChanged();
}

void TitleBarsModule::setBorderlessMaximized(bool enabled) {
    if (m_globalSettings.borderlessMaximized == enabled) {
        return;
    }
    m_globalSettings.borderlessMaximized = enabled;
    saveGlobalSettingsAndReload(enabled ? i18n("Maximized windows will now hide their title bars.")
                                        : i18n("Maximized windows will keep their title bars."));
}

void TitleBarsModule::setBorderSize(const QString& size) {
    const QString clean = TitleBarConfigIO::sanitizeBorderSize(size);
    if (m_globalSettings.borderSize == clean && !m_globalSettings.borderSizeAuto) {
        return;
    }
    m_globalSettings.borderSize = clean;
    m_globalSettings.borderSizeAuto = false;
    saveGlobalSettingsAndReload(i18n("Updated window border size to %1.", clean));
}

void TitleBarsModule::setTitleAlignment(const QString& alignment) {
    const QString clean = TitleBarConfigIO::sanitizeTitleAlignment(alignment);
    if (m_globalSettings.titleAlignment == clean) {
        return;
    }
    m_globalSettings.titleAlignment = clean;
    saveGlobalSettingsAndReload(i18n("Updated Breeze title bar alignment."));
}

void TitleBarsModule::setButtonSize(const QString& size) {
    const QString clean = TitleBarConfigIO::sanitizeButtonSize(size);
    if (m_globalSettings.buttonSize == clean) {
        return;
    }
    m_globalSettings.buttonSize = clean;
    saveGlobalSettingsAndReload(i18n("Updated Breeze title bar button size."));
}

void TitleBarsModule::setDrawBorderOnMaximized(bool enabled) {
    if (m_globalSettings.drawBorderOnMaximized == enabled) {
        return;
    }
    m_globalSettings.drawBorderOnMaximized = enabled;
    saveGlobalSettingsAndReload(enabled ? i18n("Enabled Breeze border on maximized windows.")
                                        : i18n("Disabled Breeze border on maximized windows."));
}

void TitleBarsModule::setDrawBackgroundGradient(bool enabled) {
    if (m_globalSettings.drawBackgroundGradient == enabled) {
        return;
    }
    m_globalSettings.drawBackgroundGradient = enabled;
    saveGlobalSettingsAndReload(enabled ? i18n("Enabled Breeze title bar background gradient.")
                                        : i18n("Disabled Breeze title bar background gradient."));
}

QVariantList TitleBarsModule::borderSizeChoices() const {
    return {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("None")}, {QStringLiteral("label"), i18n("No Borders")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("NoSides")},
                    {QStringLiteral("label"), i18n("No Side Borders")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("Tiny")}, {QStringLiteral("label"), i18n("Tiny")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("Normal")}, {QStringLiteral("label"), i18n("Normal")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("Large")}, {QStringLiteral("label"), i18n("Large")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("VeryLarge")}, {QStringLiteral("label"), i18n("Very Large")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("Huge")}, {QStringLiteral("label"), i18n("Huge")}},
    };
}

QVariantList TitleBarsModule::titleAlignmentChoices() const {
    return {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("AlignLeft")}, {QStringLiteral("label"), i18n("Left")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("AlignCenter")},
                    {QStringLiteral("label"), i18n("Center (between buttons)")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("AlignCenterFullWidth")},
                    {QStringLiteral("label"), i18n("Center (full width)")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("AlignRight")}, {QStringLiteral("label"), i18n("Right")}},
    };
}

QVariantList TitleBarsModule::buttonSizeChoices() const {
    return {
        QVariantMap{{QStringLiteral("id"), QStringLiteral("ButtonTiny")}, {QStringLiteral("label"), i18n("Tiny")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("ButtonSmall")}, {QStringLiteral("label"), i18n("Small")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("ButtonDefault")}, {QStringLiteral("label"), i18n("Normal")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("ButtonLarge")}, {QStringLiteral("label"), i18n("Large")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("ButtonVeryLarge")},
                    {QStringLiteral("label"), i18n("Very Large")}},
    };
}

void TitleBarsModule::refresh() {
    m_globalSettings = TitleBarConfigIO::readGlobalSettings(m_kwinRcPath, m_breezeRcPath);
    m_allRules = TitleBarConfigIO::readRules(m_kwinRulesPath);

    int titleBarCnt = 0;
    int borderlessCnt = 0;
    for (const TitleBarRule& rule : m_allRules) {
        if (rule.isTitleBarRelated()) {
            ++titleBarCnt;
        }
        if (rule.isBorderless()) {
            ++borderlessCnt;
        }
    }
    m_titleBarCount = titleBarCnt;
    m_borderlessCount = borderlessCnt;

    m_colorSchemeChoices.clear();
    m_colorSchemeChoices.append(QVariantMap{
        {QStringLiteral("id"), QString()},
        {QStringLiteral("label"), i18n("Follow system theme (unchanged)")},
    });
    for (const QString& scheme : TitleBarConfigIO::discoverColorSchemes()) {
        m_colorSchemeChoices.append(QVariantMap{
            {QStringLiteral("id"), scheme},
            {QStringLiteral("label"), scheme},
        });
    }

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("title-bars"), m_titleBarCount);
    }

    applyFilters();
    Q_EMIT globalSettingsChanged();
    Q_EMIT countsChanged();
}

void TitleBarsModule::applyFilters() {
    m_model.setFilteredRules(m_allRules, m_filterMode, m_searchQuery);
}

bool TitleBarsModule::saveGlobalSettingsAndReload(const QString& confirmationMessage) {
    QString err;
    if (!TitleBarConfigIO::writeGlobalSettings(m_kwinRcPath, m_breezeRcPath, m_globalSettings, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        refresh();
        return false;
    }

    QString dbusErr;
    if (m_useDbus && !reconfigureKWin(&dbusErr)) {
        Q_EMIT statusBannerRequested(i18n("Saved settings, but KWin reload reported: %1", dbusErr), true);
    } else {
        Q_EMIT statusBannerRequested(confirmationMessage, false);
    }
    Q_EMIT globalSettingsChanged();
    return true;
}

bool TitleBarsModule::reconfigureKWin(QString* errorOut) const {
    if (!m_useDbus) {
        return true;
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        if (errorOut != nullptr) {
            *errorOut = i18n("Session D-Bus is not connected.");
        }
        return false;
    }

    const QDBusMessage msg =
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
                                       QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure"));
    if (!bus.send(msg)) {
        if (errorOut != nullptr) {
            *errorOut = bus.lastError().message();
        }
        return false;
    }
    return true;
}

const TitleBarRule* TitleBarsModule::findRule(const QString& ruleId) const {
    for (const TitleBarRule& rule : m_allRules) {
        if (rule.id == ruleId) {
            return &rule;
        }
    }
    return nullptr;
}

bool TitleBarsModule::saveRule(const QVariantMap& ruleData) {
    TitleBarRule rule;
    const QString incomingId = ruleData.value(QStringLiteral("ruleId")).toString().trimmed();
    const bool isEdit = !incomingId.isEmpty() && findRule(incomingId) != nullptr;

    if (isEdit) {
        rule = *findRule(incomingId);
    } else {
        rule.id = incomingId.isEmpty() ? generateRuleId() : incomingId;
    }

    rule.description = ruleData.value(QStringLiteral("description"), rule.description).toString().trimmed();
    rule.wmClass = ruleData.value(QStringLiteral("wmClass"), rule.wmClass).toString().trimmed();
    rule.wmClassMatch = ruleData.value(QStringLiteral("wmClassMatch"), rule.wmClassMatch).toInt();
    rule.wmClassComplete = ruleData.value(QStringLiteral("wmClassComplete"), rule.wmClassComplete).toBool();
    rule.title = ruleData.value(QStringLiteral("title"), rule.title).toString().trimmed();
    rule.titleMatch = ruleData.value(QStringLiteral("titleMatch"), rule.titleMatch).toInt();
    rule.windowTypes = ruleData.value(QStringLiteral("windowTypes"), rule.windowTypes).toInt();

    rule.noBorderRule = ruleData.value(QStringLiteral("noBorderRule"), rule.noBorderRule).toInt();
    rule.noBorder = ruleData.value(QStringLiteral("noBorder"), rule.noBorder).toBool();

    rule.decoColorRule = ruleData.value(QStringLiteral("decoColorRule"), rule.decoColorRule).toInt();
    rule.decoColor = ruleData.value(QStringLiteral("decoColor"), rule.decoColor).toString().trimmed();

    rule.aboveRule = ruleData.value(QStringLiteral("aboveRule"), rule.aboveRule).toInt();
    rule.above = ruleData.value(QStringLiteral("above"), rule.above).toBool();

    rule.skipTaskbarRule = ruleData.value(QStringLiteral("skipTaskbarRule"), rule.skipTaskbarRule).toInt();
    rule.skipTaskbar = ruleData.value(QStringLiteral("skipTaskbar"), rule.skipTaskbar).toBool();

    rule.opacityActiveRule = ruleData.value(QStringLiteral("opacityActiveRule"), rule.opacityActiveRule).toInt();
    rule.opacityActive = ruleData.value(QStringLiteral("opacityActive"), rule.opacityActive).toInt();

    rule.opacityInactiveRule = ruleData.value(QStringLiteral("opacityInactiveRule"), rule.opacityInactiveRule).toInt();
    rule.opacityInactive = ruleData.value(QStringLiteral("opacityInactive"), rule.opacityInactive).toInt();

    rule.blockCompositingRule =
        ruleData.value(QStringLiteral("blockCompositingRule"), rule.blockCompositingRule).toInt();
    rule.blockCompositing = ruleData.value(QStringLiteral("blockCompositing"), rule.blockCompositing).toBool();

    rule.fullscreenRule = ruleData.value(QStringLiteral("fullscreenRule"), rule.fullscreenRule).toInt();
    rule.fullscreen = ruleData.value(QStringLiteral("fullscreen"), rule.fullscreen).toBool();

    rule.maximizeRule = ruleData.value(QStringLiteral("maximizeRule"), rule.maximizeRule).toInt();
    rule.maximize = ruleData.value(QStringLiteral("maximize"), rule.maximize).toBool();

    if (rule.description.isEmpty() && !rule.wmClass.isEmpty()) {
        rule.description = i18n("Title bar rule for %1", rule.wmClass);
    }

    QString err;
    if (!TitleBarConfigIO::upsertRule(m_kwinRulesPath, rule, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reconfigureKWin();
    Q_EMIT statusBannerRequested(isEdit ? i18n("Updated rule \"%1\" and reloaded KWin.", rule.description)
                                        : i18n("Added rule \"%1\" and reloaded KWin.", rule.description),
                                 false);
    refresh();
    return true;
}

bool TitleBarsModule::toggleNoBorder(const QString& ruleId) {
    const TitleBarRule* existing = findRule(ruleId);
    if (existing == nullptr) {
        return false;
    }

    TitleBarRule updated = *existing;
    if (updated.noBorderRule == 0) {
        updated.noBorderRule = 2;
        updated.noBorder = true;
    } else {
        updated.noBorder = !updated.noBorder;
    }

    QString err;
    if (!TitleBarConfigIO::upsertRule(m_kwinRulesPath, updated, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reconfigureKWin();
    Q_EMIT statusBannerRequested(updated.noBorder ? i18n("Hid title bar for \"%1\".", updated.description)
                                                  : i18n("Restored native title bar for \"%1\".", updated.description),
                                 false);
    refresh();
    return true;
}

bool TitleBarsModule::duplicateRule(const QString& ruleId) {
    const TitleBarRule* existing = findRule(ruleId);
    if (existing == nullptr) {
        return false;
    }

    TitleBarRule copy = *existing;
    copy.id = generateRuleId();
    copy.description = i18n("%1 (copy)", existing->description);

    QString err;
    if (!TitleBarConfigIO::upsertRule(m_kwinRulesPath, copy, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reconfigureKWin();
    Q_EMIT statusBannerRequested(i18n("Duplicated rule \"%1\".", existing->description), false);
    refresh();
    return true;
}

bool TitleBarsModule::deleteRule(const QString& ruleId) {
    const TitleBarRule* existing = findRule(ruleId);
    const QString label = existing != nullptr ? existing->description : ruleId;

    QString err;
    if (!TitleBarConfigIO::deleteRule(m_kwinRulesPath, ruleId, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reconfigureKWin();
    Q_EMIT statusBannerRequested(i18n("Removed rule \"%1\" and reloaded KWin.", label), false);
    refresh();
    return true;
}

void TitleBarsModule::pickWindow() {
    if (!m_useDbus) {
        Q_EMIT statusBannerRequested(i18n("Window picking requires an active KWin session."), true);
        return;
    }
    if (m_pickingWindow) {
        return;
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        Q_EMIT statusBannerRequested(i18n("Session D-Bus is not connected."), true);
        return;
    }

    m_pickingWindow = true;
    Q_EMIT pickingWindowChanged();

    const QDBusMessage msg =
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
                                       QStringLiteral("org.kde.KWin"), QStringLiteral("queryWindowInfo"));
    const QDBusPendingCall call = bus.asyncCall(msg, 30000);
    auto* watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        m_pickingWindow = false;
        Q_EMIT pickingWindowChanged();

        const QDBusPendingReply<QVariantMap> reply = *w;
        w->deleteLater();
        if (reply.isError()) {
            Q_EMIT statusBannerRequested(i18n("Window pick cancelled or failed: %1", reply.error().message()), true);
            return;
        }

        const QVariantMap raw = reply.value();
        const QString wmClass = raw.value(QStringLiteral("resourceClass")).toString().trimmed();
        const QString caption = raw.value(QStringLiteral("caption")).toString().trimmed();
        const QString desktopFile = raw.value(QStringLiteral("desktopFile")).toString().trimmed();
        if (wmClass.isEmpty() && caption.isEmpty()) {
            return;
        }

        Q_EMIT windowPicked(QVariantMap{
            {QStringLiteral("wmClass"), wmClass},
            {QStringLiteral("title"), caption},
            {QStringLiteral("desktopFile"), desktopFile},
            {QStringLiteral("description"), !wmClass.isEmpty() ? i18n("Title bar rule for %1", wmClass) : caption},
        });
    });
}

QVariantMap TitleBarsModule::exportToFile(const QString& filePathOrUrl) const {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    const QByteArray payload = TitleBarConfigIO::exportToJson(m_globalSettings, m_allRules);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not write export file: %1", f.errorString())}};
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), path},
        {QStringLiteral("count"), static_cast<int>(m_allRules.size())},
    };
}

QVariantMap TitleBarsModule::importFromFile(const QString& filePathOrUrl) {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No import file selected.")}};
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read file: %1", f.errorString())}};
    }

    const TitleBarImportResult parsed = TitleBarConfigIO::parseImportJson(f.readAll());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    if (parsed.hasGlobalSettings) {
        QString globalErr;
        if (!TitleBarConfigIO::writeGlobalSettings(m_kwinRcPath, m_breezeRcPath, parsed.globalSettings, &globalErr)) {
            return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), globalErr}};
        }
    }

    int applied = 0;
    for (const TitleBarRule& rule : parsed.rules) {
        QString err;
        if (TitleBarConfigIO::upsertRule(m_kwinRulesPath, rule, &err)) {
            ++applied;
        }
    }

    reconfigureKWin();
    refresh();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("applied"), applied},
        {QStringLiteral("globalApplied"), parsed.hasGlobalSettings},
    };
}

} // namespace PlasmaQoL
