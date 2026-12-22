#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Run from the source root after building both presets. No host writes or sudo.
set -euo pipefail
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
export HOME="$work/home"
mkdir -p "$HOME" "$work/bin" "$work/usr/share/polkit-1/actions"
cp -R packaging data "$work/"
sed -i -e "s|/usr/|$work/usr/|g" -e "s|/run/ostree-booted|$work/ostree-booted|g" \
    "$work/packaging/install.sh" "$work/packaging/uninstall.sh"
export PATH="$work/bin:$PATH"
cat > "$work/bin/sudo" <<'STUB'
#!/usr/bin/env bash
set -eu
[[ "${!#}" == "${HOME%/home}/usr/"* ]] || exit 1
case $1 in
    install) shift; args=()
        while (( $# )); do
            case "$1" in
                -o|-g) shift 2 ;;
                *) args+=("$1"); shift ;;
            esac
        done
        exec install "${args[@]}" ;;
    rm) exec "$@" ;;
    restorecon) exit 0 ;;
    *) exit 1 ;;
esac
STUB
chmod +x "$work/bin/sudo"
installer="$work/packaging/install.sh"
uninstaller="$work/packaging/uninstall.sh"
helper="$work/usr/local/libexec/plasmaqol/plasmaqol-helper"
policy="$work/usr/share/polkit-1/actions/io.github.joshjarm.plasmaqol.policy"
runner="$HOME/.local/share/krunner/dbusplugins/plasma-runner-plasmaqol.desktop"

if bash "$installer" --dry-run --build-dir="$PWD/build/dev"; then
    echo "Installer accepted a development helper" >&2
    exit 1
fi
bash "$installer" --dry-run --build-dir="$PWD/build/release"
test ! -e "$HOME/.local"
test ! -e "$helper"
bash "$installer" --build-dir="$PWD/build/release"
cmp "$helper" build/release/bin/plasmaqol-helper
cmp "$policy" packaging/io.github.joshjarm.plasmaqol.policy
cmp "$runner" data/plasma-runner-plasmaqol.desktop
bash "$uninstaller" --dry-run
test -x "$helper"
bash "$uninstaller"
test ! -e "$policy"
test ! -e "$helper"
test ! -e "$runner"

echo external > "$policy"
bash "$installer" --build-dir="$PWD/build/release"
echo modified > "$runner"
bash "$uninstaller"
grep -qx external "$policy"
grep -qx modified "$runner"
