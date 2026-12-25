// SPDX-License-Identifier: GPL-3.0-or-later

#include "KWinSession.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeySequence>
#include <QList>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>

/// A key sequence as KGlobalAccel sends it: four key codes, unused ones are 0.
struct KWinSessionKeySequence {
    QList<int> codes;
};

static QDBusArgument& operator<<(QDBusArgument& arg, const KWinSessionKeySequence& sequence) {
    arg.beginStructure();
    arg << sequence.codes;
    arg.endStructure();
    return arg;
}

static const QDBusArgument& operator>>(const QDBusArgument& arg, KWinSessionKeySequence& sequence) {
    arg.beginStructure();
    arg >> sequence.codes;
    arg.endStructure();
    return arg; // NOLINT(bugprone-return-const-ref-from-parameter)
}

namespace PlasmaQoL::KWinSession {

namespace {

constexpr int kTimeoutMs = 1500;
constexpr int kFileLifetimeMs = 5000; // KWin reads a script after the call that starts it has returned

QDBusMessage scriptingCall(const QString& method) {
    return QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"),
                                          QStringLiteral("org.kde.kwin.Scripting"), method);
}

QDBusMessage shortcutCall(const QString& method, const QString& action) {
    qDBusRegisterMetaType<KWinSessionKeySequence>();
    qDBusRegisterMetaType<QList<KWinSessionKeySequence>>();
    QDBusMessage msg =
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/kglobalaccel"),
                                       QStringLiteral("org.kde.KGlobalAccel"), method);
    msg << QStringList{QStringLiteral("kwin"), action, QStringLiteral("KWin"), action};
    return msg;
}

QDBusMessage effectsCall(const QString& method, const QString& pluginId) {
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/Effects"),
                                                      QStringLiteral("org.kde.kwin.Effects"), method);
    msg << pluginId;
    return msg;
}

QString uniqueName(const QString& base) {
    static int counter = 0;
    return QStringLiteral("%1-%2-%3").arg(base).arg(QCoreApplication::applicationPid()).arg(++counter);
}

/// Write a script to a folder of its own and return its path, or an empty string if that failed.
/// KWin's QML engine remembers both the files it has loaded and the contents of the folders they came from, so changed
/// contents need a new path in a new folder.
QString writeRuntimeFile(const QString& folder, const QString& fileName, const QByteArray& content) {
    const QString runtimeDir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (runtimeDir.isEmpty() || !QDir(runtimeDir).mkpath(folder)) {
        return {};
    }
    QString path = QDir(runtimeDir).filePath(folder + QLatin1Char('/') + fileName);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit()) {
        return {};
    }
    return path;
}

void removeRuntimeFile(const QString& path) {
    if (!path.isEmpty()) {
        QFile::remove(path);
        QDir().rmdir(QFileInfo(path).path());
    }
}

bool load(const QString& method, const QString& path, const QString& pluginId) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage msg = scriptingCall(method);
    msg << path << pluginId;
    const QDBusReply<int> loaded = bus.call(msg, QDBus::Block, kTimeoutMs);
    if (!loaded.isValid() || loaded.value() < 0) {
        return false;
    }
    bus.asyncCall(scriptingCall(QStringLiteral("start")));
    return true;
}

} // namespace

void forgetShortcuts(const QString& prefix) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (prefix.isEmpty() || !bus.isConnected()) {
        return;
    }

    const QString service = QStringLiteral("org.kde.kglobalaccel");
    const QDBusReply<QStringList> names =
        bus.call(QDBusMessage::createMethodCall(service, QStringLiteral("/component/kwin"),
                                                QStringLiteral("org.kde.kglobalaccel.Component"),
                                                QStringLiteral("shortcutNames")),
                 QDBus::Block, kTimeoutMs);
    if (!names.isValid()) {
        return;
    }

    for (const QString& name : names.value()) {
        if (!name.startsWith(prefix)) {
            continue;
        }
        QDBusMessage msg =
            QDBusMessage::createMethodCall(service, QStringLiteral("/kglobalaccel"),
                                           QStringLiteral("org.kde.KGlobalAccel"), QStringLiteral("unregister"));
        msg << QStringLiteral("kwin") << name;
        bus.call(msg, QDBus::Block, kTimeoutMs);
    }
}

std::optional<QStringList> shortcutKeys(const QString& action) {
    const QDBusReply<QList<KWinSessionKeySequence>> reply = QDBusConnection::sessionBus().call(
        shortcutCall(QStringLiteral("shortcutKeys"), action), QDBus::Block, kTimeoutMs);
    if (!reply.isValid()) {
        return std::nullopt;
    }
    QStringList keys;
    for (const KWinSessionKeySequence& sequence : reply.value()) {
        const auto code = [&sequence](qsizetype i) { return sequence.codes.value(i, 0); };
        const QKeySequence parsed(code(0), code(1), code(2), code(3));
        if (!parsed.isEmpty()) {
            keys.append(parsed.toString(QKeySequence::PortableText));
        }
    }
    return keys;
}

bool setShortcutKeys(const QString& action, const QStringList& keys) {
    QList<KWinSessionKeySequence> sequences;
    for (const QString& key : keys) {
        const QKeySequence parsed = QKeySequence::fromString(key, QKeySequence::PortableText);
        KWinSessionKeySequence sequence{{0, 0, 0, 0}};
        for (int i = 0; i < parsed.count(); ++i) {
            sequence.codes[i] = parsed[static_cast<uint>(i)].toCombined();
        }
        if (!parsed.isEmpty()) {
            sequences.append(sequence);
        }
    }
    QDBusMessage msg = shortcutCall(QStringLiteral("setForeignShortcutKeys"), action);
    msg << QVariant::fromValue(sequences);
    return QDBusConnection::sessionBus().call(msg, QDBus::Block, kTimeoutMs).type() != QDBusMessage::ErrorMessage;
}

bool reconfigure() {
    return QDBusConnection::sessionBus().send(
        QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"),
                                       QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")));
}

bool loadEffect(const QString& pluginId) {
    const QDBusReply<bool> loaded = QDBusConnection::sessionBus().call(
        effectsCall(QStringLiteral("loadEffect"), pluginId), QDBus::Block, kTimeoutMs * 4);
    return loaded.isValid() && loaded.value();
}

void unloadEffect(const QString& pluginId) {
    QDBusConnection::sessionBus().call(effectsCall(QStringLiteral("unloadEffect"), pluginId), QDBus::Block, kTimeoutMs);
}

void reconfigureEffect(const QString& pluginId) {
    QDBusConnection::sessionBus().call(effectsCall(QStringLiteral("reconfigureEffect"), pluginId), QDBus::Block,
                                       kTimeoutMs);
}

bool runOnce(const QString& name, const QByteArray& script) {
    const QString pluginId = uniqueName(name);
    const QString path = writeRuntimeFile(pluginId, QStringLiteral("main.js"), script);
    if (path.isEmpty() || !load(QStringLiteral("loadScript"), path, pluginId)) {
        removeRuntimeFile(path);
        return false;
    }

    QTimer::singleShot(kFileLifetimeMs, qApp, [path, pluginId] {
        QDBusMessage unload = scriptingCall(QStringLiteral("unloadScript"));
        unload << pluginId;
        QDBusConnection::sessionBus().asyncCall(unload);
        removeRuntimeFile(path);
    });
    return true;
}

void reloadScript(const QString& pluginId, const QString& file, const QString& actionPrefix) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage unload = scriptingCall(QStringLiteral("unloadScript"));
    unload << pluginId;
    bus.call(unload, QDBus::Block, kTimeoutMs);
    forgetShortcuts(actionPrefix);

    if (file.isEmpty()) {
        return;
    }
    if (!file.endsWith(QLatin1StringView(".qml"))) {
        load(QStringLiteral("loadScript"), file, pluginId);
        return;
    }

    QFile source(file);
    if (!source.open(QIODevice::ReadOnly)) {
        return;
    }
    const QString copy = writeRuntimeFile(uniqueName(pluginId), QStringLiteral("main.qml"), source.readAll());
    if (!copy.isEmpty()) {
        load(QStringLiteral("loadDeclarativeScript"), copy, pluginId);
        QTimer::singleShot(kFileLifetimeMs, qApp, [copy] { removeRuntimeFile(copy); });
    }
}

} // namespace PlasmaQoL::KWinSession
