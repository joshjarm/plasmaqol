#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Both scripts supply fixed destinations. Never read a sudo target from user state.
RECEIPTS="${HOME}/.local/state/plasmaqol/install"

run() {
    if [[ "$DRY_RUN" -eq 1 ]]; then
        echo "[dry-run] $*"
    else
        "$@"
    fi
}

owns_file() {
    local path=$1 receipt="$RECEIPTS/${1##*/}"
    [[ -f "$path" && ! -L "$path" && -f "$receipt" ]] &&
        sha256sum < "$path" | cmp -s - "$receipt"
}

record_install() {
    local path=$1
    if [[ "$DRY_RUN" -eq 0 ]]; then
        sha256sum < "$path" > "$RECEIPTS/${path##*/}"
    fi
}
