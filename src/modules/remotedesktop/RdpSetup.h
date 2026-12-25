// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QString>

namespace PlasmaQoL {

/// How Plasma's RDP server (KRDP) shows this PC's monitors.
struct RdpSetup {
    enum class Mode {
        Plasma,      ///< The way Plasma starts it: all monitors in one picture
        OneMonitor,  ///< One monitor, which can be swapped while someone is connected
        EachMonitor, ///< Every monitor on a port of its own
    };

    Mode mode = Mode::Plasma;
    QString monitor; ///< The monitor to show, by connector name such as "DP-1"
};

namespace RdpSetupIO {

inline constexpr const char* kServerUnit = "app-org.kde.krdpserver.service";
inline constexpr const char* kSwitchService = "io.github.joshjarm.plasmaqol.rdp";
inline constexpr const char* kSwitchPath = "/RemoteDesktop";
inline constexpr const char* kSwitchInterface = "io.github.joshjarm.plasmaqol.RemoteDesktop";

QString modeId(RdpSetup::Mode mode);
/// Unknown ids mean Plasma's own way.
RdpSetup::Mode modeFromId(const QString& id);

QString setupPath(const QString& configDir);
RdpSetup load(const QString& configDir);
bool save(const QString& configDir, const RdpSetup& setup);

/// The systemd override that makes Plasma's RDP service start the switch instead of the server.
/// It has to stay the same service: the desktop portal knows by its name that it may show the screen without asking.
QString dropInPath(const QString& configDir);
QByteArray dropIn(const QString& switchProgram);

/// Settings of the server itself, from System Settings.
quint16 listenPort(const QString& configDir);
bool usesVirtualMonitor(const QString& configDir);

} // namespace RdpSetupIO

} // namespace PlasmaQoL
