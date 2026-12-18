# Manual & Integration Testing with a Throwaway Samba Container

To exercise real SMB mounts, credential rotation, and error decoding safely without risking your production NAS, spin up a disposable Samba container with `podman`:

```bash
# 1. Create throwaway share folders
mkdir -p /tmp/pqol-smb/{public,private}
echo "hello from guest share" > /tmp/pqol-smb/public/readme.txt
echo "hello from private share" > /tmp/pqol-smb/private/secret.txt

# 2. Launch a disposable Samba server (rootless podman on localhost:4450 or sudo on :445)
sudo podman run --rm --name pqol-test-smb \
  -p 445:445 \
  -v /tmp/pqol-smb/public:/shares/public:Z \
  -v /tmp/pqol-smb/private:/shares/private:Z \
  ghcr.io/servercontainers/samba \
  -s "public;/shares/public;yes;no;yes;all" \
  -s "private;/shares/private;yes;no;no;testuser" \
  -u "testuser;testpass"
```

## Scenarios to verify end-to-end

1. **Discovery & Test connection:** Open **Add Share**, enter `127.0.0.1`, test with `testuser` / `testpass`, confirm dialect (`SMB 3.1.1`) and share list (`public`, `private`).
2. **Automount & idle unmount:** Add `public` as *When first opened* → confirm status shows `Ready` without mounting → click **Open** in Dolphin → confirm status flips to `Mounted` and disk usage appears.
3. **Error decoding (Error 13):** Add `private` with a deliberately wrong password → click **Mount** → confirm notification with **Fix…** appears → open Diagnostics page → confirm `Wrong password or no access` (`STATUS_LOGON_FAILURE`) → click **Update password**, enter `testpass` → confirm mount succeeds.
4. **Backup & restore:** Open **Settings → Backups & Restore**, confirm transactions appear with timestamps, and test restoring a prior transaction.
5. **Cleanup:** Stop the container (`sudo podman stop pqol-test-smb`), remove test shares from PlasmaQoL, and delete `/tmp/pqol-smb`.
