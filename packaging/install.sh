#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs PlasmaQoL on Bazzite / Fedora Atomic:
#   - GUI app, desktop entry, icon, and notification config -> ~/.local/
#   - Hardened privileged helper (release build)           -> /usr/local/libexec/plasmaqol/plasmaqol-helper
#   - Polkit action policy (custom auth prompt)            -> /usr/share/polkit-1/actions/ (when writable)

set -euo pipefail

ROOT_DIR="$(CDPATH='' cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build/release"
DRY_RUN=0

for arg in "$@"; do
    case "$arg" in
        --dry-run) DRY_RUN=1 ;;
        --build-dir=*) BUILD_DIR="${arg#*=}" ;;
        -h|--help)
            echo "Usage: $0 [--dry-run] [--build-dir=PATH]"
            echo "Installs PlasmaQoL user files to ~/.local and hardened helper to /usr/local/libexec/plasmaqol."
            exit 0
            ;;
        *)
            echo "Unknown option: $arg" >&2
            exit 1
            ;;
    esac
done

APP_BIN="${BUILD_DIR}/bin/plasmaqol"
RDP_BIN="${BUILD_DIR}/bin/plasmaqol-rdp"
HELPER_BIN="${BUILD_DIR}/bin/plasmaqol-helper"

if [[ ! -x "${APP_BIN}" || ! -x "${RDP_BIN}" || ! -x "${HELPER_BIN}" ]]; then
    echo "Release binaries not found in ${BUILD_DIR}/bin." >&2
    echo "Build the hardened release preset first:" >&2
    echo "  distrobox enter plasmaqol-dev -- cmake --preset release" >&2
    echo "  distrobox enter plasmaqol-dev -- cmake --build --preset release" >&2
    exit 1
fi

# Probe the exact candidate as the calling user, including for --dry-run.
# Pin a private copy during real installs so a concurrent rebuild cannot swap it.
if [[ "$DRY_RUN" -eq 0 ]]; then
    staging=$(mktemp -d)
    trap 'rm -rf -- "$staging"' EXIT
    cp -- "$HELPER_BIN" "$staging/plasmaqol-helper"
    HELPER_BIN="$staging/plasmaqol-helper"
fi
if ! printf '%s\n' '{"version":2,"ops":[{"op":"ping"}]}' |
    PLASMAQOL_ROOT=/tmp "$HELPER_BIN" |
    python3 -I -c '
import json, sys
try:
    reply = json.load(sys.stdin)
    row, = reply["results"]
    valid = (reply.get("ok") is True and reply.get("version") == 2
             and row.get("op") == "ping" and row.get("status") == "ok"
             and row.get("root") == "/" and row.get("fakeRootEnabled") is False)
except (AttributeError, KeyError, TypeError, ValueError):
    valid = False
sys.exit(0 if valid else 1)
'; then
    echo "Refusing to install: expected a hardened release helper with fake-root support disabled." >&2
    exit 1
fi

# shellcheck source=/dev/null
source "${ROOT_DIR}/packaging/install-state.sh"

install_user_file() {
    local mode=$1 source=$2 path=$3
    run install -Dm"$mode" "$source" "$path"
    record_install "$path"
}

run mkdir -p "$RECEIPTS"
echo "==> Installing user application files to ~/.local"
install_user_file 755 "${APP_BIN}" "${HOME}/.local/bin/plasmaqol"
install_user_file 755 "${RDP_BIN}" "${HOME}/.local/bin/plasmaqol-rdp"
install_user_file 644 "${ROOT_DIR}/data/io.github.joshjarm.plasmaqol.desktop" \
    "${HOME}/.local/share/applications/io.github.joshjarm.plasmaqol.desktop"
install_user_file 644 "${ROOT_DIR}/data/icons/io.github.joshjarm.plasmaqol.svg" \
    "${HOME}/.local/share/icons/hicolor/scalable/apps/io.github.joshjarm.plasmaqol.svg"
install_user_file 644 "${ROOT_DIR}/data/plasmaqol.notifyrc" \
    "${HOME}/.local/share/knotifications6/plasmaqol.notifyrc"
install_user_file 644 "${ROOT_DIR}/data/plasma-runner-plasmaqol.desktop" \
    "${HOME}/.local/share/krunner/dbusplugins/plasma-runner-plasmaqol.desktop"

install_user_file 644 "${ROOT_DIR}/data/io.github.joshjarm.plasmaqol.metainfo.xml" \
    "${HOME}/.local/share/metainfo/io.github.joshjarm.plasmaqol.metainfo.xml"

if command -v update-desktop-database >/dev/null 2>&1; then
    run update-desktop-database "${HOME}/.local/share/applications" || true
fi

echo "==> Installing hardened privileged helper (requires sudo)"
HELPER_PATH=/usr/local/libexec/plasmaqol/plasmaqol-helper
POLICY_PATH=/usr/share/polkit-1/actions/io.github.joshjarm.plasmaqol.policy
run sudo install -d -o root -g root -m 0755 /usr/local/libexec/plasmaqol
run sudo install -o root -g root -m 0755 "${HELPER_BIN}" "$HELPER_PATH"
record_install "$HELPER_PATH"

POLICY_INSTALLED=0
if [[ -e "$POLICY_PATH" || -L "$POLICY_PATH" ]] && ! owns_file "$POLICY_PATH"; then
    echo "    Keeping existing polkit policy managed outside this installation."
elif [[ -f /run/ostree-booted && ! -w /usr/share/polkit-1/actions ]]; then
    echo "    Read-only /usr detected. pkexec will use its standard admin prompt."
else
    run sudo install -o root -g root -m 0644 "${ROOT_DIR}/packaging/io.github.joshjarm.plasmaqol.policy" "$POLICY_PATH"
    record_install "$POLICY_PATH"
    POLICY_INSTALLED=1
fi

if command -v restorecon >/dev/null 2>&1; then
    run sudo restorecon -v "$HELPER_PATH" || true
    if [ "${POLICY_INSTALLED}" -eq 1 ]; then
        run sudo restorecon -v "$POLICY_PATH" || true
    fi
fi

if [[ "$DRY_RUN" -eq 1 ]]; then
    echo "Installation preview complete."
else
    echo "Done! Launch PlasmaQoL from your application menu or run: plasmaqol"
fi
echo "To undo this installation cleanly, run: ${ROOT_DIR}/packaging/uninstall.sh"
