# PlasmaQoL Architecture

> Status: **M0 (Skeleton)** — core suite shell, module registry, settings store, and stub privileged helper. Updated at each milestone.

## High-level layout

PlasmaQoL is a single-window KDE Plasma 6 suite composed of three layers:

```text
+-------------------------------------------------------------------+
|                        plasmaqol (GUI, user)                      |
|  Kirigami/QML Shell  <-->  Core (ModuleRegistry, SettingsStore)   |
|         |                                                         |
|         +--> Modules: Network Shares (v1), future suite modules   |
+-------------------------------------------------------------------+
                                 |
                    JSON Transaction on stdin (pkexec)
                                 v
+-------------------------------------------------------------------+
|                   plasmaqol-helper (root, minimal)                |
|  Links Qt6::Core only. Validates all ops independently.           |
|  Backups -> atomic same-dir writes -> systemd -> rollback on err. |
+-------------------------------------------------------------------+
```

## Targets

| Target | Links | Purpose |
|---|---|---|
| `plasmaqol_core` (static lib) | `Qt6::Core`, `Qt6::Qml`, `KF6::ConfigCore`, `KF6::CoreAddons`, `KF6::I18n` | Shared suite primitives: `ModuleRegistry`, `SettingsStore`, and (M2+) `PrivilegedBroker` / `Transaction`. |
| `plasmaqol_shares` (static lib) | `plasmaqol_core`, `Qt6::Quick`, `KF6::Kirigami`, (M1+ D-Bus/KIO/KDNSSD) | Network Shares module backend + compiled QML pages. |
| `plasmaqol` (executable) | `plasmaqol_core`, `plasmaqol_shares`, `KF6::DBusAddons`, `KF6::IconThemes` | Main desktop application with single-instance `KDBusService` and embedded QML shell. |
| `plasmaqol_helper_core` (static lib) | `Qt6::Core` only | Transaction validator & execution engine, unit-testable with fake root in dev builds. |
| `plasmaqol-helper` (executable) | `plasmaqol_helper_core` | Standalone privileged helper invoked via `pkexec`. |

## Key design decisions

- **Self-contained executables:** Internal libraries are built statically and QML modules are compiled into the binary (`qt_add_qml_module`), so binaries built in a Fedora distrobox run directly on the Bazzite host with zero `LD_LIBRARY_PATH` or `QML_IMPORT_PATH` configuration.
- **Native KDE theming:** All colors, spacing, and icons derive from `Kirigami.Theme` and Breeze icon themes so the UI follows the user's Plasma color scheme automatically.
- **Data ownership (M1+):** `/etc/plasmaqol/shares.d/<id>.json` (no secrets) is the single source of truth; systemd `.mount` and `.automount` units are generated one-way from it and tagged with `X-PlasmaQoL-Id`.
- **Discovery & testing (M3):** Direct `KDNSSD` + `KDSoapWSDiscoveryClient` for server discovery (preserving IP and protocol tags) and `smbclient` (credentials via private FD / `0600` runtime file) for connection tests and share listing, avoiding `KPasswdServer` side effects.
