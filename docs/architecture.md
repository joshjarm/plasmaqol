# PlasmaQoL Architecture

PlasmaQoL has nine modules. Desktop Overview, Alt+Tab, Quick Tiling and Easy Resize share one backend, giving the sidebar twelve registered sections. The shell also hosts Settings and About.

## System overview

Only Network Shares uses the privileged transaction path. The other modules work through per-user files and desktop services. The diagram follows a share change from the shell to the helper.

```text
+-----------------------------------------------------------------------------+
|                         plasmaqol (unprivileged GUI)                        |
|                                                                             |
|  Kirigami/QML Shell (Main, Sidebar, Settings, About, TrayManager)           |
|      |                                                                      |
|      +--> Core (ModuleRegistry, SettingsStore, Notifier,                    |
|      |          Transaction, PrivilegedBroker)                              |
|      |                                                                      |
|      +--> Network Shares module (SharesModule)                              |
|             |-- Read path: MountMonitor (/etc/plasmaqol/shares.d,           |
|             |              FstabParser, MountInfoReader + POLLPRI,          |
|             |              systemd D-Bus, safe statvfs, TCP 445 probe)      |
|             |-- Discovery: NetworkDiscovery (KDNSSD + KDSoapWSDiscovery)    |
|             |-- Probing:   SmbClientProbe (smbclient -L -g -d 4 via 0600)   |
|             |-- Authoring: UnitGenerator, SystemdEscape, PlacesManager,     |
|             |              ShareProfileIO (secret-free JSON export/import)  |
|             |-- Power/Net: WakeOnLan (UDP :9 + TCP :445 wait),              |
|             |              NetworkWatcher (org.freedesktop.NetworkManager)  |
|             +-- Healing:   JournalReader (unit + kernel CIFS), ErrorDecoder |
+-----------------------------------------------------------------------------+
                                      |
                  JSON Transaction v2 on stdin (pkexec)
                                      v
+-----------------------------------------------------------------------------+
|              plasmaqol-helper (root, links Qt6::Core ONLY)                  |
|                                                                             |
|  1. Independently validates every op (IDs, unit names, mount points,        |
|     X-PlasmaQoL-Id ownership, credential sanitization).                     |
|  2. Backs up every pre-existing file to /etc/plasmaqol/backups/<ts>/        |
|     (manifest 0644, files/ 0700).                                           |
|  3. Performs SELinux-safe same-directory atomic writes (mkstemp + fchmod    |
|     + fsync + rename).                                                      |
|  4. Runs systemctl daemon-reload / enable / start / stop (simulated under   |
|     fake root in test builds).                                              |
|  5. Attempts rollback on failure using the transaction log.                  |
+-----------------------------------------------------------------------------+
```

## Build targets

The shell links the nine static QML modules and their plugins. Each module links `plasmaqol_core`, Qt Quick and KDE translation support. The table lists the main responsibilities and additional dependencies.

| Target | Responsibilities |
|---|---|
| `plasmaqol` | Kirigami shell, command palette, single-instance service, tray and autostart |
| `plasmaqol_core` | Module registry, KConfig preferences, notifications, transaction builder, `PrivilegedBroker`, key recording, `KWinSession`, and shared code for settings files (`FileUtils`, `SettingsWatcher`) and KWin packages (`KWinPackage`, `KWinRules`) |
| `plasmaqol_desktop_entries` | Shared launcher scanning and override I/O using Qt Core, KConfig and KI18n |
| `plasmaqol_shares` | Share monitoring, discovery, diagnostics and unit previews using Qt Network, D-Bus, DNSSD, KDSoap and KIO |
| `plasmaqol_desktopgrid` | Virtual desktops, tiling, resize settings and workspace profiles using KWin and KConfig |
| `plasmaqol_shortcuts` | Global and local shortcuts, key capture and conflicts using KGlobalAccel over D-Bus and the shared launcher reader |
| `plasmaqol_startmenu` | Launcher overrides, categories and favorites using the shared launcher reader and menu layout I/O |
| `plasmaqol_titlebars` | Window rules, decorations and live KWin reconfiguration |
| `plasmaqol_terminalkeys` | Konsole profiles and managed Readline and Bash snippets |
| `plasmaqol_widgets` | Companion widget catalog and per-user installation |
| `plasmaqol_activities` | Which apps belong to which activity, stored as KWin window rules |
| `plasmaqol_remotedesktop` | Remote Desktop page: chooses a monitor and controls Plasma's RDP service through systemd and D-Bus |
| `plasmaqol_rdp` | Settings, service override, relay and monitor switch, shared by the page and `plasmaqol-rdp` |
| `plasmaqol-rdp` | Runs inside Plasma's RDP service and decides which monitor viewers see. It has no QML, so it keeps working when the shell cannot start |
| `plasmaqol_suite_bundle` | Cross-module bundle import and export, readiness checks and the D-Bus KRunner provider |
| `plasmaqol_helper_core` | Qt Core transaction engine, validation, unit synthesis and rollback |
| `plasmaqol-helper` | Reads a single request from stdin, invokes the engine and returns a JSON response |

## Privileged transactions

The broker writes a version 2 request to a pipe and closes the write channel. The helper reads until EOF and rejects input errors and requests larger than 4 MiB before executing any operation. The GUI previews systemd units. The helper generates the actual unit contents from structured share data supplied to `write_share_units`.

The broker checks `/usr/local/libexec/plasmaqol/plasmaqol-helper` first and then `/usr/libexec/plasmaqol/plasmaqol-helper`. The shell installer uses the local path. The RPM uses the system path and binds its polkit action to that executable. CMake installs the helper under `libexec/plasmaqol` relative to the prefix only when fake-root support is disabled.

## Generated KWin packages

Desktop features that must react inside the compositor are installed as KWin 6 packages under `~/.local/share/kwin/`. Each one is written again when its settings change, so manual edits are lost.

| Package | Written by | Purpose |
|---|---|---|
| `scripts/plasmaqol-easy-resize` | `DesktopGridIO` | Resize and align the active window from a global hotkey |
| `scripts/plasmaqol-snap-zones` | `DesktopGridIO` | Move the active window into a numbered snap zone |
| `scripts/plasmaqol-easy-snap` | `DesktopGridIO` | QML overlay for snapping by dragging without Shift |
| `scripts/plasmaqol-app-shortcuts` | `LocalShortcutsIO` | Run a command only while its target app is focused |
| `tabbox/plasmaqol_custom` | `DesktopGridIO` | Custom Alt+Tab layout |
| `effects/plasmaqol-overview` | `OverviewEffect` | The overview that replaces Plasma's |

KWin scripts cannot start processes. An app-specific shortcut therefore asks `kglobalaccel` to launch a matching `net.local.plasmaqol-scoped-*.desktop` entry. These entries live in `~/.local/share/kglobalaccel`, because KDE loads that folder at every login even for entries without a key. It skips files marked `NoDisplay`.

The scripts are generated. The overview and the Alt+Tab layout are ordinary files in `src/modules/desktopgrid/overview` and `switcher`. The overview's settings are in `[Effect-plasmaqol-overview]` in `kwinrc`. Window placement is plain JavaScript without KWin types (`contents/code/layout.js`), so the settings page uses the same code for its preview and the tests can run it directly.

When the overview is switched on, `DesktopGridModule` saves the keys and screen edge of Plasma's Overview in `~/.config/plasmaqol/plasma-overview.json`, clears them, loads the effect and gives it the same keys. This order matters, because KDE does not assign a key that is still in use. If KWin cannot load the effect, everything is put back. The file is deleted once Plasma has its keys again, so it also shows that they still have to be returned after someone switches the effect off in System Settings.

`KWinSession` applies changes to the running session. Six KWin behaviors shape it:

- **Saved keys win:** The key passed to `registerShortcut` is only a default. KDE prefers the key it saved for the same action, so old actions are unregistered before a script is loaded again.
- **QML is cached:** KWin keeps one QML engine, which remembers every file and folder it has loaded from. Changed QML is therefore loaded from a copy in a new folder under `$XDG_RUNTIME_DIR`.
- **New effects take a moment:** For about 20 seconds after it starts, KWin does not notice newly installed effects. An updated effect is loaded at the next login.
- **One full-screen effect at a time:** While the desktop switch animation plays, KWin does not show another effect, but still reports it as visible. The overview checks whether its screens were created and tries again until the animation is over.
- **Tiles are read at startup:** KWin reads `[Tiling]` in `kwinrc` only when it starts. A one-off script changes the tiles of the running session, and the file covers the next login.
- **Tiles have a minimum size:** When KWin reads `[Tiling]`, it widens every tile below 15% of the screen. The layout designer keeps to the same limit.

## Activities

Every assigned app has one rule in `kwinrulesrc`, named `plasmaqol-activity-` plus the launcher's name. KWin does all the work, so nothing has to run in the background. The Title Bars page leaves these rules out, so they can only be changed in one place.

The rules use "Force". With "Apply Initially", X11 windows also stay in the current activity, and open windows are left where they are.

A rule finds windows by their class. Launchers rarely say which class their app uses, so the pattern combines the launcher's name, `StartupWMClass`, Steam's `steam_app_<id>` and the program, which only counts if no other launcher starts it. A class learned by clicking a window is added to the pattern.

When an activity is deleted, its id is removed from the rules, at the latest when the page is opened again. Snapshots store activity names too, because the ids differ between PCs.

## Remote Desktop

Plasma's `krdpserver` can show a single monitor, but only the one it was started with. `plasmaqol-rdp` therefore runs one server per monitor on `127.0.0.1`, and `RdpRelay` passes the public port on to one of them. It only moves bytes, so encryption and sign-in stay between the viewer and `krdpserver`.

- **A swap is a dropped connection:** The relay resets the connection instead of closing it. Viewers take that for a network problem and connect again, now to the other monitor. After a normal goodbye they would quit. For the same reason the relay leaves a monitor as soon as it is unplugged, before its server can say goodbye.
- **It runs as Plasma's own service:** The desktop portal remembers the permission to share the screen by the name of the systemd unit. The page adds the override `zz-plasmaqol.conf` to `app-org.kde.krdpserver.service` instead of installing another service.
- **The server must survive PlasmaQoL:** Someone may depend on it to reach the PC. The override starts Plasma's own server if `plasmaqol-rdp` is missing or cannot run, and the page removes the override again if the switch does not answer within 10 seconds.
- **Monitor numbers change:** `krdpserver` looks up its monitor number when a viewer connects, so a server is replaced when a monitor before it comes or goes. Other viewers stay connected.
- **Slow connections stay noticeable:** The relay holds back at most 256 KiB, because `krdpserver` lowers its picture quality when data piles up.

## Key engineering decisions

- **One-way data model → systemd units:** `/etc/plasmaqol/shares.d/<id>.json` (no secrets) is the source of truth. Unit files in `/etc/systemd/system/` are generated one-way with `X-PlasmaQoL-Id=<id>` and `nofail` on boot mounts so offline servers never stall startup.
- **No waking sleeping NAS drives:** `statvfs()` is strictly gated on a share being confirmed mounted as `cifs`/`smb3` in `/proc/self/mountinfo` — never called on `autofs` / `Ready` automount points.
- **Direct mDNS + WS-Discovery + `smbclient`:** Using `KF6::DNSSD` + `KDSoap::WSDiscoveryClient` preserves server IP addresses and `mDNS` / `WS-Discovery` source tags, while `smbclient` (credentials via `0600` temp file) exposes negotiated SMB dialect, signing status, share descriptions, and `NT_STATUS_*` errors without triggering `KPasswdServer`.
- **Kernel + unit journal correlation:** `JournalReader` merges `journalctl -u <unit>` with `journalctl -k -g CIFS` within ±3 seconds of mount attempts so `ErrorDecoder` can distinguish `STATUS_LOGON_FAILURE` from `STATUS_ACCESS_DENIED`.
- **Snapshots describe a setup, not a PC:** Desktop Overview, Shortcuts, Start Menu and Activities each provide `snapshot()` and `restoreSnapshot()`. IDs that differ between PCs are replaced: a snap layout refers to its virtual desktop by position, not by KWin's UUID. New sections are added next to the old ones under the same `schemaVersion`, so older versions ignore them, and a missing section changes nothing.
- **Snapshots are untrusted input:** Anything in a snapshot that becomes a file name is checked first, and a custom command can only replace a file that is a custom command itself.
- **Settings files have other owners too:** `SettingsWatcher` notices when System Settings or KWin changes a file, and compares its time and size so that PlasmaQoL's own saves do not cause another refresh. `FileUtils` writes through links and keeps permissions, because some people keep their settings in a dotfiles folder.
- **Text from outside stays text:** Labels that show window titles, server names or commands use `Text.PlainText`. Qt Quick would otherwise read tags in them as HTML.
- **Self-contained Bazzite binaries:** Static internal libraries + compiled QML modules allow building inside a matching Fedora distrobox and executing directly on the Fedora Atomic host with zero host layering.
