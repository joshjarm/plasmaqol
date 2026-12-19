// SPDX-License-Identifier: GPL-3.0-or-later

#include "DesktopGridModule.h"

#include <algorithm>
#include <cmath>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <QUuid>

#include <KLocalizedString>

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
    m_resizePresetsPath = profFi.dir().filePath(QStringLiteral("window-resize-presets.json"));
    const QString dataLoc = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    m_kwinScriptsDir = m_useDbus && !dataLoc.isEmpty() ? QDir(dataLoc).filePath(QStringLiteral("kwin/scripts"))
                                                       : profFi.dir().filePath(QStringLiteral("kwin-scripts"));
    m_resizePresets = DesktopGridIO::loadResizePresets(m_resizePresetsPath);
    rebuildResizePresetsVariantList();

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
    QHash<QString, QPair<QString, int>> tilingByDesktop;
    for (const VirtualDesktopItem& existing : state.desktops) {
        tilingByDesktop.insert(existing.id, {existing.tilingPresetId, existing.tilePadding});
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
            const auto& [presetId, pad] = tilingByDesktop.value(d.id);
            item.tilingPresetId = presetId;
            item.tilePadding = pad;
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

    if (m_registry != nullptr) {
        m_registry->setBadgeCount(QStringLiteral("desktop-grid"), desktopCount());
    }

    Q_EMIT stateChanged();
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

    QStringList targets;
    if (!targetDesktopId.trimmed().isEmpty()) {
        targets.append(targetDesktopId.trimmed());
    } else {
        for (const VirtualDesktopItem& d : m_state.desktops) {
            targets.append(d.id);
        }
    }

    QString err;
    if (!DesktopGridIO::applyTilingLayout(m_kwinRcPath, targets, tilesJson, m_state.tilePadding, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reconfigureKWin();
    Q_EMIT statusBannerRequested(targetDesktopId.isEmpty()
                                     ? i18n("Applied tiling preset to all virtual desktops and reloaded KWin.")
                                     : i18n("Applied tiling preset to desktop and reloaded KWin."),
                                 false);
    refresh();
    return true;
}

bool DesktopGridModule::setTilePadding(int padding) {
    const int clamped = std::clamp(padding, 0, DesktopGridIO::kMaxPadding);
    if (m_state.tilePadding == clamped) {
        return true;
    }

    QString tilesJson = DesktopGridIO::tilesJsonForPreset(m_state.activeTilingPresetId);
    if (tilesJson.isEmpty()) {
        tilesJson = DesktopGridIO::tilesJsonForPreset(QStringLiteral("ultrawide-focus"));
    }

    QStringList allIds;
    for (const VirtualDesktopItem& d : m_state.desktops) {
        allIds.append(d.id);
    }

    QString err;
    if (!DesktopGridIO::applyTilingLayout(m_kwinRcPath, allIds, tilesJson, clamped, &err)) {
        Q_EMIT statusBannerRequested(err, true);
        return false;
    }

    reconfigureKWin();
    Q_EMIT statusBannerRequested(i18n("Updated Plasma Quick Tiling padding to %1 px.", clamped), false);
    refresh();
    return true;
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
    Q_EMIT statusBannerRequested(i18n("Saved Desktop Grid profile \"%1\".", clean), false);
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

    const QString tilesJson = DesktopGridIO::tilesJsonForPreset(prof.tilingPresetId);
    if (!tilesJson.isEmpty()) {
        QStringList allIds;
        for (const VirtualDesktopItem& d : m_state.desktops) {
            allIds.append(d.id);
        }
        DesktopGridIO::applyTilingLayout(m_kwinRcPath, allIds, tilesJson, prof.tilePadding);
        reconfigureKWin();
    }

    refresh();
    Q_EMIT statusBannerRequested(i18n("Applied Desktop Grid profile \"%1\".", prof.name), false);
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
    Q_EMIT statusBannerRequested(i18n("Deleted Desktop Grid profile."), false);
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

    int imported = 0;
    for (const DesktopGridProfile& incoming : parsed.profiles) {
        bool updated = false;
        for (DesktopGridProfile& existing : m_profiles) {
            if (existing.id == incoming.id ||
                QString::compare(existing.name, incoming.name, Qt::CaseInsensitive) == 0) {
                existing = incoming;
                updated = true;
                break;
            }
        }
        if (!updated) {
            m_profiles.push_back(incoming);
        }
        ++imported;
    }

    QString err;
    if (!DesktopGridIO::saveProfiles(m_profilesPath, m_profiles, &err)) {
        return {{QStringLiteral("ok"), false}, {QStringLiteral("error"), err}};
    }

    rebuildProfilesVariantList();
    Q_EMIT profilesChanged();
    return {
        {QStringLiteral("ok"), true},
        {QStringLiteral("imported"), imported},
    };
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

    if (m_useDbus) {
        QDBusConnection bus = QDBusConnection::sessionBus();
        if (bus.isConnected()) {
            // Unload existing script instance (if loaded) and restart KWin scripting so updated hotkeys take effect.
            QDBusMessage unloadMsg = QDBusMessage::createMethodCall(
                QString::fromLatin1(kKWinService), QStringLiteral("/Scripting"),
                QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("unloadScript"));
            unloadMsg << QString::fromLatin1(DesktopGridIO::kResizeScriptPluginId);
            bus.call(unloadMsg, QDBus::Block, 1500);

            reconfigureKWin();

            QDBusMessage startMsg =
                QDBusMessage::createMethodCall(QString::fromLatin1(kKWinService), QStringLiteral("/Scripting"),
                                               QStringLiteral("org.kde.kwin.Scripting"), QStringLiteral("start"));
            bus.asyncCall(startMsg);
        }
    }

    Q_EMIT statusBannerRequested(i18np("Applied 1 Easy Window Resize hotkey preset to KWin.",
                                       "Applied %1 Easy Window Resize hotkey presets to KWin.", m_resizePresets.size()),
                                 false);
    return true;
}

} // namespace PlasmaQoL
