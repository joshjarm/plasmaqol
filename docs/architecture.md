# PlasmaQoL Architecture

> Version 0.1.0 — Full v1 Network Shares implementation (Milestones M0–M6).

## System overview

PlasmaQoL separates the unprivileged KDE Plasma 6 desktop application from a tiny, auditable root helper invoked via `pkexec`:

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
                  JSON Transaction v1 on stdin (pkexec)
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
|  5. Automatically rolls back all prior ops on any failure.                  |
+-----------------------------------------------------------------------------+
```

## Build targets

| Target | Link dependencies | Role |
|---|---|---|
| `plasmaqol_core` (static) | `Qt6::Core`, `KF6::ConfigCore`, `KF6::I18n`, `KF6::Notifications` | Suite registry, KConfig preferences, notifications, transaction builder, `pkexec` broker. |
| `plasmaqol_shares` (static + QML module) | `plasmaqol_core`, `Qt6::DBus`, `Qt6::Network`, `Qt6::Quick`, `KF6::DNSSD`, `KF6::KIO*`, `KDSoap::WSDiscoveryClient` | Full SMB/CIFS backend + compiled Kirigami UI (`Overview`, `ShareCard`, `AddShareWizard`, `ShareDetailsPage`, `TakeOverDialog`). |
| `plasmaqol` (executable) | `plasmaqol_core`, `plasmaqol_shares`, `KF6::CoreAddons`, `KF6::DBusAddons`, `KF6::IconThemes`, `KF6::Kirigami`, `KF6::StatusNotifierItem` | Self-contained desktop binary with `KDBusService` single-instance and `KStatusNotifierItem` tray. |
| `plasmaqol_helper_core` (static) | `Qt6::Core` only | Independently testable privileged transaction engine. |
| `plasmaqol-helper` (executable) | `plasmaqol_helper_core` | Minimal root helper installed at `/usr/local/libexec/plasmaqol/plasmaqol-helper`. |

## Key engineering decisions

- **One-way data model → systemd units:** `/etc/plasmaqol/shares.d/<id>.json` (no secrets) is the source of truth. Unit files in `/etc/systemd/system/` are generated one-way with `X-PlasmaQoL-Id=<id>` and `nofail` on boot mounts so offline servers never stall startup.
- **No waking sleeping NAS drives:** `statvfs()` is strictly gated on a share being confirmed mounted as `cifs`/`smb3` in `/proc/self/mountinfo` — never called on `autofs` / `Ready` automount points.
- **Direct mDNS + WS-Discovery + `smbclient`:** Using `KF6::DNSSD` + `KDSoap::WSDiscoveryClient` preserves server IP addresses and `mDNS` / `WS-Discovery` source tags, while `smbclient` (credentials via `0600` temp file) exposes negotiated SMB dialect, signing status, share descriptions, and `NT_STATUS_*` errors without triggering `KPasswdServer`.
- **Kernel + unit journal correlation:** `JournalReader` merges `journalctl -u <unit>` with `journalctl -k -g CIFS` within ±3 seconds of mount attempts so `ErrorDecoder` can distinguish `STATUS_LOGON_FAILURE` from `STATUS_ACCESS_DENIED`.
- **Self-contained Bazzite binaries:** Static internal libraries + compiled QML modules allow building inside a matching Fedora distrobox and executing directly on the Fedora Atomic host with zero host layering.
