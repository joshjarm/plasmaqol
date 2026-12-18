# Manual & Integration Testing with a Throwaway Samba Container

To exercise real SMB mounts, credential rotation, and error decoding safely without risking your production NAS, spin up a disposable Samba container with `podman`:

```bash
# 1. Create throwaway share folders
mkdir -p /tmp/pqol-smb/{public,private}
echo "hello from guest share" > /tmp/pqol-smb/public/readme.txt
echo "hello from private share" > /tmp/pqol-smb/private/secret.txt

# 2. Launch a disposable Samba server bound strictly to localhost:445
sudo podman run -d --rm --name pqol-test-smb \
  --hostname pqol-test-nas \
  -p 127.0.0.1:445:445 \
  -v /tmp/pqol-smb/public:/shares/public:Z \
  -v /tmp/pqol-smb/private:/shares/private:Z \
  -e ACCOUNT_testuser=testpass \
  -e UID_testuser=1000 \
  -e SAMBA_GLOBAL_CONFIG_map_SPACE_to_SPACE_guest="Bad User" \
  -e SAMBA_VOLUME_CONFIG_public="[public]; path=/shares/public; guest ok = yes; read only = no; browseable = yes; comment = Guest test share" \
  -e SAMBA_VOLUME_CONFIG_private="[private]; path=/shares/private; guest ok = no; read only = no; browseable = yes; valid users = testuser; comment = Authenticated test share" \
  ghcr.io/servercontainers/samba:smbd-only-latest
```

## Scenarios to verify end-to-end

1. **Discovery & Test connection:** Open **Add Share**, enter `127.0.0.1`, test with `testuser` / `testpass`, confirm dialect (`SMB 3.1.1`) and share list (`public`, `private`).
2. **Automount & idle unmount:** Add `public` as *When first opened* → confirm status shows `Ready` without mounting → click **Open** in Dolphin → confirm status flips to `Mounted` and disk usage appears.
3. **Error decoding (Error 13):** Add `private` with a deliberately wrong password → click **Mount** → confirm notification with **Fix…** appears → open Diagnostics page → confirm `Wrong password or no access` (`STATUS_LOGON_FAILURE`) → click **Update password**, enter `testpass` → confirm mount succeeds.
4. **Backup & restore:** Open **Settings → Backups & Restore**, confirm transactions appear with timestamps, and test restoring a prior transaction.
5. **Cleanup:** Stop the container (`sudo podman stop pqol-test-smb`), remove test shares from PlasmaQoL, and delete `/tmp/pqol-smb`.
