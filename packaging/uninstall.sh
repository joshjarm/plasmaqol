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

# shellcheck source=/dev/null
source "$(dirname "${BASH_SOURCE[0]}")/install-state.sh"

remove_owned() {
    local path=$1
    shift
    if owns_file "$path"; then
        run "$@" rm -f -- "$path"
    elif [[ -e "$path" || -L "$path" ]]; then
        echo "    Keeping modified or untracked file: $path"
    fi
    run rm -f -- "$RECEIPTS/${path##*/}"
}

echo "==> Removing installed user files"
remove_owned "${HOME}/.local/bin/plasmaqol"
remove_owned "${HOME}/.local/bin/plasmaqol-rdp"
remove_owned "${HOME}/.local/share/applications/io.github.joshjarm.plasmaqol.desktop"
remove_owned "${HOME}/.local/share/icons/hicolor/scalable/apps/io.github.joshjarm.plasmaqol.svg"
remove_owned "${HOME}/.local/share/knotifications6/plasmaqol.notifyrc"
remove_owned "${HOME}/.local/share/krunner/dbusplugins/plasma-runner-plasmaqol.desktop"
remove_owned "${HOME}/.local/share/metainfo/io.github.joshjarm.plasmaqol.metainfo.xml"

if command -v update-desktop-database >/dev/null 2>&1; then
    run update-desktop-database "${HOME}/.local/share/applications" || true
fi

echo "==> Removing privileged helper and polkit policy (requires sudo)"
HELPER_PATH=/usr/local/libexec/plasmaqol/plasmaqol-helper
POLICY_PATH=/usr/share/polkit-1/actions/io.github.joshjarm.plasmaqol.policy
remove_owned "$POLICY_PATH" sudo
remove_owned "$HELPER_PATH" sudo
run rmdir "$RECEIPTS" 2>/dev/null || true

if [[ "${PURGE_POLKIT_RULE}" -eq 1 ]]; then
    run sudo rm -f /etc/polkit-1/rules.d/50-plasmaqol.rules /etc/plasmaqol/passwordless
fi

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "Uninstall preview complete."
else
    echo "PlasmaQoL uninstall complete."
fi
echo "Note: Your existing shares, credentials, and backups in /etc/plasmaqol/ were kept intact."
