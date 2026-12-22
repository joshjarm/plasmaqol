# PlasmaQoL

[![CI](https://github.com/joshjarm/plasmaqol/actions/workflows/ci.yml/badge.svg)](https://github.com/joshjarm/plasmaqol/actions/workflows/ci.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)
[![Buy me a coffee ($5 one-time)](docs/coffee.svg)](https://github.com/sponsors/joshjarm?frequency=one-time&amount=5)

**PlasmaQoL** is a native KDE Plasma 6 quality-of-life suite built with **C++20, Qt 6, Kirigami, and KDE Frameworks 6**, designed and tested on **Bazzite** (Fedora Atomic).

Includes **seven modules across nine sidebar pages**:
- **Module #1 — Network Shares:** A graphical SMB/CIFS, NFSv4 and SSHFS mount manager backed by systemd `.mount`/`.automount` units, AES-256-GCM encrypted credentials (`systemd-creds`), Wake-on-LAN, NetworkManager-aware mounting, and a minimal auditable polkit helper.
- **Module #2 — Shortcut Manager:** Instant search across KDE Plasma global shortcuts (`~/.config/kglobalshortcutsrc` + `org.kde.KGlobalAccel` D-Bus), automatic conflict detection, interactive key-capture editing, one-click reset to default, and portable JSON export/import. Create global shortcuts for your own commands, edit in-app shortcuts of KDE applications, or bind a command to a key that only acts while a chosen app is focused.
- **Module #3 — Start Menu Organizer:** Search, rename, recategorize, and hide system, Flatpak, and user `.desktop` launcher entries safely via `~/.local/share/applications/` overrides with live `kbuildsycoca6` refresh and one-click revert. Reorder Kickoff favorites, create custom categories, and rename or re-icon the built-in ones.
- **Module #4 — Title Bars & Decorations:** Per-app title bar, color scheme, stacking, taskbar, and opacity rules (`~/.config/kwinrulesrc`), interactive click-to-pick window detection (`org.kde.KWin.queryWindowInfo`), plus global KWin/Breeze decoration tweaks (`BorderlessMaximizedWindows`, border size, title alignment, button size) with instant live `org.kde.KWin.reconfigure()` reload and JSON export/import.
- **Module #5 — Desktop Grid Hub:** Visual virtual desktop grid manager (`org.kde.KWin /VirtualDesktopManager` live D-Bus sync, grid presets, wrap-around navigation, rename/switch/add/remove), Overview, switch animation and Alt+Tab settings, and saveable/exportable workspace profiles. Two more pages build on it:
  - **Quick Tiling & Snap Zones:** Design snap layouts by splitting and dragging zones, assign them per monitor, bind snap-to-zone hotkeys, and optionally snap by dragging without holding Shift.
  - **Easy Window Resize:** Save window sizes in pixels or percent, capture them from an open window, and apply each one with a global hotkey.
- **Module #6 — Terminal & Keys:** Konsole profile manager (`~/.local/share/konsole/*.profile` & `~/.config/konsolerc` default profile, one-click launch, font/color/cursor/scrollback editing) plus safe fenced Readline & Bash keybind helpers (`~/.inputrc` & `~/.bashrc`) with live snippet preview and JSON export/import.
- **Module #7 — Companion Plasma Widgets:** Built-in Plasma 6 QML plasmoids (`Network Shares`, a dockable `Desktop Grid` strip, `Quick Launcher`) with one-click per-user installation into `~/.local/share/plasma/plasmoids/`, source code inspection, user plasmoids inventory, and JSON export/import.

Across the suite:
- **Command palette:** Press `Ctrl+K` to jump to any page or run a common action. KRunner can also mount or open shares, apply saved desktop profiles, and launch Konsole profiles.
- **Snapshot:** Save share definitions, desktop profiles, customized shortcut keys, launcher overrides, window rules, terminal settings and the widget list to one `.plasmaqol.json` file from Settings, or with `plasmaqol --export-bundle PATH` and `plasmaqol --import-bundle PATH`. Snapshots never contain passwords. They do not yet include snap layouts, resize presets, custom commands, app-specific shortcuts, Kickoff favorites or custom categories.
- **Readiness Doctor:** Settings checks that the tools and services PlasmaQoL relies on are available.

![Network Shares overview](docs/screenshots/shares.png)

## Features (Network Shares v1)

- **Native Plasma 6 / Kirigami UI:** Follows your Breeze Dark/Light system color scheme, integrates with Dolphin (`KIO::OpenUrlJob` + `KFilePlacesModel`), Plasma notifications (`KNotification`), and the system tray (`KStatusNotifierItem`).
- **Live monitoring without waking your NAS:** Combines systemd D-Bus unit state, `/proc/self/mountinfo` (`POLLPRI`), and `/etc/fstab` parsing. Disk usage (`statvfs`) is only queried on actively mounted shares — never on armed `autofs` automounts.
- **5-step Add Share wizard:**
  1. **Server:** Live **mDNS (`KDNSSD`) + WS-Discovery (`KDSoapWSDiscoveryClient`)** scanning with IP and protocol tags, or manual hostname / IP / `smb://server/share` URL entry.
  2. **Sign in:** Guest or Account with **Test connection** (`smbclient`, credentials passed via `0600` temp file) reporting negotiated SMB dialect, signing status, and visible share count.
  3. **Shares:** Multi-share checkbox list with server descriptions, hidden `$` toggle, and already-added markers.
  4. **Options:** Smart Bazzite defaults (`/var/mnt/<share>`, systemd automount with idle unmount, `nofail` on startup mounts) plus inline and expandable `?` help on every option.
  5. **Review & Apply:** Plain-language summary and exact unit previews (secrets hidden) applied in **one single transaction / one polkit prompt**, with automatic backups and rollback on failure.
- **Diagnostics ("Fix…") & correlated logs:** Merges `journalctl -u <unit>` with correlated `kernel: CIFS:` messages (`STATUS_LOGON_FAILURE`, `STATUS_ACCESS_DENIED`, `mount error(13/2/112/95/115/6/22/16)`) into plain-English explanations and one-click fixes.
- **Take over `/etc/fstab` & Restore backups:** Safely comment out existing `/etc/fstab` CIFS lines (with diff preview and inline credential migration), restore previous transactions from Settings, and optionally enable a narrowly scoped passwordless polkit rule.
- **Power-user, security & laptop features (v1.1+):**
  - **AES-256-GCM encrypted credentials (`systemd-creds`):** Optional (default-on) TPM2 + host-key encrypted `.cred.enc` files loaded via systemd `LoadCredentialEncrypted=` into RAM-only `/run/credentials/` — zero plaintext on disk, still working at startup and automount.
  - **Export / Import JSON profiles:** Move share setups across PCs cleanly (passwords and host credential paths strictly excluded; single-transaction import with inline credential prompts).
  - **Wake-on-LAN before mount:** Optional server MAC address per share — automatically sends a UDP port 9 magic packet and polls TCP 445 before mounting an offline NAS.
  - **Network-aware mounting (`NetworkManager` D-Bus):** Tie shares to specific trusted Ethernet/Wi-Fi/VPN profiles so shares automatically pause on untrusted networks (e.g. public Wi-Fi) instead of timing out or showing mount errors.

<details>
<summary>More screenshots</summary>

![Snap zone designer](docs/screenshots/quick-tiling.png)
![Window resize presets](docs/screenshots/easy-resize.png)
![Virtual desktops and Overview settings](docs/screenshots/desktop-grid.png)
![Global shortcuts with a conflict](docs/screenshots/shortcuts.png)
![Start Menu favorites and categories](docs/screenshots/start-menu.png)
![Settings](docs/screenshots/m5-settings.png)

</details>

## Architecture & Security

- [docs/architecture.md](docs/architecture.md) — Target graph, module boundaries, and design decisions
- [docs/security-model.md](docs/security-model.md) — Privilege boundary, SELinux-safe atomic writes, secret isolation
- [docs/integration-testing.md](docs/integration-testing.md) — End-to-end testing with a throwaway Samba container
- [CONTRIBUTING.md](CONTRIBUTING.md) — Distrobox build guide for Bazzite / Fedora Atomic
- [mockups/index.html](mockups/index.html) & [mockups/screens/](mockups/screens/) — Original visual mockups

## Quick Start (Bazzite / Fedora Atomic)

PlasmaQoL links against the Qt 6 and KDE Frameworks 6 libraries that already ship on Bazzite — **no `rpm-ostree` layering is required**.

1. **Build inside a Fedora distrobox** (see [CONTRIBUTING.md](CONTRIBUTING.md) for container setup):

   ```bash
   # Development build + full unit & fake-root helper tests
   distrobox enter plasmaqol-dev -- cmake --preset dev
   distrobox enter plasmaqol-dev -- cmake --build --preset dev
   distrobox enter plasmaqol-dev -- env QT_QPA_PLATFORM=offscreen ctest --preset dev --output-on-failure

   # Hardened release build (disables test-only PLASMAQOL_ROOT hook in helper)
   distrobox enter plasmaqol-dev -- cmake --preset release
   distrobox enter plasmaqol-dev -- cmake --build --preset release
   ```

2. **Install on the host** from a trusted release build. Both commands run the selected helper as your user to check its protocol and build mode. The installer requires Python 3 and rejects helpers with fake-root support.

   ```bash
   ./packaging/install.sh --dry-run
   ./packaging/install.sh
   ```

   To cleanly undo installation (preserving any active mounts and backups):

   ```bash
   ./packaging/uninstall.sh
   ```

   The installer records file checksums in `~/.local/state/plasmaqol/install/`. Uninstall preserves modified files, untracked files from older installations, and existing system policies that the installer did not write. Disable start at login in Settings before uninstalling if you enabled it. The application manages that preference separately.

## Test Suite

The development build registers 19 Qt test suites plus `appstreamtest` when AppStream is available. CI also runs `bash tests/packaging.sh` after building both presets and validates the staged release metadata directly with `appstreamcli`.

| Suite | Coverage |
|---|---|
| `TestModuleRegistry` | Suite module registration, badge updates, in-place updates |
| `TestSettingsStore` | KConfig persistence, window clamping, `/mnt` → `/var/mnt` normalization |
| `TestHelperSmoke` | Protocol and build-mode checks, large piped transactions and the 4 MiB boundary |
| `TestHelperTransactions` | `0700`/`0600` perms, foreign-unit refusal, traversal & newline rejection, full rollback, fstab comment, polkit rule, backup restore |
| `TestSystemdEscape` | Path escaping & `%` specifier escaping cross-checked against real `systemd-escape -p` |
| `TestFstabParser` | `cifs`/`smb3`, `\040` spaces, inline creds redaction, `x-systemd.automount`, unknown option preservation |
| `TestMountInfoReader` | `/proc/self/mountinfo` parsing for `cifs`, `smb3`, and `autofs` |
| `TestMountMonitor` | Managed + fstab + live mount deduplication, safe `statvfs` gating, filter views |
| `TestUnitGenerator` | Golden `.mount`/`.automount` generation, `nofail` on boot, allowlist validation, `systemd-analyze verify` |
| `TestDiscoveryAndProbe` | mDNS + WS-Discovery deduplication, `smbclient` share/dialect/signing/NTSTATUS parsing |
| `TestErrorDecoder` | `mount.cifs` + kernel NTSTATUS decoding and ±3s kernel journal correlation |
| `TestPowerFeatures` | Export/Import JSON profile safety, 102-byte WoL magic packet builder, NetworkManager trusted-network gating |
| `TestShortcuts` | `kglobalshortcutsrc` parsing, conflict detection, live filtering/search, offline editing, custom commands, in-app and app-specific shortcuts & JSON export/import |
| `TestStartMenu` | XDG `.desktop` scanning (System/Flatpak/User), safe per-user overrides, hide/revert protection, Kickoff favorites, menu categories, JSON export/import |
| `TestTitleBars` | `kwinrulesrc` rule lifecycle & foreign-key preservation, global `kwinrc`/`breezerc` tweaks, color scheme discovery, JSON export/import |
| `TestDesktopGrid` | Virtual desktop grid dimensions & last-desktop protection, Plasma 6 `[Tiling]` layouts per monitor and desktop, generated KWin scripts, saved workspace profiles JSON export/import |
| `TestTerminalKeys` | Konsole profile lifecycle & system-file protection, fenced `~/.inputrc`/`~/.bashrc` snippet upsert/removal, JSON export/import |
| `TestWidgets` | Plasma 6 companion plasmoid install/uninstall, plugin ID validation, `metadata.json` schema verification, JSON export/import |
| `TestSuiteBundle` | Suite export, preview and restore, KRunner actions, readiness checks and window rules |
| `appstreamtest` | Offline validation of the source AppStream metadata before installation |

## Support PlasmaQoL

If PlasmaQoL made your KDE desktop a little easier to use, a one-time tip helps me fix bugs and keep the tools working across Plasma updates.

[![Buy me a coffee ($5 one-time)](docs/coffee.svg)](https://github.com/sponsors/joshjarm?frequency=one-time&amount=5)

Starring the repo, reporting bugs, or sharing it with a friend helps too. Thanks for your support!

## License

Licensed under the [GNU General Public License v3.0 or later](LICENSE) (`GPL-3.0-or-later`).
