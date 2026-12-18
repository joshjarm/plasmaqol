# Contributing & Local Development (Bazzite / Fedora Atomic)

PlasmaQoL is built with **C++20, Qt 6, Kirigami, and KDE Frameworks 6**. Because Bazzite (Fedora Atomic) keeps `/usr` read-only, we compile inside a **Fedora distrobox** matching the host's Fedora version and run the resulting binaries directly on the host (where all Qt 6 / KF6 runtime libraries already ship — no `rpm-ostree` layering required).

## 1. Create the build distrobox

Check your host Fedora version (`grep VERSION_ID /etc/os-release`, e.g. `45`), then create a matching distrobox:

```bash
distrobox create --name plasmaqol-dev \
  --image registry.fedoraproject.org/fedora-toolbox:45 \
  --yes
```

Install the build toolchain and Qt 6 / KF6 development headers inside the container.

> **ABI tip on Bazzite:** Bazzite images sometimes lag Fedora `updates` by a week or two (for example, host Qt `6.11.x` while Fedora `updates` has `6.12.x`). Check `rpm -q qt6-qtbase` on the host; if the base `fedora` repo matches your host Qt minor version, install with `--disablerepo=updates` for Qt/KF6 so compiled binaries always load cleanly against the host libraries (Qt/KF6 are backward-compatible, not forward-compatible across minor versions).

```bash
distrobox enter plasmaqol-dev -- sudo dnf install --disablerepo=updates -y \
  gcc-c++ cmake ninja-build extra-cmake-modules clang-tools-extra \
  qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel qt6-qttools-devel \
  kf6-kirigami-devel kf6-kirigami-addons-devel \
  kf6-kcoreaddons-devel kf6-kconfig-devel kf6-ki18n-devel \
  kf6-kiconthemes-devel kf6-kdbusaddons-devel kf6-kio-devel \
  kf6-knotifications-devel kf6-kstatusnotifieritem-devel kf6-kdnssd-devel \
  kf6-qqc2-desktop-style kf6-breeze-icons \
  kdsoap-ws-discovery-client-devel \
  samba-client cifs-utils
```

## 2. Configure, build, and test (inside the distrobox)

```bash
distrobox enter plasmaqol-dev -- cmake --preset dev
distrobox enter plasmaqol-dev -- cmake --build --preset dev
distrobox enter plasmaqol-dev -- ctest --preset dev --output-on-failure
```

For a release build (which disables the test-only `PLASMAQOL_ROOT` fake-root hook in `plasmaqol-helper`):

```bash
distrobox enter plasmaqol-dev -- cmake --preset release
distrobox enter plasmaqol-dev -- cmake --build --preset release
```

## 3. Run on the Bazzite host

Because the host and `plasmaqol-dev` share the exact Fedora/Qt6/KF6 ABI and QML resources are compiled into the binary, run the app directly on the host:

```bash
./build/dev/bin/plasmaqol
```

## 4. Code formatting & static analysis

Format C++ sources using `.clang-format`:

```bash
distrobox enter plasmaqol-dev -- find src tests -name '*.h' -o -name '*.cpp' | \
  xargs distrobox enter plasmaqol-dev -- clang-format -i
```

Check formatting without modifying files (same check run in CI):

```bash
distrobox enter plasmaqol-dev -- bash -c \
  "find src tests \( -name '*.h' -o -name '*.cpp' \) -print0 | xargs -0 clang-format --dry-run --Werror"
```

Run `clang-tidy` against `build/dev/compile_commands.json`:

```bash
distrobox enter plasmaqol-dev -- run-clang-tidy -p build/dev src/
```

## 5. Commit & testing conventions

- Keep commits small, focused, and conventional (`feat:`, `fix:`, `test:`, `docs:`, `chore:`).
- Every new non-trivial class or parser gets a QtTest unit test under `tests/`.
- `plasmaqol-helper` tests **must** run against a fake root (`PLASMAQOL_ROOT`) and never touch host `/etc` or systemd.
