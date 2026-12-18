# PlasmaQoL Security Model

> Status: **M0 (Skeleton)** — foundational boundaries established; privileged operations arrive in M2/M5.

## Core principles

1. **Unprivileged GUI:** The Qt/Kirigami desktop application never runs as root.
2. **Single auditable privileged boundary:** All root mutations flow through one minimal executable (`plasmaqol-helper`), installed `root:root` (`0755`) at `/usr/local/libexec/plasmaqol/plasmaqol-helper` and invoked via `pkexec` with a dedicated polkit action policy in `/etc/polkit-1/actions/`.
3. **Zero trust in GUI input:** `plasmaqol-helper` accepts a versioned JSON transaction on `stdin`, parses and validates every field itself, never executes shell strings, rejects path traversal, and only modifies files it generated and tagged (`X-PlasmaQoL-Id`).
4. **Compile-time test isolation:** Fake-root redirection (`PLASMAQOL_ROOT`) is compiled in **only** when `-DPLASMAQOL_ENABLE_FAKE_ROOT=ON` (development/test presets). Release builds omit the code path completely via `#ifdef PLASMAQOL_ENABLE_FAKE_ROOT`.
5. **SELinux-safe atomic writes (M2+):** Temporary files are created inside the destination directory before `fsync()` + `rename()` so SELinux labels (such as `systemd_unit_file_t`, `etc_t`, and `mnt_t`) are preserved under Enforcing mode on Bazzite.
6. **Secret isolation (M2+):** Each share requiring credentials gets its own root-only `0600` file in `/etc/plasmaqol/credentials/<share-id>.cred` (inside a `0700` directory). Secrets are never written to `shares.d/*.json`, never logged, never passed on command-line arguments, and never read back into the UI.
7. **Transactional backups & rollback (M2+/M5):** Before mutating any system file, existing files are backed up to `/etc/plasmaqol/backups/<timestamp>/`. Failures roll back prior steps in the transaction.
8. **Opt-in least-privilege mount toggle (M5):** Passwordless mount/unmount is **off by default**. When opted in, the generated `/etc/polkit-1/rules.d/50-plasmaqol.rules` grants `org.freedesktop.systemd1.manage-units` only to active local `wheel` sessions, only for `start`/`stop`/`restart`, and only for the exact allowlist of managed PlasmaQoL unit names.
