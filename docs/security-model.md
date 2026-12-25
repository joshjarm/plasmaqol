# PlasmaQoL Security Model

Version 1.3.0 uses helper protocol v2.

## Threat model & trust boundaries

1. **Unprivileged GUI (`plasmaqol`):** Runs strictly as the desktop user. It can read `/etc/fstab`, `/proc/self/mountinfo`, `/etc/plasmaqol/shares.d/*.json`, `/etc/plasmaqol/backups/*/manifest.json`, and systemd unit state, and can run unprivileged discovery/probing. It **cannot** modify `/etc`, `/usr/local`, or root-owned credential files.
2. **Single auditable root boundary (`plasmaqol-helper`):**
   - Links **`libQt6Core.so.6` only** (zero GUI, network, QML, or KDE Frameworks dependencies).
   - The shell installer probes the selected binary with an unprivileged ping and requires fake-root support to be disabled. Use a trusted build directory even for previews, since this check runs the selected binary.
   - The shell installer writes the root-owned helper at `/usr/local/libexec/plasmaqol/plasmaqol-helper` with mode `0755`. On a writable system it can add `/usr/share/polkit-1/actions/io.github.joshjarm.plasmaqol.policy` with `auth_admin`. It preserves foreign policies and skips the policy on read-only Atomic systems, where `pkexec` uses its standard authorization prompt. The RPM binds its policy to `/usr/libexec/plasmaqol/plasmaqol-helper`.
   - The helper accepts one version 2 JSON transaction on stdin, capped at 4 MiB. It checks the complete request before mutation and runs commands with explicit argument lists.

## Enforced invariants (verified by `TestHelperTransactions` & `TestUnitGenerator`)

- **Ownership isolation:** The helper refuses to overwrite or delete any `/etc/systemd/system/*.mount` or `*.automount` file that does not carry the `X-PlasmaQoL-Id=` ownership marker.
- **Path & input validation:**
  - Share IDs must match `^[A-Za-z0-9][A-Za-z0-9_-]{0,63}\z`.
  - Unit names must match `^[A-Za-z0-9_.:\\-]+\.(mount|automount)\z` (no `/` or `..`). `\z` is used instead of `$`, which would also accept a trailing line break.
  - Mount points must be canonical absolute paths outside system roots (`/`, `/etc`, `/usr`, `/var`, `/var/mnt`, `/mnt`, `/boot`, `/proc`, `/sys`, `/dev`, `/run`, `/root`).
  - Protocols are limited to `cifs`, `nfs` and `sshfs`. The helper picks the filesystem type and base options for each one. Server and SSH user names cannot start with `-`, which mount tools could read as an option.
  - Extra mount options are checked against an explicit allowlist and strict value regex (blocking `credentials=`, `password=`, `username=`, commas, spaces, or newlines).
  - `remove_mount_dir_if_empty` uses `rmdir()` only — **never** `rm -rf`.
- **Rollback covers more than files:** If an operation fails, the helper restores every file and removes the folders it created. Units that the transaction started, stopped, enabled or disabled go back to their earlier state.
- **Secret isolation & AES-256-GCM encryption:**
  - By default when `systemd-creds` is available, `plasmaqol-helper` pipes credentials strictly over `stdin` into `systemd-creds encrypt --name=smb --with-key=auto - -` (**AES-256-GCM** authenticated encryption bound to TPM2 + host key) and writes the ciphertext to `/etc/plasmaqol/credentials/<share-id>.cred.enc` (`0600` inside `0700` dir). Plaintext never touches disk; systemd decrypts on demand via `LoadCredentialEncrypted=smb:...` into an unswappable RAM-only `/run/credentials/<unit>/smb` (`credentials=%d/smb`) strictly while mounting.
  - A saved password belongs to one account. If the user name, domain or storage of a share changes, the password has to be entered again, and switching to guest access deletes it.
  - SSHFS shares never use a saved password. They sign in with the SSH key of the root user.
  - Users can alternatively opt into a classic root-only `0600` file (`/etc/plasmaqol/credentials/<share-id>.cred`) in the wizard.
  - The helper rejects `write_share_meta` if any `password` key is present, and rejects control characters or newlines in credential values.
  - Connection tests (`SmbClientProbe`) pass credentials to `smbclient` via an owner-only `0600` temporary file (deleted immediately on process exit) — never on CLI arguments (`argv`).
  - Backup directories use `0755` for metadata (`manifest.json`, containing no secrets) and strictly `0700` for `files/` (containing backed-up file copies including any `.cred` files).
- **SELinux-safe atomic writes:** Every file mutation writes to a temporary file (`mkstemp`) inside the **destination directory** (inheriting `systemd_unit_file_t`, `etc_t`, etc.), applies `fchmod()`, calls `fsync()`, and atomically `rename()`s into place.
- **Compile-time fake-root guard:** `PLASMAQOL_ROOT` is honored **only** when compiled with `-DPLASMAQOL_ENABLE_FAKE_ROOT=ON` (dev/test preset). Release builds (`--preset release`) compile out the code path completely via `#ifdef PLASMAQOL_ENABLE_FAKE_ROOT`.
- **Opt-in least-privilege polkit rule:** Passwordless mount/unmount is **off by default**. When opted in, the helper itself generates `/etc/polkit-1/rules.d/50-plasmaqol.rules` (never accepting raw JavaScript from the GUI), granting `org.freedesktop.systemd1.manage-units` only when:
  - `subject.local && subject.active && subject.isInGroup("wheel")`,
  - `action.lookup("verb")` is strictly `"start"`, `"stop"`, or `"restart"`, and
  - `action.lookup("unit")` matches the exact allowlist of currently managed PlasmaQoL units.

  Only root can look into `rules.d`, so the helper also writes `/etc/plasmaqol/passwordless`. The file only tells the application that the rule exists and grants nothing.

## Per-user files and generated scripts

Every module except Network Shares runs without elevated privileges and writes only to the user's own configuration and data directories.

- **Generated KWin scripts:** Settings are embedded as JSON produced by `QJsonDocument`, never by joining strings into code. Modes and styles are limited to fixed values, and numbers are clamped.
- **Custom commands:** A command shortcut is stored as the `Exec` line of a launcher in `~/.local/share/applications`, or in `~/.local/share/kglobalaccel` if it is app-specific, and runs with the user's permissions. `%` is escaped so that it cannot act as a field code. Deleting a shortcut removes the launcher only if it carries the command-shortcut marker.
- **Files owned by other applications:** The KDE menu layout and in-app shortcut files are replaced atomically. If the existing menu layout cannot be read or is not valid XML, the change is refused and the file is left alone. Entries that PlasmaQoL does not understand are kept.
