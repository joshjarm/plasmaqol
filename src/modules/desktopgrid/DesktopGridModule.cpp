// SPDX-License-Identifier: GPL-3.0-or-later

#include "DesktopGridModule.h"

#include <algorithm>
#include <cmath>
#include <ranges>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <KLocalizedString>

#include "KWinSession.h"
#include "KeyCapture.h"
#include "ModuleRegistry.h"

struct PlasmaQoLKWinDesktopData {
    int position = 0;
    QString id;
    QString name;
};

Q_DECLARE_METATYPE(PlasmaQoLKWinDesktopData)
Q_DECLARE_METATYPE(QList<PlasmaQoLKWinDesktopData>)

const QDBusArgument& operator>>(const QDBusArgument& arg, PlasmaQoLKWinDesktopData& d) {
    arg.beginStructure();
    arg >> d.position >> d.id >> d.name;
    arg.endStructure();
    return arg; // NOLINT(bugprone-return-const-ref-from-parameter)
}

QDBusArgument& operator<<(QDBusArgument& arg, const PlasmaQoLKWinDesktopData& d) {
    arg.beginStructure();
    arg << d.position << d.id << d.name;
    arg.endStructure();
    return arg;
}

namespace PlasmaQoL {

namespace {

constexpr const char* kKWinService = "org.kde.KWin";
constexpr const char* kVdmPath = "/VirtualDesktopManager";
constexpr const char* kVdmIface = "org.kde.KWin.VirtualDesktopManager";
constexpr const char* kPropsIface = "org.freedesktop.DBus.Properties";

QString normalizeLocalPath(const QString& pathOrUrl) {
    QString trimmed = pathOrUrl.trimmed();
    if (trimmed.startsWith(QLatin1StringView("file://"))) {
        return QUrl(trimmed).toLocalFile();
    }
    return trimmed;
}

QVariant readDbusProp(const QString& propName) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return {};
    }
    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QString::fromLatin1(kVdmPath),
                                                      QString::fromLatin1(kPropsIface), QStringLiteral("Get"));
    msg << QString::fromLatin1(kVdmIface) << propName;
    const QDBusReply<QDBusVariant> reply = bus.call(msg, QDBus::Block, 2000);
    if (!reply.isValid()) {
        return {};
    }
    return reply.value().variant();
}

/// Replace items that have the same ID or name as an incoming one and append the others.
template <typename Item> void mergeByIdOrName(QVector<Item>& items, const QVector<Item>& incoming) {
    for (const Item& item : incoming) {
        const auto existing = std::ranges::find_if(items, [&item](const Item& old) {
            return old.id == item.id || QString::compare(old.name, item.name, Qt::CaseInsensitive) == 0;
        });
        if (existing != items.end()) {
            *existing = item;
        } else {
            items.push_back(item);
        }
    }
}

} // namespace

DesktopGridModule::DesktopGridModule(ModuleRegistry* registry, QString kwinRcPath, QString profilesPath, bool useDbus,
                                     QObject* parent)
    : QObject(parent), m_registry(registry), m_kwinRcPath(std::move(kwinRcPath)),
      m_profilesPath(std::move(profilesPath)), m_useDbus(useDbus) {
    qDBusRegisterMetaType<PlasmaQoLKWinDesktopData>();
    qDBusRegisterMetaType<QList<PlasmaQoLKWinDesktopData>>();

    const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    if (m_kwinRcPath.isEmpty()) {
        m_kwinRcPath = QDir(cfgDir).filePath(QStringLiteral("kwinrc"));
    }
    if (m_profilesPath.isEmpty()) {
        m_profilesPath = QDir(cfgDir).filePath(QStringLiteral("plasmaqol/desktop-grid-profiles.json"));
    }

    m_reloadTimer.setSingleShot(true);
    m_reloadTimer.setInterval(200);
    connect(&m_reloadTimer, &QTimer::timeout, this, &DesktopGridModule::refresh);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watchConfigFile();
        m_reloadTimer.start();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        watchConfigFile();
        m_reloadTimer.start();
    });

    watchConfigFile();
    connectDbusSignals();
    m_profiles = DesktopGridIO::loadProfiles(m_profilesPath);
    rebuildProfilesVariantList();

    const QFileInfo profFi(m_profilesPath);
    const QFileInfo kwinFi(m_kwinRcPath);
    m_kwinOutputConfigPath = kwinFi.dir().filePath(QStringLiteral("kwinoutputconfig.json"));
    m_resizePresetsPath = profFi.dir().filePath(QStringLiteral("window-resize-presets.json"));
    m_snapLayoutsPath = profFi.dir().filePath(QStringLiteral("snap-layouts.json"));
    m_snapAssignmentsPath = profFi.dir().filePath(QStringLiteral("applied-snap-layouts.json"));
    m_desktopBarConfigPath = profFi.dir().filePath(QStringLiteral("desktop-bar.json"));
    const QString dataLoc = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    m_kwinScriptsDir = m_useDbus && !dataLoc.isEmpty() ? QDir(dataLoc).filePath(QStringLiteral("kwin/scripts"))
                                                       : profFi.dir().filePath(QStringLiteral("kwin-scripts"));
    m_kwinTabBoxDir = m_useDbus && !dataLoc.isEmpty() ? QDir(dataLoc).filePath(QStringLiteral("kwin/tabbox"))
                                                      : profFi.dir().filePath(QStringLiteral("kwin-tabbox"));
    m_kwinEffectsDir = m_useDbus && !dataLoc.isEmpty() ? QDir(dataLoc).filePath(QStringLiteral("kwin/effects"))
                                                       : profFi.dir().filePath(QStringLiteral("kwin-effects"));
    m_overviewTriggersPath = profFi.dir().filePath(QStringLiteral("plasma-overview.json"));
    m_resizePresets = DesktopGridIO::loadResizePresets(m_resizePresetsPath);
    rebuildResizePresetsVariantList();
    m_customSnapLayouts = DesktopGridIO::loadCustomSnapLayouts(m_snapLayoutsPath);
    rebuildCustomSnapLayoutsVariantList();
    m_snapAssignments = DesktopGridIO::loadSnapAssignments(m_snapAssignmentsPath);
    m_viewport = DesktopGridIO::readViewportSettings(m_kwinRcPath, m_desktopBarConfigPath);
    readOverview();
    // KWin loads a new version of the effect at the next login.
    if (m_overviewEnabled && !OverviewEffect::isUpToDate(m_kwinEffectsDir)) {
        OverviewEffect::install(m_kwinEffectsDir);
    }

    if (auto* guiApp = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(guiApp, &QGuiApplication::screenAdded, this, &DesktopGridModule::rebuildMonitorsVariantList);
        connect(guiApp, &QGuiApplication::screenRemoved, this, &DesktopGridModule::rebuildMonitorsVariantList);
    }
    rebuildMonitorsVariantList();

    refresh();
}

int DesktopGridModule::columns() const {
    const int count = std::max(1, desktopCount());
    const int r = std::max(1, m_state.rows);
    return (count + r - 1) / r;
}

QVariantList DesktopGridModule::tilingPresets() const {
    QVariantList out;
    for (const TilingPreset& preset : DesktopGridIO::builtInTilingPresets()) {
        out.append(QVariantMap{
            {QStringLiteral("id"), preset.id},
            {QStringLiteral("name"), preset.name},
            {QStringLiteral("subtitle"), preset.subtitle},
        });
    }
    return out;
}

void DesktopGridModule::watchConfigFile() {
    const QFileInfo info(m_kwinRcPath);
    const QString parentDir = info.absolutePath();
    if (!parentDir.isEmpty() && QDir(parentDir).exists() && !m_watcher.directories().contains(parentDir)) {
        m_watcher.addPath(parentDir);
    }
    if (info.exists() && !m_watcher.files().contains(m_kwinRcPath)) {
        m_watcher.addPath(m_kwinRcPath);
    }
}

void DesktopGridModule::connectDbusSignals() {
    if (!m_useDbus) {
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }

    const QString svc = QString::fromLatin1(kKWinService);
    const QString path = QString::fromLatin1(kVdmPath);
    const QString iface = QString::fromLatin1(kVdmIface);

    bus.connect(svc, path, iface, QStringLiteral("currentChanged"), this, SLOT(refresh()));
    bus.connect(svc, path, iface, QStringLiteral("countChanged"), this, SLOT(refresh()));
    bus.connect(svc, path, iface, QStringLiteral("rowsChanged"), this, SLOT(refresh()));
    bus.connect(svc, path, iface, QStringLiteral("navigationWrappingAroundChanged"), this, SLOT(refresh()));
    bus.connect(svc, path, iface, QStringLiteral("desktopDataChanged"), this, SLOT(refresh()));
}

bool DesktopGridModule::readLiveDbusState(DesktopGridState& state) const {
    if (!m_useDbus) {
        return false;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return false;
    }

    const QVariant desktopsVar = readDbusProp(QStringLiteral("desktops"));
    if (!desktopsVar.isValid() || !desktopsVar.canConvert<QDBusArgument>()) {
        return false;
    }

    const auto dbusArg = desktopsVar.value<QDBusArgument>();
    QList<PlasmaQoLKWinDesktopData> rawDesktops;
    dbusArg >> rawDesktops;
    if (rawDesktops.isEmpty()) {
        return false;
    }

    const QString currentId = readDbusProp(QStringLiteral("current")).toString();
    const int liveRows = std::clamp(readDbusProp(QStringLiteral("rows")).toInt(), 1, DesktopGridIO::kMaxRows);
    const bool liveWrap = readDbusProp(QStringLiteral("navigationWrappingAround")).toBool();

    // Preserve tiling metadata already read from kwinrc for matching desktop IDs.
    QHash<QString, VirtualDesktopItem> tilingByDesktop;
    for (const VirtualDesktopItem& existing : state.desktops) {
        tilingByDesktop.insert(existing.id, existing);
    }

    QVector<VirtualDesktopItem> merged;
    merged.reserve(rawDesktops.size());
    for (const PlasmaQoLKWinDesktopData& d : rawDesktops) {
        VirtualDesktopItem item;
        item.position = d.position;
        item.id = d.id;
        item.name = d.name.trimmed().isEmpty() ? i18n("Desktop %1", d.position + 1) : d.name.trimmed();
        item.isCurrent = (d.id == currentId);
        if (tilingByDesktop.contains(d.id)) {
            const VirtualDesktopItem known = tilingByDesktop.value(d.id);
            item.tilingPresetId = known.tilingPresetId;
            item.tilesJson = known.tilesJson;
            item.tilePadding = known.tilePadding;
        } else {
            item.tilingPresetId = QStringLiteral("ultrawide-focus");
            item.tilePadding = state.tilePadding;
        }
        merged.push_back(std::move(item));
    }

    state.desktops = std::move(merged);
    state.rows = std::clamp(liveRows, 1, static_cast<int>(state.desktops.size()));
    state.wrapAround = liveWrap;
    state.currentDesktopId = currentId.isEmpty() ? state.desktops.first().id : currentId;

    for (const VirtualDesktopItem& d : state.desktops) {
        if (d.isCurrent) {
            state.tilePadding = d.tilePadding;
            state.activeTilingPresetId = d.tilingPresetId;
            break;
        }
    }
    return true;
}

bool DesktopGridModule::setDbusProperty(const QString& propName, const QVariant& value) const {
    if (!m_useDbus) {
        return false;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return false;
    }

    QDBusMessage msg = QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QString::fromLatin1(kVdmPath),
                                                      QString::fromLatin1(kPropsIface), QStringLiteral("Set"));
    msg << QString::fromLatin1(kVdmIface) << propName << QVariant::fromValue(QDBusVariant(value));
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 2000);
    return reply.type() != QDBusMessage::ErrorMessage;
}

bool DesktopGridModule::reconfigureKWin() const {
    if (!m_useDbus) {
        return true;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return false;
    }
    const QDBusMessage msg =
        QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QStringLiteral("/KWin"),
                                       QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure"));
    return bus.send(msg);
}

void DesktopGridModule::rebuildDesktopVariantList() {
    m_desktopsVariant.clear();
    for (const VirtualDesktopItem& d : m_state.desktops) {
        m_desktopsVariant.append(QVariantMap{
            {QStringLiteral("position"), d.position},
            {QStringLiteral("number"), d.position + 1},
            {QStringLiteral("id"), d.id},
            {QStringLiteral("name"), d.name},
            {QStringLiteral("isCurrent"), d.isCurrent},
            {QStringLiteral("tilingPresetId"), d.tilingPresetId},
            {QStringLiteral("tilePadding"), d.tilePadding},
        });
    }
}

void DesktopGridModule::rebuildProfilesVariantList() {
    m_profilesVariant.clear();
    for (const DesktopGridProfile& p : m_profiles) {
        const int count = std::max(1, static_cast<int>(p.desktopNames.size()));
        const int r = std::max(1, p.rows);
        const int cols = (count + r - 1) / r;
        m_profilesVariant.append(QVariantMap{
            {QStringLiteral("id"), p.id},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("rows"), p.rows},
            {QStringLiteral("columns"), cols},
            {QStringLiteral("desktopCount"), count},
            {QStringLiteral("desktopNames"), p.desktopNames},
            {QStringLiteral("wrapAround"), p.wrapAround},
            {QStringLiteral("tilingPresetId"), p.tilingPresetId},
            {QStringLiteral("tilePadding"), p.tilePadding},
        });
    }
}

void DesktopGridModule::refresh() {
    DesktopGridState loaded = DesktopGridIO::readKWinConfig(m_kwinRcPath);
    readLiveDbusState(loaded);

    m_state = std::move(loaded);
    rebuildDesktopVariantList();
    m_viewport = DesktopGridIO::readViewportSettings(m_kwinRcPath, m_desktopBarConfigPath);

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("desktop-grid"), desktopCount());
        m_registry->setBadgeCount(QStringLiteral("easy-resize"), resizePresetCount());
    }

    // The effect can also be switched off in System Settings.
    const OverviewSettings oldOverview = m_overview;
    const bool wasEnabled = m_overviewEnabled;
    readOverview();

    Q_EMIT stateChanged();
    Q_EMIT viewportSettingsChanged();
    if (wasEnabled != m_overviewEnabled || oldOverview != m_overview) {
        Q_EMIT overviewChanged();
    }
}

bool DesktopGridModule::setRows(int rows) {
    const int clamped = std::clamp(rows, 1, std::min(std::max(1, desktopCount()), DesktopGridIO::kMaxRows));
    if (m_state.rows == clamped) {
        return true;
    }

    if (m_useDbus) {
        if (!setDbusProperty(QStringLiteral("rows"), static_cast<quint32>(clamped))) {
            Q_EMIT statusBannerRequested(i18n("Could not update virtual desktop rows via KWin."), true);
            return false;
        }
    } else {
        m_state.rows = clamped;
        QString err;
        if (!DesktopGridIO::writeDesktopsToKWinConfig(m_kwinRcPath, m_state, &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }

    Q_EMIT statusBannerRequested(
        i18np("Updated virtual desktop grid to 1 row.", "Updated virtual desktop grid to %1 rows.", clamped), false);
    refresh();
    return true;
}

bool DesktopGridModule::setWrapAround(bool enabled) {
    if (m_state.wrapAround == enabled) {
        return true;
    }

    if (m_useDbus) {
        if (!setDbusProperty(QStringLiteral("navigationWrappingAround"), enabled)) {
            Q_EMIT statusBannerRequested(i18n("Could not update desktop navigation wrap-around via KWin."), true);
            return false;
        }
    } else {
        m_state.wrapAround = enabled;
        QString err;
        if (!DesktopGridIO::writeDesktopsToKWinConfig(m_kwinRcPath, m_state, &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }

    Q_EMIT statusBannerRequested(enabled ? i18n("Enabled wrap-around desktop navigation.")
                                         : i18n("Disabled wrap-around desktop navigation."),
                                 false);
    refresh();
    return true;
}

bool DesktopGridModule::switchToDesktop(const QString& desktopId) {
    if (desktopId.isEmpty()) {
        return false;
    }

    if (m_useDbus) {
        if (!setDbusProperty(QStringLiteral("current"), desktopId)) {
            Q_EMIT statusBannerRequested(i18n("Could not switch to desktop via KWin."), true);
            return false;
        }
    } else {
        bool found = false;
        for (VirtualDesktopItem& d : m_state.desktops) {
            d.isCurrent = (d.id == desktopId);
            if (d.isCurrent) {
                found = true;
                m_state.currentDesktopId = d.id;
            }
        }
        if (!found) {
            return false;
        }
        rebuildDesktopVariantList();
        Q_EMIT stateChanged();
        return true;
    }

    refresh();
    return true;
}

bool DesktopGridModule::addDesktop(const QString& name) {
    if (desktopCount() >= DesktopGridIO::kMaxDesktops) {
        Q_EMIT statusBannerRequested(i18n("Maximum of %1 virtual desktops reached.", DesktopGridIO::kMaxDesktops),
                                     true);
        return false;
    }

    const int nextPos = desktopCount();
    const QString label = name.trimmed().isEmpty() ? i18n("Desktop %1", nextPos + 1) : name.trimmed();

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        QDBusMessage msg =
            QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QString::fromLatin1(kVdmPath),
                                           QString::fromLatin1(kVdmIface), QStringLiteral("createDesktop"));
        msg << static_cast<quint32>(nextPos) << label;
        const QDBusMessage reply = bus.call(msg, QDBus::Block, 2000);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            Q_EMIT statusBannerRequested(i18n("Could not create virtual desktop: %1", reply.errorMessage()), true);
            return false;
        }
    } else {
        VirtualDesktopItem item;
        item.position = nextPos;
        item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        item.name = label;
        item.tilingPresetId = m_state.activeTilingPresetId;
        item.tilePadding = m_state.tilePadding;
        m_state.desktops.push_back(std::move(item));
        QString err;
        if (!DesktopGridIO::writeDesktopsToKWinConfig(m_kwinRcPath, m_state, &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }

    Q_EMIT statusBannerRequested(i18n("Added virtual desktop \"%1\".", label), false);
    refresh();
    return true;
}

bool DesktopGridModule::removeDesktop(const QString& desktopId) {
    if (desktopCount() <= 1) {
        Q_EMIT statusBannerRequested(i18n("Cannot remove the last remaining virtual desktop."), true);
        return false;
    }

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        QDBusMessage msg =
            QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QString::fromLatin1(kVdmPath),
                                           QString::fromLatin1(kVdmIface), QStringLiteral("removeDesktop"));
        msg << desktopId;
        const QDBusMessage reply = bus.call(msg, QDBus::Block, 2000);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            Q_EMIT statusBannerRequested(i18n("Could not remove virtual desktop: %1", reply.errorMessage()), true);
            return false;
        }
    } else {
        const auto removed =
            m_state.desktops.removeIf([&desktopId](const VirtualDesktopItem& d) { return d.id == desktopId; });
        if (removed == 0) {
            return false;
        }
        m_state.rows = std::min(m_state.rows, static_cast<int>(m_state.desktops.size()));
        QString err;
        if (!DesktopGridIO::writeDesktopsToKWinConfig(m_kwinRcPath, m_state, &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }

    Q_EMIT statusBannerRequested(i18n("Removed virtual desktop."), false);
    refresh();
    return true;
}

bool DesktopGridModule::renameDesktop(const QString& desktopId, const QString& newName) {
    const QString trimmed = newName.trimmed();
    if (desktopId.isEmpty() || trimmed.isEmpty()) {
        return false;
    }

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        QDBusMessage msg =
            QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QString::fromLatin1(kVdmPath),
                                           QString::fromLatin1(kVdmIface), QStringLiteral("setDesktopName"));
        msg << desktopId << trimmed;
        const QDBusMessage reply = bus.call(msg, QDBus::Block, 2000);
        if (reply.type() == QDBusMessage::ErrorMessage) {
            Q_EMIT statusBannerRequested(i18n("Could not rename virtual desktop: %1", reply.errorMessage()), true);
            return false;
        }
    } else {
        bool found = false;
        for (VirtualDesktopItem& d : m_state.desktops) {
            if (d.id == desktopId) {
                d.name = trimmed;
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
        QString err;
        if (!DesktopGridIO::writeDesktopsToKWinConfig(m_kwinRcPath, m_state, &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }

    Q_EMIT statusBannerRequested(i18n("Renamed desktop to \"%1\".", trimmed), false);
    refresh();
    return true;
}

bool DesktopGridModule::applyGridDimensions(int rows, int cols) {
    const int targetRows = std::clamp(rows, 1, DesktopGridIO::kMaxRows);
    const int targetCount = std::clamp(targetRows * std::max(1, cols), 1, DesktopGridIO::kMaxDesktops);

    while (desktopCount() < targetCount) {
        if (!addDesktop()) {
            return false;
        }
    }
    while (desktopCount() > targetCount) {
        const QString lastId = m_state.desktops.constLast().id;
        if (!removeDesktop(lastId)) {
            return false;
        }
    }

    if (!setRows(targetRows)) {
        return false;
    }

    Q_EMIT statusBannerRequested(i18n("Applied %1×%2 virtual desktop grid.", targetRows, cols), false);
    return true;
}

bool DesktopGridModule::applyTilingPreset(const QString& presetId, const QString& targetDesktopId) {
    const QString tilesJson = DesktopGridIO::tilesJsonForPreset(presetId);
    if (tilesJson.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Unknown tiling layout preset."), true);
        return false;
    }

    // Keep the zone hotkeys: they carry over to the preset's zones by number.
    const QString target = targetDesktopId.trimmed();
    const SnapAssignment current = effectiveSnapLayout(QString(), target.isEmpty() ? currentDesktopId() : target);
    if (!applySnapAssignments({SnapAssignment{
            .output = QString(),
            .desktopId = target,
            .tilesJson = tilesJson,
            .zoneShortcuts = current.zoneShortcuts,
        }})) {
        return false;
    }
    Q_EMIT statusBannerRequested(target.isEmpty() ? i18n("Applied tiling preset to all virtual desktops.")
                                                  : i18n("Applied tiling preset to desktop."),
                                 false);
    return true;
}

bool DesktopGridModule::setTilePadding(int padding) {
    const int clamped = std::clamp(padding, 0, DesktopGridIO::kMaxPadding);
    if (m_state.tilePadding == clamped) {
        return true;
    }

    QString err;
    if (!DesktopGridIO::applyTilePadding(m_kwinRcPath, desktopIds(), clamped, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    m_state.tilePadding = clamped;
    if (!installSnapScripts(&err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    const bool live = runLiveTiles(
        {LiveTilesJob{.output = QString(), .desktopIds = desktopIds(), .tilesJson = {}, .padding = clamped}});
    refresh();
    Q_EMIT statusBannerRequested(live ? i18n("Updated Plasma Quick Tiling padding to %1 px.", clamped)
                                      : i18n("Saved the new padding. It takes effect the next time you log in."),
                                 false);
    return true;
}

QStringList DesktopGridModule::desktopIds() const {
    QStringList ids;
    for (const VirtualDesktopItem& d : m_state.desktops) {
        ids.append(d.id);
    }
    return ids;
}

QVector<SnapAssignment> DesktopGridModule::snapLayoutsByPosition() const {
    QVector<SnapAssignment> out;
    const QStringList ids = desktopIds();
    for (SnapAssignment a : m_snapAssignments) {
        if (!a.desktopId.isEmpty()) {
            const qsizetype position = ids.indexOf(a.desktopId);
            if (position < 0) {
                continue;
            }
            a.desktopId = QString::number(position);
        }
        out.append(a);
    }
    if (out.isEmpty() && m_state.activeTilingPresetId == QLatin1StringView("custom")) {
        // Tiles edited in Plasma itself never went through PlasmaQoL, so take them from KWin's settings.
        for (const VirtualDesktopItem& d : m_state.desktops) {
            if (d.isCurrent && !d.tilesJson.isEmpty()) {
                out.append(
                    SnapAssignment{.output = {}, .desktopId = {}, .tilesJson = d.tilesJson, .zoneShortcuts = {}});
            }
        }
    }
    return out;
}

QVector<SnapAssignment> DesktopGridModule::snapLayoutsByDesktopId(const QVector<SnapAssignment>& layouts) const {
    QVector<SnapAssignment> out;
    const QStringList ids = desktopIds();
    for (SnapAssignment a : layouts) {
        if (!a.desktopId.isEmpty()) {
            bool isNumber = false;
            const int position = a.desktopId.toInt(&isNumber);
            if (!isNumber || position < 0 || position >= ids.size()) {
                continue;
            }
            a.desktopId = ids.at(position);
        }
        out.append(a);
    }
    return out;
}

SnapAssignment DesktopGridModule::effectiveSnapLayout(const QString& output, const QString& desktopId) const {
    SnapAssignment out{.output = output, .desktopId = desktopId, .tilesJson = {}, .zoneShortcuts = {}};
    for (const SnapAssignment& a : m_snapAssignments | std::views::reverse) {
        const bool matches =
            (a.output.isEmpty() || a.output == output) && (a.desktopId.isEmpty() || a.desktopId == desktopId);
        if (!matches) {
            continue;
        }
        if (out.tilesJson.isEmpty()) {
            out.tilesJson = a.tilesJson;
        }
        if (a.hasShortcuts()) {
            out.zoneShortcuts = a.zoneShortcuts;
            break;
        }
    }
    return out;
}

bool DesktopGridModule::applySnapAssignments(const QVector<SnapAssignment>& added, bool replaceAll) {
    const QHash<QString, QString> uuids = DesktopGridIO::readKWinOutputUuids(m_kwinOutputConfigPath);
    const QStringList allIds = desktopIds();
    QVector<SnapAssignment> next = replaceAll ? QVector<SnapAssignment>{} : m_snapAssignments;
    next.removeIf([&allIds](const SnapAssignment& a) {
        return !a.desktopId.isEmpty() && !allIds.contains(a.desktopId); // the desktop was removed
    });

    QString err;
    QStringList unsavedOutputs;
    QVector<LiveTilesJob> jobs;
    for (const SnapAssignment& a : added) {
        const QStringList ids = a.desktopId.isEmpty() ? allIds : QStringList{a.desktopId};
        DesktopGridIO::recordSnapAssignment(next, a);
        jobs.append(LiveTilesJob{
            .output = a.output,
            .desktopIds = ids,
            .tilesJson = a.tilesJson,
            .padding = m_state.tilePadding,
        });
        if (!a.output.isEmpty() && !uuids.contains(a.output)) {
            unsavedOutputs.append(a.output); // the running KWin saves it under the right UUID instead
            continue;
        }
        if (!DesktopGridIO::applyTilingLayout(m_kwinRcPath, ids, a.tilesJson, m_state.tilePadding, &err,
                                              uuids.value(a.output))) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }

    if (!DesktopGridIO::saveSnapAssignments(m_snapAssignmentsPath, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    m_snapAssignments = std::move(next);

    const bool scriptsOk = installSnapScripts(&err);
    const bool live = runLiveTiles(jobs);
    rebuildMonitorsVariantList();
    refresh();

    if (!scriptsOk) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    if (!live) {
        Q_EMIT statusBannerRequested(
            unsavedOutputs.isEmpty()
                ? i18n("Saved the layout, but KWin did not respond. Shift+drag uses it the next time you log in.")
                : i18n("KWin did not respond, so the Shift+drag layout for %1 could not be saved.",
                       unsavedOutputs.join(QStringLiteral(", "))),
            true);
        return false;
    }
    return true;
}

bool DesktopGridModule::installSnapScripts(QString* errorOut) {
    const QString snapId = QString::fromLatin1(DesktopGridIO::kSnapZonesScriptPluginId);
    const bool hasHotkeys =
        std::ranges::any_of(m_snapAssignments, [](const SnapAssignment& a) { return a.hasShortcuts(); });
    if (hasHotkeys || QDir(m_kwinScriptsDir).exists(snapId)) {
        if (!DesktopGridIO::installSnapZonesKWinScript(m_kwinScriptsDir, m_kwinRcPath, m_snapAssignments,
                                                       m_state.tilePadding, errorOut)) {
            return false;
        }
        reloadKWinScript(snapId, QStringLiteral("PlasmaQoL_SnapZone_"), QStringLiteral("/contents/code/main.js"));
    }

    const bool easySnap = m_viewport.easySnapMode != QLatin1StringView("off");
    const QString easyId = QString::fromLatin1(DesktopGridIO::kEasySnapScriptPluginId);
    if (easySnap || QDir(m_kwinScriptsDir).exists(easyId)) {
        if (!DesktopGridIO::installEasySnapKWinScript(m_kwinScriptsDir, m_kwinRcPath, m_snapAssignments,
                                                      m_viewport.easySnapMode, m_state.tilePadding, errorOut)) {
            return false;
        }
        reloadKWinScript(easyId, QString(), easySnap ? QStringLiteral("/contents/ui/main.qml") : QString());
    }
    return true;
}

bool DesktopGridModule::runLiveTiles(const QVector<LiveTilesJob>& jobs) const {
    return !m_useDbus || KWinSession::runOnce(QStringLiteral("plasmaqol-live-tiles"),
                                              DesktopGridIO::generateLiveTilesKWinScript(jobs).toUtf8());
}

bool DesktopGridModule::saveCurrentAsProfile(const QString& profileName) {
    const QString clean = profileName.trimmed();
    if (clean.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Profile name cannot be empty."), true);
        return false;
    }

    DesktopGridProfile prof;
    prof.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    prof.name = clean;
    prof.rows = m_state.rows;
    prof.wrapAround = m_state.wrapAround;
    prof.tilingPresetId = m_state.activeTilingPresetId;
    prof.tilePadding = m_state.tilePadding;
    for (const VirtualDesktopItem& d : m_state.desktops) {
        prof.desktopNames.append(d.name);
    }

    prof.snapLayouts = snapLayoutsByPosition();

    // Replace existing profile with the same name (case-insensitive) if one exists.
    bool replaced = false;
    for (DesktopGridProfile& existing : m_profiles) {
        if (QString::compare(existing.name, clean, Qt::CaseInsensitive) == 0) {
            prof.id = existing.id;
            existing = prof;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_profiles.push_back(prof);
    }

    QString err;
    if (!DesktopGridIO::saveProfiles(m_profilesPath, m_profiles, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    rebuildProfilesVariantList();
    Q_EMIT profilesChanged();
    Q_EMIT statusBannerRequested(i18n("Saved the desktop setup \"%1\".", clean), false);
    return true;
}

bool DesktopGridModule::applyProfile(const QString& profileId) {
    const auto it =
        std::ranges::find_if(m_profiles, [&profileId](const DesktopGridProfile& p) { return p.id == profileId; });
    if (it == m_profiles.cend()) {
        Q_EMIT statusBannerRequested(i18n("Profile not found."), true);
        return false;
    }

    const DesktopGridProfile& prof = *it;
    const int targetCount = std::clamp(static_cast<int>(prof.desktopNames.size()), 1, DesktopGridIO::kMaxDesktops);

    while (desktopCount() < targetCount) {
        if (!addDesktop(prof.desktopNames.value(desktopCount()))) {
            return false;
        }
    }
    while (desktopCount() > targetCount) {
        if (!removeDesktop(m_state.desktops.constLast().id)) {
            return false;
        }
    }

    for (int i = 0; i < targetCount && i < m_state.desktops.size(); ++i) {
        const QString desiredName = prof.desktopNames.at(i);
        if (m_state.desktops.at(i).name != desiredName) {
            renameDesktop(m_state.desktops.at(i).id, desiredName);
        }
    }

    setRows(prof.rows);
    setWrapAround(prof.wrapAround);

    QVector<SnapAssignment> layouts = snapLayoutsByDesktopId(prof.snapLayouts);
    const bool hasOwnLayouts = !layouts.isEmpty();
    const QString presetTiles = DesktopGridIO::tilesJsonForPreset(prof.tilingPresetId);
    if (!hasOwnLayouts && !presetTiles.isEmpty()) {
        // Saved before profiles stored layouts: keep the current zone hotkeys.
        layouts.append(SnapAssignment{
            .output = {},
            .desktopId = {},
            .tilesJson = presetTiles,
            .zoneShortcuts = effectiveSnapLayout(QString(), currentDesktopId()).zoneShortcuts,
        });
    }
    if (!setTilePadding(prof.tilePadding)) {
        return false;
    }
    if (!layouts.isEmpty() && !applySnapAssignments(layouts, hasOwnLayouts)) {
        return false;
    }

    refresh();
    Q_EMIT statusBannerRequested(i18n("Switched to the desktop setup \"%1\".", prof.name), false);
    return true;
}

bool DesktopGridModule::deleteProfile(const QString& profileId) {
    const auto removed = m_profiles.removeIf([&profileId](const DesktopGridProfile& p) { return p.id == profileId; });
    if (removed == 0) {
        return false;
    }

    QString err;
    if (!DesktopGridIO::saveProfiles(m_profilesPath, m_profiles, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    rebuildProfilesVariantList();
    Q_EMIT profilesChanged();
    Q_EMIT statusBannerRequested(i18n("Deleted the desktop setup."), false);
    return true;
}

QVariantMap DesktopGridModule::exportProfilesToFile(const QString& filePathOrUrl) const {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No export file selected.")}};
    }

    const QByteArray payload = DesktopGridIO::exportProfilesToJson(m_profiles);
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(payload) != payload.size()) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not write export file: %1", f.errorString())}};
    }

    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("path"), path},
        {QStringLiteral("count"), static_cast<int>(m_profiles.size())},
    };
}

QVariantMap DesktopGridModule::importProfilesFromFile(const QString& filePathOrUrl) {
    const QString path = normalizeLocalPath(filePathOrUrl);
    if (path.isEmpty()) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), i18n("No import file selected.")}};
    }

    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {{QStringLiteral("ok"), false},
                {QStringLiteral("error"), i18n("Could not read file: %1", f.errorString())}};
    }

    const DesktopGridImportResult parsed = DesktopGridIO::parseProfilesJson(f.readAll());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    QString err;
    if (!mergeProfiles(parsed.profiles, &err)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("imported"), static_cast<int>(parsed.profiles.size())},
    };
}

bool DesktopGridModule::mergeProfiles(const QVector<DesktopGridProfile>& incoming, QString* errorOut) {
    mergeByIdOrName(m_profiles, incoming);
    if (!DesktopGridIO::saveProfiles(m_profilesPath, m_profiles, errorOut)) {
        return false;
    }
    rebuildProfilesVariantList();
    Q_EMIT profilesChanged();
    return true;
}

QJsonObject DesktopGridModule::snapshot() const {
    QJsonObject out = QJsonDocument::fromJson(DesktopGridIO::exportProfilesToJson(m_profiles)).object();
    out.insert(QStringLiteral("customSnapLayouts"), DesktopGridIO::customSnapLayoutsToJson(m_customSnapLayouts));
    out.insert(QStringLiteral("appliedSnapLayouts"), DesktopGridIO::snapAssignmentsToJson(snapLayoutsByPosition()));
    out.insert(QStringLiteral("tilePadding"), m_state.tilePadding);
    QJsonArray desktopNames;
    for (const VirtualDesktopItem& d : m_state.desktops) {
        desktopNames.append(d.name);
    }
    out.insert(QStringLiteral("desktopNames"), desktopNames);
    if (hasOwnResizePresets()) {
        out.insert(QStringLiteral("resizePresets"), DesktopGridIO::resizePresetsToJson(m_resizePresets));
    }
    QJsonObject viewport = QJsonObject::fromVariantMap(viewportSettings());
    if (m_overviewEnabled) {
        // Plasma's Overview has no screen edge right now, but it gets this one back.
        const PlasmaOverviewTriggers plasma = OverviewEffect::loadTriggers(m_overviewTriggersPath);
        viewport.insert(QStringLiteral("overviewScreenEdge"), OverviewEffect::screenEdgeFromPlasma(plasma.screenEdge));
        out.insert(QStringLiteral("overview"), QJsonObject::fromVariantMap(overviewSettings()));
    }
    out.insert(QStringLiteral("viewport"), viewport);
    return out;
}

QVariantMap DesktopGridModule::restoreSnapshot(const QJsonObject& snapshot) {
    const DesktopGridImportResult parsed = DesktopGridIO::parseProfilesJson(QJsonDocument(snapshot).toJson());
    if (!parsed.ok) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), parsed.errorMessage}};
    }

    // The steps below report problems through the banner. Collect them for the caller instead of stopping early.
    QStringList errors;
    const QObject collector;
    connect(this, &DesktopGridModule::statusBannerRequested, &collector,
            [&errors](const QString& message, bool isError) {
                if (isError) {
                    errors.append(message);
                }
            });
    QString err;
    int skipped = 0;

    if (!parsed.profiles.isEmpty() && !mergeProfiles(parsed.profiles, &err)) {
        errors.append(err);
    }

    QVector<CustomSnapLayout> saved =
        DesktopGridIO::customSnapLayoutsFromJson(snapshot.value(QStringLiteral("customSnapLayouts")).toArray());
    skipped += static_cast<int>(saved.removeIf(
        [](const CustomSnapLayout& l) { return DesktopGridIO::flattenSnapZones(l.tilesJson).isEmpty(); }));
    if (!saved.isEmpty()) {
        mergeByIdOrName(m_customSnapLayouts, saved);
        if (!DesktopGridIO::saveCustomSnapLayouts(m_snapLayoutsPath, m_customSnapLayouts, &err)) {
            errors.append(err);
        }
        rebuildCustomSnapLayoutsVariantList();
        Q_EMIT customSnapLayoutsChanged();
    }

    if (snapshot.value(QStringLiteral("resizePresets")).isArray()) {
        mergeResizePresets(
            DesktopGridIO::resizePresetsFromJson(snapshot.value(QStringLiteral("resizePresets")).toArray()));
    }

    // Easy Snap comes last, because its KWin script is generated from the applied layouts.
    QJsonObject viewport = snapshot.value(QStringLiteral("viewport")).toObject();
    if (m_overviewEnabled) {
        viewport.remove(QStringLiteral("overviewScreenEdge")); // It belongs to our overview at the moment
    }
    const QJsonObject current = QJsonObject::fromVariantMap(viewportSettings());
    QVariantMap changes;
    for (auto it = viewport.begin(); it != viewport.end(); ++it) {
        const QJsonValue before = current.value(it.key());
        if (before.type() == it.value().type() && before != it.value() &&
            it.key() != QLatin1StringView("easySnapMode")) {
            changes.insert(it.key(), it.value().toVariant());
        }
    }
    if (!changes.isEmpty()) {
        updateViewportSettings(changes);
    }
    const QJsonObject overview = snapshot.value(QStringLiteral("overview")).toObject();
    if (!overview.isEmpty()) {
        applyOverview(overview.toVariantMap());
    }

    if (snapshot.value(QStringLiteral("tilePadding")).isDouble()) {
        setTilePadding(snapshot.value(QStringLiteral("tilePadding")).toInt());
    }

    const QVector<SnapAssignment> applied =
        DesktopGridIO::snapAssignmentsFromJson(snapshot.value(QStringLiteral("appliedSnapLayouts")).toArray());
    const QJsonArray desktopNames = snapshot.value(QStringLiteral("desktopNames")).toArray();
    qsizetype neededDesktops = 0;
    for (const SnapAssignment& a : applied) {
        if (!a.desktopId.isEmpty()) {
            neededDesktops = std::max<qsizetype>(neededDesktops, a.desktopId.toInt() + 1);
        }
    }
    neededDesktops = std::min<qsizetype>({neededDesktops, desktopNames.size(), DesktopGridIO::kMaxDesktops});
    for (qsizetype i = desktopCount(); i < neededDesktops; ++i) {
        if (!addDesktop(desktopNames.at(i).toString())) {
            break;
        }
    }
    const QVector<SnapAssignment> layouts = snapLayoutsByDesktopId(applied);
    skipped += static_cast<int>(applied.size() - layouts.size());
    if (!layouts.isEmpty()) {
        applySnapAssignments(layouts, true);
    }

    const QString easySnapMode = viewport.value(QStringLiteral("easySnapMode")).toString();
    if (!easySnapMode.isEmpty() && easySnapMode != m_viewport.easySnapMode) {
        applyEasySnap(easySnapMode, m_viewport.electricBorderTiling, QString());
    }

    refresh();
    return {
        {QStringLiteral("ok"), errors.isEmpty()},
        {QStringLiteral("error"), errors.join(QStringLiteral("; "))},
        {QStringLiteral("skipped"), skipped},
    };
}

bool DesktopGridModule::hasOwnResizePresets() const {
    return QFileInfo::exists(m_resizePresetsPath) ||
           QDir(m_kwinScriptsDir).exists(QString::fromLatin1(DesktopGridIO::kResizeScriptPluginId));
}

bool DesktopGridModule::mergeResizePresets(const QVector<WindowResizePreset>& incoming) {
    if (!hasOwnResizePresets()) {
        m_resizePresets.clear();
    }
    // A key can only trigger one preset. The incoming one gets it.
    for (WindowResizePreset& existing : m_resizePresets) {
        if (std::ranges::any_of(incoming, [&existing](const WindowResizePreset& p) {
                return QString::compare(p.shortcut, existing.shortcut, Qt::CaseInsensitive) == 0;
            })) {
            existing.shortcut.clear();
        }
    }
    mergeByIdOrName(m_resizePresets, incoming);

    QString err;
    if (!DesktopGridIO::saveResizePresets(m_resizePresetsPath, m_resizePresets, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    rebuildResizePresetsVariantList();
    Q_EMIT resizePresetsChanged();
    return applyResizePresetsToKWin();
}

void DesktopGridModule::rebuildResizePresetsVariantList() {
    QVariantList list;
    list.reserve(m_resizePresets.size());
    for (const WindowResizePreset& p : m_resizePresets) {
        const QString dimLabel = p.percentage ? QStringLiteral("%1% × %2%").arg(p.width).arg(p.height)
                                              : QStringLiteral("%1 × %2 px").arg(p.width).arg(p.height);
        list.append(QVariantMap{
            {QStringLiteral("id"), p.id},
            {QStringLiteral("name"), p.name},
            {QStringLiteral("width"), p.width},
            {QStringLiteral("height"), p.height},
            {QStringLiteral("percentage"), p.percentage},
            {QStringLiteral("position"), p.position},
            {QStringLiteral("shortcut"), p.shortcut},
            {QStringLiteral("dimensionLabel"), dimLabel},
        });
    }
    m_resizePresetsVariant = std::move(list);
}

bool DesktopGridModule::saveResizePreset(const QVariantMap& presetData) {
    WindowResizePreset preset;
    preset.id = presetData.value(QStringLiteral("id")).toString().trimmed();
    if (preset.id.isEmpty()) {
        preset.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    preset.name = presetData.value(QStringLiteral("name")).toString().trimmed();
    if (preset.name.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Preset name cannot be empty."), true);
        return false;
    }
    preset.percentage = presetData.value(QStringLiteral("percentage"), false).toBool();
    preset.width = preset.percentage ? std::clamp(presetData.value(QStringLiteral("width"), 50).toInt(), 10, 100)
                                     : std::clamp(presetData.value(QStringLiteral("width"), 1280).toInt(), 200, 7680);
    preset.height = preset.percentage ? std::clamp(presetData.value(QStringLiteral("height"), 80).toInt(), 10, 100)
                                      : std::clamp(presetData.value(QStringLiteral("height"), 720).toInt(), 200, 4320);
    preset.position = presetData.value(QStringLiteral("position"), QStringLiteral("center")).toString().trimmed();
    if (preset.position.isEmpty()) {
        preset.position = QStringLiteral("center");
    }
    preset.shortcut = presetData.value(QStringLiteral("shortcut")).toString().trimmed();

    bool replaced = false;
    for (WindowResizePreset& existing : m_resizePresets) {
        if (existing.id == preset.id) {
            existing = preset;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_resizePresets.push_back(preset);
    }

    QString err;
    if (!DesktopGridIO::saveResizePresets(m_resizePresetsPath, m_resizePresets, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    rebuildResizePresetsVariantList();
    Q_EMIT resizePresetsChanged();
    return applyResizePresetsToKWin();
}

bool DesktopGridModule::deleteResizePreset(const QString& presetId) {
    const qsizetype removed =
        m_resizePresets.removeIf([&presetId](const WindowResizePreset& p) { return p.id == presetId; });
    if (removed == 0) {
        return false;
    }

    QString err;
    if (!DesktopGridIO::saveResizePresets(m_resizePresetsPath, m_resizePresets, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    rebuildResizePresetsVariantList();
    Q_EMIT resizePresetsChanged();
    return applyResizePresetsToKWin();
}

bool DesktopGridModule::applyResizePresetsToKWin() {
    QString err;
    if (!DesktopGridIO::installResizeKWinScript(m_kwinScriptsDir, m_kwinRcPath, m_resizePresets, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reloadKWinScript(QString::fromLatin1(DesktopGridIO::kResizeScriptPluginId), QStringLiteral("PlasmaQoL_Resize_"),
                     QStringLiteral("/contents/code/main.js"));

    Q_EMIT statusBannerRequested(i18np("Applied 1 Easy Window Resize hotkey preset to KWin.",
                                       "Applied %1 Easy Window Resize hotkey presets to KWin.", m_resizePresets.size()),
                                 false);
    return true;
}

void DesktopGridModule::reloadKWinScript(const QString& pluginId, const QString& actionPrefix,
                                         const QString& relativeFile) const {
    if (!m_useDbus) {
        return;
    }
    reconfigureKWin();
    const QString file = relativeFile.isEmpty() ? QString() : QDir(m_kwinScriptsDir).filePath(pluginId + relativeFile);
    KWinSession::reloadScript(pluginId, file, actionPrefix);
}

QVariantMap DesktopGridModule::viewportSettings() const {
    return {
        {QStringLiteral("overviewLayoutMode"), m_viewport.overviewLayoutMode},
        {QStringLiteral("overviewIgnoreMinimized"), m_viewport.overviewIgnoreMinimized},
        {QStringLiteral("overviewScreenEdge"), m_viewport.overviewScreenEdge},
        {QStringLiteral("desktopsPerMonitor"), m_viewport.desktopsPerMonitor},
        {QStringLiteral("switchAnimation"), m_viewport.switchAnimation},
        {QStringLiteral("slideHorizontalGap"), m_viewport.slideHorizontalGap},
        {QStringLiteral("slideVerticalGap"), m_viewport.slideVerticalGap},
        {QStringLiteral("slideBackground"), m_viewport.slideBackground},
        {QStringLiteral("osdEnabled"), m_viewport.osdEnabled},
        {QStringLiteral("osdDurationMs"), m_viewport.osdDurationMs},
        {QStringLiteral("osdTextOnly"), m_viewport.osdTextOnly},
        {QStringLiteral("tabBoxLayout"), m_viewport.tabBoxLayout},
        {QStringLiteral("tabBoxCurrentDesktopOnly"), m_viewport.tabBoxCurrentDesktopOnly},
        {QStringLiteral("tabBoxCurrentScreenOnly"), m_viewport.tabBoxCurrentScreenOnly},
        {QStringLiteral("tabBoxOneWindowPerApp"), m_viewport.tabBoxOneWindowPerApp},
        {QStringLiteral("tabBoxHighlightWindows"), m_viewport.tabBoxHighlightWindows},
        {QStringLiteral("tabBoxShowDesktop"), m_viewport.tabBoxShowDesktop},
        {QStringLiteral("tabBoxDelayMs"), m_viewport.tabBoxDelayMs},
        {QStringLiteral("tabBoxSwitchingMode"), m_viewport.tabBoxSwitchingMode},
        {QStringLiteral("tabBoxOrderMinimized"), m_viewport.tabBoxOrderMinimized},
        {QStringLiteral("tabBoxAltLayout"), m_viewport.tabBoxAltLayout},
        {QStringLiteral("tabBoxAltCurrentDesktopOnly"), m_viewport.tabBoxAltCurrentDesktopOnly},
        {QStringLiteral("tabBoxAltOneWindowPerApp"), m_viewport.tabBoxAltOneWindowPerApp},
        {QStringLiteral("tabBoxAltSwitchingMode"), m_viewport.tabBoxAltSwitchingMode},
        {QStringLiteral("tabBoxCustomStyle"), m_viewport.tabBoxCustomStyle},
        {QStringLiteral("tabBoxCustomPosition"), m_viewport.tabBoxCustomPosition},
        {QStringLiteral("tabBoxCustomThumbWidth"), m_viewport.tabBoxCustomThumbWidth},
        {QStringLiteral("tabBoxCustomShowNumbers"), m_viewport.tabBoxCustomShowNumbers},
        {QStringLiteral("tabBoxCustomShowClose"), m_viewport.tabBoxCustomShowClose},
        {QStringLiteral("tabBoxCustomDimMinimized"), m_viewport.tabBoxCustomDimMinimized},
        {QStringLiteral("desktopBarEdge"), m_viewport.desktopBarEdge},
        {QStringLiteral("easySnapMode"), m_viewport.easySnapMode},
        {QStringLiteral("electricBorderTiling"), m_viewport.electricBorderTiling},
    };
}

bool DesktopGridModule::updateViewportSettings(const QVariantMap& updates) {
    DesktopViewportSettings next = DesktopGridIO::readViewportSettings(m_kwinRcPath, m_desktopBarConfigPath);
    if (updates.contains(QStringLiteral("overviewLayoutMode"))) {
        next.overviewLayoutMode = std::clamp(updates.value(QStringLiteral("overviewLayoutMode")).toInt(), 0, 2);
    }
    if (updates.contains(QStringLiteral("overviewIgnoreMinimized"))) {
        next.overviewIgnoreMinimized = updates.value(QStringLiteral("overviewIgnoreMinimized")).toBool();
    }
    if (updates.contains(QStringLiteral("overviewScreenEdge"))) {
        next.overviewScreenEdge = updates.value(QStringLiteral("overviewScreenEdge")).toInt();
    }
    if (updates.contains(QStringLiteral("desktopsPerMonitor"))) {
        next.desktopsPerMonitor = updates.value(QStringLiteral("desktopsPerMonitor")).toBool();
    }
    if (updates.contains(QStringLiteral("switchAnimation"))) {
        next.switchAnimation = updates.value(QStringLiteral("switchAnimation")).toString().trimmed();
    }
    if (updates.contains(QStringLiteral("slideHorizontalGap"))) {
        next.slideHorizontalGap =
            std::clamp(updates.value(QStringLiteral("slideHorizontalGap")).toInt(), 0, DesktopGridIO::kMaxSlideGap);
    }
    if (updates.contains(QStringLiteral("slideVerticalGap"))) {
        next.slideVerticalGap =
            std::clamp(updates.value(QStringLiteral("slideVerticalGap")).toInt(), 0, DesktopGridIO::kMaxSlideGap);
    }
    if (updates.contains(QStringLiteral("slideBackground"))) {
        next.slideBackground = updates.value(QStringLiteral("slideBackground")).toBool();
    }
    if (updates.contains(QStringLiteral("osdEnabled"))) {
        next.osdEnabled = updates.value(QStringLiteral("osdEnabled")).toBool();
    }
    if (updates.contains(QStringLiteral("osdDurationMs"))) {
        next.osdDurationMs = std::clamp(updates.value(QStringLiteral("osdDurationMs")).toInt(), 250, 4000);
    }
    if (updates.contains(QStringLiteral("osdTextOnly"))) {
        next.osdTextOnly = updates.value(QStringLiteral("osdTextOnly")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxLayout"))) {
        next.tabBoxLayout = updates.value(QStringLiteral("tabBoxLayout")).toString().trimmed();
    }
    if (updates.contains(QStringLiteral("tabBoxCurrentDesktopOnly"))) {
        next.tabBoxCurrentDesktopOnly = updates.value(QStringLiteral("tabBoxCurrentDesktopOnly")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxCurrentScreenOnly"))) {
        next.tabBoxCurrentScreenOnly = updates.value(QStringLiteral("tabBoxCurrentScreenOnly")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxOneWindowPerApp"))) {
        next.tabBoxOneWindowPerApp = updates.value(QStringLiteral("tabBoxOneWindowPerApp")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxHighlightWindows"))) {
        next.tabBoxHighlightWindows = updates.value(QStringLiteral("tabBoxHighlightWindows")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxShowDesktop"))) {
        next.tabBoxShowDesktop = updates.value(QStringLiteral("tabBoxShowDesktop")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxDelayMs"))) {
        next.tabBoxDelayMs = std::clamp(updates.value(QStringLiteral("tabBoxDelayMs")).toInt(), 0, 500);
    }
    if (updates.contains(QStringLiteral("tabBoxSwitchingMode"))) {
        next.tabBoxSwitchingMode = std::clamp(updates.value(QStringLiteral("tabBoxSwitchingMode")).toInt(), 0, 1);
    }
    if (updates.contains(QStringLiteral("tabBoxOrderMinimized"))) {
        next.tabBoxOrderMinimized = std::clamp(updates.value(QStringLiteral("tabBoxOrderMinimized")).toInt(), 0, 1);
    }
    if (updates.contains(QStringLiteral("tabBoxAltLayout"))) {
        next.tabBoxAltLayout = updates.value(QStringLiteral("tabBoxAltLayout")).toString().trimmed();
    }
    if (updates.contains(QStringLiteral("tabBoxAltCurrentDesktopOnly"))) {
        next.tabBoxAltCurrentDesktopOnly = updates.value(QStringLiteral("tabBoxAltCurrentDesktopOnly")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxAltOneWindowPerApp"))) {
        next.tabBoxAltOneWindowPerApp = updates.value(QStringLiteral("tabBoxAltOneWindowPerApp")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxAltSwitchingMode"))) {
        next.tabBoxAltSwitchingMode = std::clamp(updates.value(QStringLiteral("tabBoxAltSwitchingMode")).toInt(), 0, 1);
    }
    if (updates.contains(QStringLiteral("tabBoxCustomStyle"))) {
        const QString st = updates.value(QStringLiteral("tabBoxCustomStyle")).toString().trimmed().toLower();
        if (st == QLatin1StringView("grid") || st == QLatin1StringView("list") || st == QLatin1StringView("dock")) {
            next.tabBoxCustomStyle = st;
        }
    }
    if (updates.contains(QStringLiteral("tabBoxCustomPosition"))) {
        const QString pos = updates.value(QStringLiteral("tabBoxCustomPosition")).toString().trimmed().toLower();
        if (pos == QLatin1StringView("center") || pos == QLatin1StringView("top") ||
            pos == QLatin1StringView("bottom") || pos == QLatin1StringView("left") ||
            pos == QLatin1StringView("right")) {
            next.tabBoxCustomPosition = pos;
        }
    }
    if (updates.contains(QStringLiteral("tabBoxCustomThumbWidth"))) {
        next.tabBoxCustomThumbWidth =
            std::clamp(updates.value(QStringLiteral("tabBoxCustomThumbWidth")).toInt(), 160, 340);
    }
    if (updates.contains(QStringLiteral("tabBoxCustomShowNumbers"))) {
        next.tabBoxCustomShowNumbers = updates.value(QStringLiteral("tabBoxCustomShowNumbers")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxCustomShowClose"))) {
        next.tabBoxCustomShowClose = updates.value(QStringLiteral("tabBoxCustomShowClose")).toBool();
    }
    if (updates.contains(QStringLiteral("tabBoxCustomDimMinimized"))) {
        next.tabBoxCustomDimMinimized = updates.value(QStringLiteral("tabBoxCustomDimMinimized")).toBool();
    }
    if (updates.contains(QStringLiteral("desktopBarEdge"))) {
        const QString edge = updates.value(QStringLiteral("desktopBarEdge")).toString().trimmed().toLower();
        if (edge == QLatin1StringView("top") || edge == QLatin1StringView("bottom") ||
            edge == QLatin1StringView("left") || edge == QLatin1StringView("right")) {
            next.desktopBarEdge = edge;
        }
    }
    if (updates.contains(QStringLiteral("easySnapMode"))) {
        const QString mode = updates.value(QStringLiteral("easySnapMode")).toString().trimmed().toLower();
        if (mode == QLatin1StringView("off") || mode == QLatin1StringView("top-bar") ||
            mode == QLatin1StringView("overlay")) {
            next.easySnapMode = mode;
        }
    }
    if (updates.contains(QStringLiteral("electricBorderTiling"))) {
        next.electricBorderTiling = updates.value(QStringLiteral("electricBorderTiling")).toBool();
    }

    QString err;
    const bool usesCustomTabBox = next.tabBoxLayout == QLatin1StringView(DesktopGridIO::kCustomTabBoxThemeId) ||
                                  next.tabBoxAltLayout == QLatin1StringView(DesktopGridIO::kCustomTabBoxThemeId) ||
                                  updates.contains(QStringLiteral("tabBoxCustomStyle")) ||
                                  updates.contains(QStringLiteral("tabBoxCustomPosition")) ||
                                  updates.contains(QStringLiteral("tabBoxCustomThumbWidth")) ||
                                  updates.contains(QStringLiteral("tabBoxCustomShowNumbers")) ||
                                  updates.contains(QStringLiteral("tabBoxCustomShowClose")) ||
                                  updates.contains(QStringLiteral("tabBoxCustomDimMinimized"));
    if (usesCustomTabBox && !DesktopGridIO::installCustomTabBoxTheme(m_kwinTabBoxDir, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    if (!DesktopGridIO::writeViewportSettings(m_kwinRcPath, m_desktopBarConfigPath, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    m_viewport = std::move(next);
    reconfigureKWin();
    Q_EMIT viewportSettingsChanged();
    Q_EMIT statusBannerRequested(i18n("Your settings are applied."), false);
    return true;
}

void DesktopGridModule::readOverview() {
    m_overviewEnabled = OverviewEffect::isEnabled(m_kwinRcPath) && OverviewEffect::isInstalled(m_kwinEffectsDir);
    m_overview = OverviewEffect::readSettings(m_kwinRcPath);
    if (!m_overviewEnabled) {
        m_overview.screenEdge =
            OverviewEffect::screenEdgeFromPlasma(OverviewEffect::readPlasmaScreenEdge(m_kwinRcPath));
    }
}

bool DesktopGridModule::applyOverview(const QVariantMap& settings) {
    const QString pluginId = QString::fromLatin1(OverviewEffect::kPluginId);
    const OverviewSettings next = m_overview.with(settings);
    QString err;
    const auto fail = [this](const QString& message) {
        Q_EMIT statusBannerRequested(message, true);
        return false;
    };

    if (!OverviewEffect::writeSettings(m_kwinRcPath, next, &err)) {
        return fail(err);
    }
    if (m_overviewEnabled) {
        m_overview = next;
        if (m_useDbus) {
            KWinSession::reconfigureEffect(pluginId);
        }
        Q_EMIT overviewChanged();
        Q_EMIT statusBannerRequested(i18n("Your overview is updated."), false);
        return true;
    }

    const QString plasmaAction = QString::fromLatin1(OverviewEffect::kPlasmaActionId);
    const QString action = QString::fromLatin1(OverviewEffect::kActionId);
    PlasmaOverviewTriggers plasma;
    plasma.screenEdge = OverviewEffect::readPlasmaScreenEdge(m_kwinRcPath);
    if (m_useDbus) {
        const std::optional<QStringList> keys = KWinSession::shortcutKeys(plasmaAction);
        if (!keys) {
            return fail(i18n("Could not read the shortcut of Plasma's Overview."));
        }
        plasma.keys = *keys;
    }
    plasma = OverviewEffect::withHeldTriggers(plasma, m_overviewTriggersPath);
    if (!OverviewEffect::install(m_kwinEffectsDir, &err) ||
        !OverviewEffect::saveTriggers(m_overviewTriggersPath, plasma, &err) ||
        !OverviewEffect::writeEnabled(m_kwinRcPath, true, plasma, &err)) {
        releaseOverview(plasma, nullptr);
        return fail(err);
    }

    if (m_useDbus) {
        // KDE refuses a key that is still in use, so Plasma's Overview has to let go of it first.
        KWinSession::setShortcutKeys(plasmaAction, {});
        KWinSession::reconfigureEffect(QStringLiteral("overview"));
        KWinSession::forgetShortcuts(action);
        if (!KWinSession::loadEffect(pluginId) || !KWinSession::setShortcutKeys(action, plasma.keys)) {
            releaseOverview(plasma, nullptr);
            // During its first 20 seconds KWin does not notice newly installed effects.
            return fail(i18n("KWin could not load the new overview, so Plasma's Overview stays in place. If you have "
                             "only just logged in, try again in half a minute."));
        }
    }

    m_viewport = DesktopGridIO::readViewportSettings(m_kwinRcPath, m_desktopBarConfigPath);
    m_overviewEnabled = true;
    m_overview = next;
    Q_EMIT viewportSettingsChanged();
    Q_EMIT overviewChanged();
    Q_EMIT statusBannerRequested(plasma.keys.isEmpty()
                                     ? i18n("Your overview is ready. Give it a key on the Shortcuts page.")
                                     : i18n("Your overview is ready. Press %1 to open it.", plasma.keys.first()),
                                 false);
    return true;
}

bool DesktopGridModule::releaseOverview(const PlasmaOverviewTriggers& plasma, QString* errorOut) {
    const bool ok = OverviewEffect::writeEnabled(m_kwinRcPath, false, plasma, errorOut);
    bool keysReturned = true;
    if (m_useDbus) {
        KWinSession::unloadEffect(QString::fromLatin1(OverviewEffect::kPluginId));
        KWinSession::forgetShortcuts(QString::fromLatin1(OverviewEffect::kActionId));
        keysReturned = KWinSession::setShortcutKeys(QString::fromLatin1(OverviewEffect::kPlasmaActionId), plasma.keys);
        KWinSession::reconfigureEffect(QStringLiteral("overview"));
    }
    if (ok && keysReturned) {
        QFile::remove(m_overviewTriggersPath);
    }
    return ok;
}

bool DesktopGridModule::restorePlasmaOverview() {
    if (!m_overviewEnabled) {
        return true;
    }
    QString err;
    if (!releaseOverview(OverviewEffect::loadTriggers(m_overviewTriggersPath), &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    m_viewport = DesktopGridIO::readViewportSettings(m_kwinRcPath, m_desktopBarConfigPath);
    readOverview();
    Q_EMIT viewportSettingsChanged();
    Q_EMIT overviewChanged();
    Q_EMIT statusBannerRequested(i18n("Plasma's own Overview is back. Your design is kept for next time."), false);
    return true;
}

void DesktopGridModule::rebuildCustomSnapLayoutsVariantList() {
    QVariantList list;
    list.reserve(m_customSnapLayouts.size());
    for (const CustomSnapLayout& layout : m_customSnapLayouts) {
        const QVector<SnapZoneRect> zones = DesktopGridIO::flattenSnapZones(layout.tilesJson);
        list.append(QVariantMap{
            {QStringLiteral("id"), layout.id},
            {QStringLiteral("name"), layout.name},
            {QStringLiteral("tilesJson"), layout.tilesJson},
            {QStringLiteral("zoneShortcuts"), layout.zoneShortcuts},
            {QStringLiteral("zoneCount"), static_cast<int>(zones.size())},
        });
    }
    m_customSnapLayoutsVariant = std::move(list);
}

QString DesktopGridModule::tilesJsonForPreset(const QString& presetId) const {
    return DesktopGridIO::tilesJsonForPreset(presetId);
}

QVariantList DesktopGridModule::previewSnapZones(const QString& tilesJson) const {
    const QVector<SnapZoneRect> zones = DesktopGridIO::flattenSnapZones(tilesJson);
    QVariantList out;
    out.reserve(zones.size());
    for (const SnapZoneRect& z : zones) {
        out.append(QVariantMap{
            {QStringLiteral("index"), z.index},
            {QStringLiteral("x"), z.x},
            {QStringLiteral("y"), z.y},
            {QStringLiteral("width"), z.width},
            {QStringLiteral("height"), z.height},
        });
    }
    return out;
}

bool DesktopGridModule::applyCustomSnapLayout(const QString& tilesJson, const QStringList& zoneShortcuts,
                                              const QString& targetDesktopId) {
    return applyMonitorSnapLayout(QString(), tilesJson, zoneShortcuts, targetDesktopId);
}

bool DesktopGridModule::saveCustomSnapLayout(const QString& id, const QString& name, const QString& tilesJson,
                                             const QStringList& zoneShortcuts) {
    const QString cleanName = name.trimmed();
    if (cleanName.isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Enter a name for the custom snap zone layout."), true);
        return false;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(tilesJson.toUtf8());
    if (!doc.isObject() || doc.object().value(QStringLiteral("tiles")).toArray().isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Snap zone layout must contain at least one tile zone."), true);
        return false;
    }

    // Only the name decides what is overwritten: saving an opened layout under a new name makes a copy.
    const auto sameName = [&cleanName](const CustomSnapLayout& l) {
        return QString::compare(l.name, cleanName, Qt::CaseInsensitive) == 0;
    };
    const auto existing = std::ranges::find_if(m_customSnapLayouts, sameName);
    const bool idTaken =
        std::ranges::any_of(m_customSnapLayouts, [&id](const CustomSnapLayout& l) { return l.id == id.trimmed(); });

    CustomSnapLayout layout;
    layout.id = id.trimmed();
    if (existing != m_customSnapLayouts.end()) {
        layout.id = existing->id;
    } else if (layout.id.isEmpty() || idTaken) {
        layout.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }
    layout.name = cleanName;
    layout.tilesJson = QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
    layout.zoneShortcuts = zoneShortcuts;

    if (existing != m_customSnapLayouts.end()) {
        *existing = std::move(layout);
    } else {
        m_customSnapLayouts.push_back(std::move(layout));
    }

    QString err;
    if (!DesktopGridIO::saveCustomSnapLayouts(m_snapLayoutsPath, m_customSnapLayouts, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    rebuildCustomSnapLayoutsVariantList();
    Q_EMIT customSnapLayoutsChanged();
    Q_EMIT statusBannerRequested(i18n("Saved custom snap zone layout \"%1\".", cleanName), false);
    return true;
}

bool DesktopGridModule::deleteCustomSnapLayout(const QString& layoutId) {
    const qsizetype removed =
        m_customSnapLayouts.removeIf([&layoutId](const CustomSnapLayout& l) { return l.id == layoutId; });
    if (removed == 0) {
        return false;
    }
    QString err;
    if (!DesktopGridIO::saveCustomSnapLayouts(m_snapLayoutsPath, m_customSnapLayouts, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    rebuildCustomSnapLayoutsVariantList();
    Q_EMIT customSnapLayoutsChanged();
    return true;
}

bool DesktopGridModule::applyEasySnap(const QString& mode, bool electricBorderTiling, const QString& tilesJson) {
    const QString cleanMode = mode.trimmed().toLower();
    if (cleanMode != QLatin1StringView("off") && cleanMode != QLatin1StringView("top-bar") &&
        cleanMode != QLatin1StringView("overlay")) {
        Q_EMIT statusBannerRequested(i18n("Unknown Easy Snap mode \"%1\".", mode), true);
        return false;
    }

    DesktopViewportSettings next = DesktopGridIO::readViewportSettings(m_kwinRcPath, m_desktopBarConfigPath);
    next.easySnapMode = cleanMode;
    next.electricBorderTiling = electricBorderTiling;

    QString err;
    if (!DesktopGridIO::writeViewportSettings(m_kwinRcPath, m_desktopBarConfigPath, next, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }
    m_viewport = std::move(next);

    const bool hasSharedLayout = std::ranges::any_of(
        m_snapAssignments, [](const SnapAssignment& a) { return a.output.isEmpty() && a.desktopId.isEmpty(); });
    if (cleanMode != QLatin1StringView("off") && !hasSharedLayout) {
        // Nothing covers every monitor yet, so use the given layout wherever no other one applies.
        const QString tiles = tilesJson.trimmed().isEmpty()
                                  ? DesktopGridIO::tilesJsonForPreset(QStringLiteral("ultrawide-focus"))
                                  : tilesJson.trimmed();
        m_snapAssignments.prepend(
            SnapAssignment{.output = {}, .desktopId = {}, .tilesJson = tiles, .zoneShortcuts = {}});
        if (!DesktopGridIO::saveSnapAssignments(m_snapAssignmentsPath, m_snapAssignments, &err)) {
            Q_EMIT statusBannerRequested(err, true);
            return false;
        }
    }
    if (!installSnapScripts(&err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    Q_EMIT viewportSettingsChanged();
    if (cleanMode == QLatin1StringView("top-bar")) {
        Q_EMIT statusBannerRequested(
            i18n("Easy Snap enabled (Top-Edge Snap Bar) — drag any window to the top edge without holding Shift."),
            false);
    } else if (cleanMode == QLatin1StringView("overlay")) {
        Q_EMIT statusBannerRequested(i18n("Easy Snap enabled (Full-Screen Overlay) — drag any window directly into "
                                          "your custom zones without Shift."),
                                     false);
    } else {
        Q_EMIT statusBannerRequested(i18n("Easy Snap disabled (classic Shift+drag tiling active)."), false);
    }
    return true;
}

QString DesktopGridModule::formatKeyEvent(int key, int modifiers) const {
    return portableKeySequence(key, modifiers);
}

void DesktopGridModule::rebuildMonitorsVariantList() {
    const QHash<QString, QString> uuids = DesktopGridIO::readKWinOutputUuids(m_kwinOutputConfigPath);
    const QList<QScreen*> screens = QGuiApplication::screens();
    const QScreen* primary = QGuiApplication::primaryScreen();

    QVariantList list;
    int idx = 1;
    for (const QScreen* scr : screens) {
        if (scr == nullptr) {
            continue;
        }
        const QString name = scr->name().trimmed();
        const QRect geo = scr->geometry();
        const QString modelStr = scr->model().trimmed();
        const QString label = modelStr.isEmpty() ? i18n("Monitor %1 (%2)", idx, name) : i18n("%1 (%2)", modelStr, name);
        list.append(QVariantMap{
            {QStringLiteral("index"), idx},
            {QStringLiteral("name"), name},
            {QStringLiteral("label"), label},
            {QStringLiteral("width"), geo.width()},
            {QStringLiteral("height"), geo.height()},
            {QStringLiteral("resolution"), QStringLiteral("%1×%2").arg(geo.width()).arg(geo.height())},
            {QStringLiteral("isPrimary"), scr == primary},
            {QStringLiteral("outputUuid"), uuids.value(name)},
            {QStringLiteral("hasCustomLayout"),
             std::ranges::any_of(m_snapAssignments, [&name](const SnapAssignment& a) { return a.output == name; })},
        });
        ++idx;
    }
    m_monitorsVariant = std::move(list);
    Q_EMIT monitorsChanged();
}

QVariantMap DesktopGridModule::monitorSnapLayout(const QString& outputName) const {
    const QString output = outputName == QLatin1StringView("__all__") ? QString() : outputName.trimmed();
    const SnapAssignment layout = effectiveSnapLayout(output, currentDesktopId());

    QString tilesJson = layout.tilesJson;
    if (tilesJson.isEmpty()) {
        for (const VirtualDesktopItem& d : m_state.desktops) {
            if (d.isCurrent) {
                tilesJson = d.tilesJson;
            }
        }
    }
    if (tilesJson.isEmpty()) {
        tilesJson = DesktopGridIO::tilesJsonForPreset(QStringLiteral("ultrawide-focus")); // KWin's default
    }

    const bool hasCustom = std::ranges::any_of(m_snapAssignments, [&output, this](const SnapAssignment& a) {
        return a.output == output && (a.desktopId.isEmpty() || a.desktopId == currentDesktopId());
    });
    return {
        {QStringLiteral("hasCustom"), hasCustom},
        {QStringLiteral("tilesJson"), tilesJson},
        {QStringLiteral("zoneShortcuts"), layout.zoneShortcuts},
    };
}

bool DesktopGridModule::applyMonitorSnapLayout(const QString& outputName, const QString& tilesJson,
                                               const QStringList& zoneShortcuts, const QString& targetDesktopId) {
    if (DesktopGridIO::flattenSnapZones(tilesJson).isEmpty()) {
        Q_EMIT statusBannerRequested(i18n("Snap zone layout must contain at least one tile zone."), true);
        return false;
    }

    const QString output = outputName == QLatin1StringView("__all__") ? QString() : outputName.trimmed();
    if (!applySnapAssignments({SnapAssignment{
            .output = output,
            .desktopId = targetDesktopId.trimmed(),
            .tilesJson = tilesJson,
            .zoneShortcuts = zoneShortcuts,
        }})) {
        return false;
    }
    Q_EMIT statusBannerRequested(output.isEmpty()
                                     ? i18n("Applied custom snap zones to KWin (Shift+drag or use your zone hotkeys).")
                                     : i18n("Applied custom snap zones specifically to monitor %1.", output),
                                 false);
    return true;
}

void DesktopGridModule::captureWindowSize() {
    if (m_capturingWindow) {
        return;
    }
    if (!m_useDbus) {
        Q_EMIT statusBannerRequested(i18n("Window picking requires a live KWin session."), true);
        return;
    }
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        Q_EMIT statusBannerRequested(i18n("Could not connect to KWin over session D-Bus."), true);
        return;
    }

    m_capturingWindow = true;
    Q_EMIT capturingWindowChanged();
    Q_EMIT statusBannerRequested(i18n("Click any open window on your desktop to capture its exact size…"), false);

    QDBusMessage msg =
        QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QStringLiteral("/KWin"),
                                       QStringLiteral("org.kde.KWin"), QStringLiteral("queryWindowInfo"));
    const QDBusPendingCall call = bus.asyncCall(msg, 30000);
    auto* watcher = new QDBusPendingCallWatcher(call, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* w) {
        w->deleteLater();
        m_capturingWindow = false;
        Q_EMIT capturingWindowChanged();

        const QDBusPendingReply<QVariantMap> reply = *w;
        if (reply.isError()) {
            Q_EMIT statusBannerRequested(i18n("Window capture cancelled."), false);
            return;
        }
        const QVariantMap info = reply.value();
        const int winW = static_cast<int>(std::lround(info.value(QStringLiteral("width")).toDouble()));
        const int winH = static_cast<int>(std::lround(info.value(QStringLiteral("height")).toDouble()));
        const int winX = static_cast<int>(std::lround(info.value(QStringLiteral("x")).toDouble()));
        const int winY = static_cast<int>(std::lround(info.value(QStringLiteral("y")).toDouble()));
        if (winW <= 0 || winH <= 0) {
            Q_EMIT statusBannerRequested(i18n("No window selected."), true);
            return;
        }

        // Find the monitor containing this window so we can infer its closest alignment
        QRect screenGeo(0, 0, 1920, 1080);
        const QPoint center(winX + (winW / 2), winY + (winH / 2));
        for (const QScreen* scr : QGuiApplication::screens()) {
            if (scr != nullptr && scr->geometry().contains(center)) {
                screenGeo = scr->availableGeometry();
                break;
            }
        }
        const QString alignment = DesktopGridIO::detectWindowAlignment(
            winX, winY, winW, winH, screenGeo.x(), screenGeo.y(), screenGeo.width(), screenGeo.height());

        QString appTitle = info.value(QStringLiteral("resourceClass")).toString().trimmed();
        if (appTitle.isEmpty()) {
            appTitle = info.value(QStringLiteral("caption")).toString().trimmed();
        }
        if (!appTitle.isEmpty()) {
            appTitle[0] = appTitle[0].toUpper();
            if (appTitle.size() > 20) {
                appTitle.truncate(20);
            }
        } else {
            appTitle = i18n("Window");
        }

        const QString suggestedName = i18n("%1 (%2×%3)", appTitle, winW, winH);
        Q_EMIT windowSizeCaptured(QVariantMap{
            {QStringLiteral("width"), winW},
            {QStringLiteral("height"), winH},
            {QStringLiteral("x"), winX},
            {QStringLiteral("y"), winY},
            {QStringLiteral("alignment"), alignment},
            {QStringLiteral("suggestedName"), suggestedName},
            {QStringLiteral("caption"), info.value(QStringLiteral("caption")).toString()},
        });
        Q_EMIT statusBannerRequested(i18n("Captured %1×%2 from \"%3\" (%4).", winW, winH, appTitle, alignment), false);
    });
}

} // namespace PlasmaQoL
