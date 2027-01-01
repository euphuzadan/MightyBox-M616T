# Optional SMB client

**For an existing development installation only.** These steps install software as root. Keep your current box unchanged when reviewing the RC4 source.

The default Alpine bootstrap and HTTPS build need no changes. To enable SMB,
copy `mighty-smb.c` and `install-mighty-smb.sh` from this directory into the
same private directory on the box. Use LF line endings. In the box's Alpine
SSH session as root, change to that directory and run

```sh
sh ./install-mighty-smb.sh
ldd /usr/local/bin/mighty-smb
```

Check that the output resolves `libsmbclient.so.0` with no missing libraries
or symbols. The script needs access to Alpine package mirrors and temporary
disk space for GCC and Samba headers. It builds for the running architecture,
replaces the helper after compilation succeeds, and removes temporary build
dependencies. It keeps `libsmbclient` installed. No Samba server is required.

Repeat after replacing the Alpine filesystem or updating the helper source.
To disable the helper, remove `/usr/local/bin/mighty-smb`. Leave the library
installed if other tools use it.

## On the TV

1. Open **Games → Network → Connection settings** and select **SMB 2/3**.
2. Enter your server's private IPv4 address and the credentials of a dedicated read-only local account. Use a trusted LAN. The helper allows SMB2 through SMB3 on TCP port 445. It does not require SMB3 encryption.
3. Enter the share name alone, for example `Games`. Leave Folder empty for the share root or use a relative path like `Consoles/NES`. The TV keyboard accepts up to 63 printable ASCII characters per text field.
4. Choose **Test and save**. The box saves only after it can list the directory. If the test fails, the last saved settings remain active. A blank password retains the previous password only for the same IP and username.
5. Pick a console, then a game. Only the selected directory is listed. Subfolders, unsupported names, standalone BIN files and multi-file CUE games are skipped. The limit is 10,000 games. Files are checked for expected size and console format before launch.

The helper reads the share without writing to it. The password is sent to the helper over a pipe and saved unencrypted in `/var/lib/mighty-games/storage.conf` (mode 0600). Keep this file out of backups you share. Never use an administrator login. **Forget login** clears the saved SMB settings and returns to HTTPS. It leaves local game saves and the HTTPS certificate intact.

Switching to HTTPS keeps the saved SMB login. Use **Forget login** to remove it even when HTTPS is selected. **Reset settings** also removes the login. A standard settings backup excludes it.

## Testing a development build

Run the daemon's `--check-menu` and `--check-library` checks from a compatible staging environment. Verify a failed login, a successful list and game launch, reconnection after reboot, and switching back to HTTPS. Use a test account and a game you have permission to use. The built-in self-checks alone cannot verify real server compatibility.
