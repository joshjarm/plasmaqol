#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Installs PlasmaQoL on Bazzite / Fedora Atomic:
#   - GUI app, desktop entry, icon, and notification config -> ~/.local/
#   - Hardened privileged helper (release build)           -> /usr/local/libexec/plasmaqol/plasmaqol-helper
#   - Polkit action policy (custom auth prompt)            -> /etc/polkit-1/actions/io.github.joshjarm.plasmaqol.policy

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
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
HELPER_BIN="${BUILD_DIR}/bin/plasmaqol-helper"

if [[ ! -x "${APP_BIN}" || ! -x "${HELPER_BIN}" ]]; then
    echo "Release binaries not found in ${BUILD_DIR}/bin." >&2
    echo "Build the hardened release preset first:" >&2
    echo "  distrobox enter plasmaqol-dev -- cmake --preset release" >&2
    echo "  distrobox enter plasmaqol-dev -- cmake --build --preset release" >&2
    exit 1
fi

run() {
    if [[ "${DRY_RUN}" -eq 1 ]]; then
        echo "[dry-run] $*"
    else
        "$@"
    fi
}

echo "==> Installing user application files to ~/.local"
run install -Dm755 "${APP_BIN}" "${HOME}/.local/bin/plasmaqol"
run install -Dm644 "${ROOT_DIR}/data/io.github.joshjarm.plasmaqol.desktop" \
    "${HOME}/.local/share/applications/io.github.joshjarm.plasmaqol.desktop"
run install -Dm644 "${ROOT_DIR}/data/icons/io.github.joshjarm.plasmaqol.svg" \
    "${HOME}/.local/share/icons/hicolor/scalable/apps/io.github.joshjarm.plasmaqol.svg"
run install -Dm644 "${ROOT_DIR}/data/plasmaqol.notifyrc" \
    "${HOME}/.local/share/knotifications6/plasmaqol.notifyrc"
run install -Dm644 "${ROOT_DIR}/data/plasma-runner-plasmaqol.desktop" \
    "${HOME}/.local/share/krunner/dbusplugins/plasma-runner-plasmaqol.desktop"

if command -v update-desktop-database >/dev/null 2>&1; then
    run update-desktop-database "${HOME}/.local/share/applications" || true
fi

echo "==> Installing hardened privileged helper (requires sudo)"
run sudo install -d -o root -g root -m 0755 /usr/local/libexec/plasmaqol
run sudo install -o root -g root -m 0755 "${HELPER_BIN}" /usr/local/libexec/plasmaqol/plasmaqol-helper

POLICY_INSTALLED=0
if [ -w /usr/share/polkit-1/actions ] 2>/dev/null || [ ! -f /run/ostree-booted ]; then
    if run sudo install -o root -g root -m 0644 "${ROOT_DIR}/packaging/io.github.joshjarm.plasmaqol.policy" \
        /usr/share/polkit-1/actions/io.github.joshjarm.plasmaqol.policy 2>/dev/null; then
        POLICY_INSTALLED=1
    fi
fi
if [ "${POLICY_INSTALLED}" -eq 0 ]; then
    echo "    (Read-only /usr detected: skipping /usr/share/polkit-1/actions; pkexec will use its standard admin prompt.)"
fi

if command -v restorecon >/dev/null 2>&1; then
    run sudo restorecon -v /usr/local/libexec/plasmaqol/plasmaqol-helper || true
    if [ "${POLICY_INSTALLED}" -eq 1 ]; then
        run sudo restorecon -v /usr/share/polkit-1/actions/io.github.joshjarm.plasmaqol.policy || true
    fi
fi

echo "Done! Launch PlasmaQoL from your application menu or run: plasmaqol"
echo "To undo this installation cleanly, run: ${ROOT_DIR}/packaging/uninstall.sh"
