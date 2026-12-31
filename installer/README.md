# MightyBox Installer

**Source preview only.** There is no signed MightyBox installer or uninstaller. The bootstrap scripts stop before downloading anything. Do not use the original Freetvbox commands to install or update this fork. See the [preview notes](../README.md).

## Recovery

If a MightyBox uninstall stops, keep the box powered and connected by Ethernet. Use the same computer and matching local build that started the uninstall. Keep its saved login and backups. If you no longer have that build, stop and ask the fork maintainer before changing the boot files.

For an original, unmodified Freetvbox installation only, follow [James Furey’s recovery instructions](https://furey.github.io/freetvbox/uninstall).

## Local development

The `freetvbox` command accepts only help and version requests. Device commands exit before discovery or login. Internal test fixtures still exercise the inherited installer with temporary files, test keys and local services. Run them away from live devices and saved credentials. Packaging and payload builds are disabled.

For desktop development, use Node.js 22.13 or later and run `npm ci` in `installer-app/`. On a POSIX shell, `npm run fake` opens the installer with a simulated box and no payload. Use `npm test` for unit tests.

## Tests

```sh
cd installer && npm test
../tools/test-powershell.sh
```

`installer/test/containers/run.sh` tests the way to a box in Service Mode with real addresses, a pretend box and a pretend router in a Linux container. `installer/test/containers/windows/run.sh` runs the Windows helper against a pretend `iphlpapi.dll`. Both need Docker.

`installer/test/containers/restore/run.sh` uninstalls with "Keep them", installs again and restores, with the real TVHeadend and the BusyBox version of the box, and compares the series, favourites and remote buttons.

`installer/test/containers/drive/run.sh` tests the set-up of a hard drive on image files in a privileged Linux container: drives that must stay untouched, read errors, and a set-up that stops part way. `erase.container.mjs` tests the erase of a used drive: Windows, Mac, Linux and network drives, a power cut at each write, a drive that changes after the look, and Fetch drives, which can't be erased. It also mounts, starts from and uninstalls from Fetch drives with one partition and with no partition table. Add `linux/arm/v7` to run it as 32-bit ARM programs. This feature is currently untested on a real drive.

`installer/test/containers/clear/run.sh` deletes old Fetch recordings on an XFS image that also holds Freetvbox files, with links, a lost connection, a power cut and a recording at the same time. It compares every other file before and after.

`installer/test/containers/copy/run.sh` builds the small ARM program that receives the files (`installer/receiver`) and sends files to it through the telnet server of BusyBox 1.21.1: broken and silent connections, changed bytes, a full drive, a slow link, and an installer that is stopped or killed. Set `PAYLOAD` to a payload folder to compare its time with the slower way.

`installer/test/windows/path-registry.ps1` tests the Path code of `install.ps1` in the registry of a real Windows PC. It uses a made-up key under `HKCU\Software`, deletes that key, and checks that the real user Path did not change:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File installer\test\windows\path-registry.ps1
```
