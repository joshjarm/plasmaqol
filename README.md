# PlasmaQoL

[![CI](https://github.com/joshjarm/plasmaqol-smb-manager/actions/workflows/ci.yml/badge.svg)](https://github.com/joshjarm/plasmaqol-smb-manager/actions/workflows/ci.yml)
[![License: GPL-3.0-or-later](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)

**PlasmaQoL** is a native KDE Plasma 6 quality-of-life suite built with **C++20, Qt 6, Kirigami, and KDE Frameworks 6**, designed and tested on **Bazzite** (Fedora Atomic).

Module #1 is **Network Shares**, a graphical SMB/CIFS mount manager that turns permanent network drives into a 60-second, no-terminal flow backed by systemd `.mount`/`.automount` units and a minimal, auditable polkit helper.

![PlasmaQoL Overview](docs/screenshots/m1-overview.png)

## Current Status

| Milestone | Scope | Status |
|---|---|---|
| **M0 — Skeleton** | Repo, Fedora 45 distrobox dev workflow, Kirigami suite shell, stub helper, unit tests, CI | **Complete** |
| **M1 — Read-only overview** | Live systemd CIFS units + `/etc/fstab` + `/proc/self/mountinfo`, live status, Open in Dolphin | **Complete** |
| **M2 — Add & apply (manual)** | Wizard (manual entry), unit generator, transactional `plasmaqol-helper`, backups & rollback | **Complete** |
| **M3 — Discovery & sign-in** | Live mDNS (`KDNSSD`) + WS-Discovery (`KDSoap`) discovery, `smbclient` connection test & share listing | **Complete** |
| **M4 — Diagnostics & tray** | `mount.cifs` + kernel CIFS error decoder, Logs tab, `KNotification` alerts, `KStatusNotifierItem` tray | **Complete** |
| **M5 — Take over & restore** | Adopt `/etc/fstab` entries, backup restore UI, opt-in scoped passwordless polkit rule | **Complete** |
| **M6 — Packaging & docs** | Install/uninstall scripts, RPM spec, GIF walkthroughs, final docs & screenshots | Next |

## Architecture & Docs

- [docs/architecture.md](docs/architecture.md) — Targets, module boundaries, and runtime design
- [docs/security-model.md](docs/security-model.md) — Privilege boundary, SELinux-safe atomic writes, secret handling
- [CONTRIBUTING.md](CONTRIBUTING.md) — Building inside a Fedora distrobox and running natively on Bazzite
- [mockups/index.html](mockups/index.html) & [mockups/screens/](mockups/screens/) — Full UI mockups for all 8 screens

## Quick Start (Bazzite / Fedora)

PlasmaQoL links against the Qt 6 and KDE Frameworks 6 runtime libraries that already ship with Bazzite — **no `rpm-ostree` layering is required**.

See [CONTRIBUTING.md](CONTRIBUTING.md) for the full distrobox setup. Once your `plasmaqol-dev` container is created:

```bash
# Configure, build, and run unit + fake-root helper tests
distrobox enter plasmaqol-dev -- cmake --preset dev
distrobox enter plasmaqol-dev -- cmake --build --preset dev
distrobox enter plasmaqol-dev -- env QT_QPA_PLATFORM=offscreen ctest --preset dev --output-on-failure

# Run natively on the Bazzite host
./build/dev/bin/plasmaqol
```

## License

Licensed under the [GNU General Public License v3.0 or later](LICENSE) (`GPL-3.0-or-later`).
