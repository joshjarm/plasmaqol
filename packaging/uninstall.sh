#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Cleanly removes PlasmaQoL user files, privileged helper, and polkit action policy.
# By default, existing managed systemd mounts and /etc/plasmaqol/ backups are preserved
# so uninstalling the GUI never breaks active network mounts.

set -euo pipefail

DRY_RUN=0
PURGE_POLKIT_RULE=0

for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY_RUN=1 ;;
        --purge-polkit-rule) PURGE_POLKIT_RULE=1 ;;
        -h|--help)
            echo "Usage: $0 [--dry-run] [--purge-polkit-rule]"
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

run() {
    if [[ "${DRY_RUN}" -eq 1 ]]; then
        echo "[dry-run] $*"
    else
        "$@"
    fi
}

echo "==> Removing user files from ~/.local and ~/.config/autostart"
run rm -f "${HOME}/.local/bin/plasmaqol"
run rm -f "${HOME}/.local/share/applications/io.github.joshjarm.plasmaqol.desktop"
run rm -f "${HOME}/.local/share/icons/hicolor/scalable/apps/io.github.joshjarm.plasmaqol.svg"
run rm -f "${HOME}/.local/share/knotifications6/plasmaqol.notifyrc"
run rm -f "${HOME}/.config/autostart/io.github.joshjarm.plasmaqol.desktop"

if command -v update-desktop-database >/dev/null 2>&1; then
    run update-desktop-database "${HOME}/.local/share/applications" || true
fi

echo "==> Removing privileged helper and polkit policy (requires sudo)"
run sudo rm -f /usr/local/libexec/plasmaqol/plasmaqol-helper
run sudo rmdir /usr/local/libexec/plasmaqol 2>/dev/null || true
run sudo rm -f /etc/polkit-1/actions/io.github.joshjarm.plasmaqol.policy

if [[ "${PURGE_POLKIT_RULE}" -eq 1 ]]; then
    run sudo rm -f /etc/polkit-1/rules.d/50-plasmaqol.rules
fi

echo "PlasmaQoL binaries and polkit action removed."
echo "Note: Your existing shares, credentials, and backups in /etc/plasmaqol/ were kept intact."
