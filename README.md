# PlasmaQoL

[![CI](https://github.com/joshjarm/plasmaqol/actions/workflows/ci.yml/badge.svg)](https://github.com/joshjarm/plasmaqol/actions/workflows/ci.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)
[![Buy me a coffee ($5 one-time)](docs/coffee.svg)](https://github.com/sponsors/joshjarm?frequency=one-time&amount=5)

**PlasmaQoL** is a native KDE Plasma 6 quality-of-life suite built with **C++20, Qt 6, Kirigami, and KDE Frameworks 6**, designed and tested on **Bazzite** (Fedora Atomic).

**Current version: 1.3.0 (pre-release)**. See the [release notes](https://github.com/joshjarm/plasmaqol/releases/tag/v1.3.0).

![Network Shares overview](docs/screenshots/shares.png)

## Download

| Your system | How to install |
|---|---|
| **Bazzite or Fedora 45** with KDE Plasma 6 | Download [`plasmaqol-1.3.0-linux-x86_64.tar.gz`](https://github.com/joshjarm/plasmaqol/releases/download/v1.3.0/plasmaqol-1.3.0-linux-x86_64.tar.gz) and follow the steps below |
| **CachyOS** with KDE Plasma 6 | [Build it on CachyOS](#build-on-cachyos). The download does not run there |

In the folder with the download, run:

```bash
tar -xzf plasmaqol-1.3.0-linux-x86_64.tar.gz
cd plasmaqol-1.3.0-linux-x86_64
./install.sh
```

The installer asks for your password to install the helper that manages network shares. Use `./install.sh --dry-run` to see every step first, and `./uninstall.sh` to remove PlasmaQoL. Your shares and backups are kept.

PlasmaQoL only runs with the Qt version it was built for (6.11 for this download). If it stops opening after a system update, install a newer release or build it again.

## Features

### Network Shares

- **SMB/CIFS, NFSv4 and SSHFS** shares as systemd `.mount`/`.automount` units: mount when first opened, at startup, or only when you ask.
- **5-step Add Share wizard:** finds servers on your network (mDNS and WS-Discovery), tests the connection, lists the server's shares, explains every option, and shows the exact units before anything is written.
- **One password prompt per change.** All files are written in one transaction, with an automatic backup and rollback on failure.
- **Encrypted credentials:** passwords are encrypted with `systemd-creds` (TPM2 and host key) and decrypted only into memory. If `systemd-creds` is missing, they are stored in root-only files instead.
- **"Fix…" diagnostics:** turns mount and kernel errors into plain explanations, with one-click fixes for common causes.
- **Lets your NAS sleep:** disk usage is only read for shares that are already mounted.
- **Wake-on-LAN** before mounting, and **trusted networks** so laptop shares pause on public Wi-Fi.
- **Take over `/etc/fstab` entries** with a preview, restore backups from Settings, and export or import share setups without passwords.
- **System tray and notifications:** mount, unmount and open shares from the tray, and get told when one has a problem.

### Shortcuts

- Search and edit KDE Plasma's global shortcuts, with conflicts marked and one-click reset.
- Create global shortcuts for your own commands.
- Bind a command to a key that only works while a chosen app is focused.
- Edit in-app shortcuts of KDE applications.

### Start Menu Organizer

- Rename, re-icon, move or hide any launcher (system, Flatpak or your own), and revert each change with one click. System files are never modified.
- Reorder, pin and unpin Kickoff favorites by dragging.
- Create your own categories, and rename or re-icon the built-in ones.

### Title Bars & Decorations

- Per-app window rules: hide or force the title bar, set its color scheme, keep a window above others, hide it from the taskbar, set opacity, or start it maximized or fullscreen.
- Pick an app by clicking its window.
- Global options: hide title bars on maximized windows, border size, title alignment and button size.
- Works with both the Plasma 6.8 window rule format and the older one.

### Desktop Overview

- **Design the Meta+W screen:** put the desktop bar on any edge or turn it off, show windows from every desktop or only this one, and group them by desktop or app.
- **Find a window faster:** type part of its name, press its number, or use the arrow keys. Drag a window onto another desktop's group, or onto the desktop bar, to move it there.
- **Several monitors:** list every monitor's windows on your main one, and let each monitor show a different desktop. Numbered buttons in the desktop bar switch any monitor from there.
- Your design opens with the keys and screen edge that Plasma's Overview had. One click gives them back.
- Add, remove, rename and arrange virtual desktops, and save setups you can switch between.
- Desktop switch animation and popup settings.

### Activities

- **Give each activity its own apps:** tick them in a list you can search or filter by category, so all your games go into one activity in a few clicks.
- Their windows open and stay there, also when PlasmaQoL is not running. Windows that are already open move right away.
- An app can be in several activities. If an app is not in the list, click its window instead.

### Alt+Tab

- Pick one of Plasma's switchers or design your own (position, card style, thumbnail size, number badges, close button).

### Quick Tiling & Snap Zones

- Design snap layouts by splitting zones and dragging the borders between them, or start from a template.
- Use a different layout per monitor or for one virtual desktop, and set the gap between zones.
- Send the active window to a zone with a hotkey.
- **Easy Snap:** drop windows into zones without holding Shift, using a bar at the top edge or a full-screen overlay.

### Easy Window Resize

- Save window sizes in pixels or percent, choose where the window goes, and apply each one with a global hotkey.
- Capture the size of an open window as a new preset.

### Terminal & Keys

- Create, edit, duplicate and launch Konsole profiles, and choose the default one.
- Eight optional shell helpers, such as history search with the arrow keys, case-insensitive Tab completion and a longer Bash history. They are kept in marked blocks in `~/.inputrc` and `~/.bashrc`, and one click removes them.

### Companion Plasma Widgets

- **Network Shares**, **Desktop Grid** (a strip you can dock on any screen edge) and **Quick Launcher**, installed for your user only.

### Remote Desktop

- **Choose which monitor people see** when they connect to Plasma's RDP server, by clicking it in a picture of your desk.
- **Swap while connected:** from the page or with `Ctrl+Alt+M`, which also works from the other computer. The viewer reconnects by itself within a second or two.
- **Each monitor separately:** give every monitor its own port and connect to all of them at once.
- Sign-in, encryption and the rest of the server stay Plasma's own. If the switch cannot run, Plasma's normal server starts instead.

### Across the suite

- **Command palette:** press `Ctrl+K` to jump to any page or run a common action.
- **KRunner:** mount or open shares, apply desktop profiles and launch Konsole profiles.
- **Snapshot:** save your setup to one `.plasmaqol.json` file from Settings, or with `plasmaqol --export-bundle PATH` and `plasmaqol --import-bundle PATH`. It covers every module, including your overview design, the apps of your activities, snap layouts, resize presets, custom commands, app-specific shortcuts, Kickoff favorites and custom categories. Restoring replaces your Kickoff favorites and active snap layouts, and merges everything else you can add to a list. Share passwords are left out, but custom commands are saved exactly as you wrote them, so keep secrets out of them and only restore snapshots you trust.
- **Readiness Doctor:** Settings checks that the tools and services PlasmaQoL relies on are available.
- Follows your Plasma color scheme, and most pages can export and import their settings as JSON.

### Known limits

- Custom commands restored with `--import-bundle` respond to their keys after the next login. Restoring from Settings activates them right away.
- Restoring a snapshot does not create activities. Apps of an activity that this PC doesn't have are skipped.
- You can't move an app's windows to another activity by hand while the app is assigned on the Activities page.
- Older apps that run through X11 open in their activity without Plasma switching to it.
- Touchpad gestures still open Plasma's own Overview, because KWin does not let them be reassigned.
- Before you uninstall, click "Back to Plasma's Default" on the Desktop Overview page. The uninstaller leaves your overview in place.
- The Activities page stores its choices as KWin window rules, which keep working after you uninstall. Remove the apps there first if you don't want that.
- Plasma's RDP server stretches a monitor to the size that the viewer asks for, so an ultrawide looks too tall on a 16:9 screen. If parts of the picture stay black, let the viewer ask for the monitor's own size (FreeRDP: `/size:3440x1440 /smart-sizing`).
- Swapping monitors on Remote Desktop has only been tested with FreeRDP. A viewer that does not reconnect by itself has to be connected again after a swap.
- Shortcuts that match an app's own default (such as Dolphin's `Meta+E`) are not listed or checked for conflicts, because KDE does not save them.
- The "Block compositing" window rule has no effect on Plasma 6.8, which removed that option.
- SSHFS shares can only sign in with the SSH key of the root user, because systemd mounts them and nobody can type a password there.
- Snap layouts on several monitors and the custom Alt+Tab switcher are tested with two virtual monitors. If they misbehave on your setup, please [report it](https://github.com/joshjarm/plasmaqol/issues).

## More screenshots

| | |
|---|---|
| **Quick Tiling & Snap Zones**<br>![Snap zone designer with four zones and their hotkeys](docs/screenshots/quick-tiling.png) | **Easy Window Resize**<br>![Window size presets with hotkeys and a live preview](docs/screenshots/easy-resize.png) |
| **Desktop Overview**<br>![A preview of the overview next to its settings](docs/screenshots/desktop-grid.png) | **Shortcuts**<br>![Global shortcuts with a conflict marked in red](docs/screenshots/shortcuts.png) |
| **Start Menu Organizer**<br>![Kickoff favorites next to the Start Menu categories](docs/screenshots/start-menu.png) | **Title Bars & Decorations**<br>![Per-app window rules below the global title bar settings](docs/screenshots/title-bars.png) |
| **Terminal & Keys**<br>![Konsole profiles and shell key helpers](docs/screenshots/terminal-keys.png) | **Companion Plasma Widgets**<br>![Three bundled widgets that are ready to install](docs/screenshots/widgets.png) |
| **Settings**<br>![General settings, mount options and backups](docs/screenshots/settings.png) | **The Meta+W screen**<br>![Windows from three desktops next to a bar with four desktops](docs/screenshots/overview.png) |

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

   The installer records file checksums in `~/.local/state/plasmaqol/install/`. Uninstall preserves modified files, untracked files from older installations, and existing system policies that the installer did not write. Disable start at login in Settings before uninstalling if you enabled it. The application manages that preference separately. If you chose a monitor on the Remote Desktop page, Plasma's RDP server runs without PlasmaQoL again from its next start.

## Build on CachyOS

Tested in a CachyOS container with Qt 6.12: the build, the tests and the installer work, and every page opens. It has not been tried on a full CachyOS desktop yet, so please [report problems](https://github.com/joshjarm/plasmaqol/issues).

1. **Install the build tools and libraries:**

   ```bash
   sudo pacman -Syu --needed git base-devel cmake ninja extra-cmake-modules \
     qt6-base qt6-declarative qt6-svg qt6-tools kirigami kcoreaddons kconfig ki18n \
     kiconthemes kdbusaddons kglobalaccel kio knotifications kstatusnotifieritem kdnssd \
     kdsoap-ws-discovery-client python diffutils
   ```

2. **Build and install:**

   ```bash
   git clone https://github.com/joshjarm/plasmaqol
   cd plasmaqol
   cmake --preset release
   cmake --build --preset release
   ./packaging/install.sh
   ```

3. **For network shares,** also install `cifs-utils` and `smbclient` (Windows and NAS shares), `nfs-utils` (NFS) or `sshfs` (SSHFS).

After an update to a new Qt version, such as 6.12 to 6.13, delete the `build` folder and repeat step 2 inside the `plasmaqol` folder, without `git clone`.

## Test Suite

The development build registers 23 Qt test suites plus `appstreamtest` when AppStream is available. CI also runs `bash tests/packaging.sh` after building both presets and validates the staged release metadata directly with `appstreamcli`.

| Suite | Coverage |
|---|---|
| `TestModuleRegistry` | Suite module registration, badge updates, in-place updates |
| `TestFileUtils` | Writing settings through links, kept permissions, unreadable files, folder replacement |
| `TestSettingsWatcher` | Noticing changes by other programs without reacting to its own saves |
| `TestSettingsStore` | KConfig persistence, window clamping, `/mnt` → `/var/mnt` normalization |
| `TestHelperSmoke` | Protocol and build-mode checks, large piped transactions and the 4 MiB boundary |
| `TestHelperTransactions` | `0700`/`0600` perms, foreign-unit refusal, traversal & newline rejection, full rollback, fstab comment, polkit rule, backup restore |
| `TestSystemdEscape` | Path escaping & `%` specifier escaping cross-checked against real `systemd-escape -p` |
| `TestFstabParser` | `cifs`/`smb3`, `\040` spaces, inline creds redaction, `x-systemd.automount`, unknown option preservation |
| `TestMountInfoReader` | `/proc/self/mountinfo` parsing for `cifs`, `smb3`, and `autofs` |
| `TestMountMonitor` | Managed + fstab + live mount deduplication, safe `statvfs` gating, filter views |
| `TestUnitGenerator` | Golden `.mount`/`.automount` generation, `nofail` on boot, allowlist validation, `systemd-analyze verify` |
| `TestDiscoveryAndProbe` | mDNS + WS-Discovery deduplication, `smbclient` share/dialect/signing/NTSTATUS parsing |
| `TestErrorDecoder` | `mount.cifs` + kernel NTSTATUS decoding, ±3s kernel journal correlation, and fixes that fit the protocol |
| `TestPowerFeatures` | Export/Import JSON profile safety, 102-byte WoL magic packet builder, NetworkManager trusted-network gating |
| `TestShortcuts` | `kglobalshortcutsrc` parsing, conflict detection, live filtering/search, offline editing, custom commands, in-app and app-specific shortcuts & JSON export/import |
| `TestStartMenu` | XDG `.desktop` scanning (System/Flatpak/User), safe per-user overrides, hide/revert protection, Kickoff favorites, menu categories, JSON export/import |
| `TestTitleBars` | `kwinrulesrc` rule lifecycle & foreign-key preservation, Plasma 6.8 rule format, global `kwinrc`/`breezerc` tweaks, color scheme discovery, JSON export/import |
| `TestDesktopGrid` | Virtual desktop grid dimensions & last-desktop protection, Plasma 6 `[Tiling]` layouts per monitor and desktop, generated KWin scripts, overview window placement, taking over from Plasma's Overview and giving it back, saved workspace profiles JSON export/import |
| `TestTerminalKeys` | Konsole profile lifecycle & system-file protection, fenced `~/.inputrc`/`~/.bashrc` snippet upsert/removal, JSON export/import |
| `TestWidgets` | Plasma 6 companion plasmoid install/uninstall, plugin ID validation, `metadata.json` schema verification, JSON export/import |
| `TestActivities` | Which windows belong to an app, the window rules and the ones that must stay untouched, deleted activities, snapshots, and the page with its app picker |
| `TestRemoteDesktop` | Monitor swaps with a connected viewer, one port per monitor, monitors that come and go, crashed servers, the service override and its fallback, and the settings page |
| `TestSuiteBundle` | Suite export, preview and restore on another PC, snapshots from older versions, tampered snapshots, KRunner actions, readiness checks and window rules |
| `appstreamtest` | Offline validation of the source AppStream metadata before installation |

## Support PlasmaQoL

If PlasmaQoL made your KDE desktop a little easier to use, a one-time tip helps me fix bugs and keep the tools working across Plasma updates.

[![Buy me a coffee ($5 one-time)](docs/coffee.svg)](https://github.com/sponsors/joshjarm?frequency=one-time&amount=5)

Starring the repo, reporting bugs, or sharing it with a friend helps too. Thanks for your support!

## License

Licensed under the [GNU General Public License v3.0 or later](LICENSE) (`GPL-3.0-or-later`).
