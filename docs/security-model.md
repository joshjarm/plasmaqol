# PlasmaQoL Security Model

> Version 0.1.0 — Full v1 security architecture and verified invariants.

## Threat model & trust boundaries

1. **Unprivileged GUI (`plasmaqol`):** Runs strictly as the desktop user. It can read `/etc/fstab`, `/proc/self/mountinfo`, `/etc/plasmaqol/shares.d/*.json`, `/etc/plasmaqol/backups/*/manifest.json`, and systemd unit state, and can run unprivileged discovery/probing. It **cannot** modify `/etc`, `/usr/local`, or root-owned credential files.
2. **Single auditable root boundary (`plasmaqol-helper`):**
   - Links **`libQt6Core.so.6` only** (zero GUI, network, QML, or KDE Frameworks dependencies).
   - Installed `root:root` mode `0755` at `/usr/local/libexec/plasmaqol/plasmaqol-helper` with a dedicated Polkit action in `/etc/polkit-1/actions/io.github.joshjarm.plasmaqol.policy` requiring `auth_admin`.
   - Reads a versioned JSON transaction (`"version": 1`) on `stdin`, never executes shell strings (`QProcess` with explicit argument lists only), and pre-validates every op before mutating any file.

## Enforced invariants (verified by `TestHelperTransactions` & `TestUnitGenerator`)

- **Ownership isolation:** The helper refuses to overwrite or delete any `/etc/systemd/system/*.mount` or `*.automount` file that does not carry the `X-PlasmaQoL-Id=` ownership marker.
- **Path & input validation:**
  - Share IDs must match `^[A-Za-z0-9][A-Za-z0-9_-]{0,63}$`.
  - Unit names must match `^[A-Za-z0-9_.:\\-]+\.(mount|automount)$` (no `/` or `..`).
  - Mount points must be canonical absolute paths outside system roots (`/`, `/etc`, `/usr`, `/var`, `/var/mnt`, `/mnt`, `/boot`, `/proc`, `/sys`, `/dev`, `/run`, `/root`).
  - Extra `mount.cifs` options are checked against an explicit allowlist and strict value regex (blocking `credentials=`, `password=`, `username=`, commas, spaces, or newlines).
  - `remove_mount_dir_if_empty` uses `rmdir()` only — **never** `rm -rf`.
- **Secret isolation & AES-256-GCM encryption:**
  - By default when `systemd-creds` is available, `plasmaqol-helper` pipes credentials strictly over `stdin` into `systemd-creds encrypt --name=smb --with-key=auto - -` (**AES-256-GCM** authenticated encryption bound to TPM2 + host key) and writes the ciphertext to `/etc/plasmaqol/credentials/<share-id>.cred.enc` (`0600` inside `0700` dir). Plaintext never touches disk; systemd decrypts on demand via `LoadCredentialEncrypted=smb:...` into an unswappable RAM-only `/run/credentials/<unit>/smb` (`credentials=%d/smb`) strictly while mounting.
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
