# MightyBox RC5 source preview

**For code review only. Keep your current installation in place.** MightyBox is an independent fork of Freetvbox v1.0.17 for the Fetch Mighty M616T. RC5 has no supported installer or online update channel. The device version is `1.0.17-mighty`, so record the Git commit with each test result.

## RC5 verification

On one M616T running factory firmware `1.0.2622`, we verified a rollback backup and upgraded a private RC4 installation to RC5. The daemon, games runner and web companion matched the staged binaries after reboot. The recorder, media helper and startup scripts stayed in place. Channel mappings, scheduled recordings, controller pairings and saves passed the post-boot comparison.

| Check | RC5 result |
| --- | --- |
| Native and ARM | 303 native test programs completed and the ARM suite passed. The optional Bluetooth scan and native second-disk mount were skipped. |
| Web companion | All 728 tests passed on the development build before the final source-preview label changes. |
| Retro games | Synthetic two-player and save compatibility tests passed on NES, SNES, Mega Drive, Master System and Atari 2600. |
| Display | Simulated 1080p rate switching and 50 cycles of 4K switching and restoration passed. |

The private build included locally imported cheats. The repository excludes those codes, credentials and device settings. Physical pad reconnection, real-game HDMI switching on RC5 and a fresh installation still need hardware verification.

## Earlier RC4 results

On 2 January 2027 we upgraded one M616T running factory firmware `1.0.2622` with a private RC4 build. The upgrade replaced the daemon, web companion, games runner and recorder. The startup scripts, media helper and factory firmware stayed in place. This repository excludes device settings, credentials and the private cheat catalogue.

| Check | Result |
| --- | --- |
| Backup and reboot | The rollback archive passed checksum verification. After reboot, all four installed files matched the staged binaries. |
| Live TV | Short streams from ABC, Seven, Nine, SBS and Ten returned HTTP 200 with no MPEG transport packet sync errors. |
| Recordings and recovery | Channel mappings and scheduled recording times were unchanged. The optional tuner watchdog resumed monitoring. |
| Games | Pairing data and saves retained their checksums. Audio and simulated two-player input checks passed. |

The first web run passed 728 of 729 checks. One settings navigation test timed out. All 28 tests in that file passed on rerun. Targeted native and ARM reruns passed after fixes to playback validation, display selection, Bluetooth test linking and the artwork test’s temporary update marker. A fresh install, a hardware restore, HDMI playback of a growing recording and physical controller input remain unverified.

## Earlier RC3 results

The 31 December 2026 trial used a private RC3 build with local additions on one M616T running firmware `1.0.2622`. It updated the daemon, web companion and startup script on an existing installation. The games runner, media helper and base firmware stayed in place. A clean build from this source still needs a full hardware trial.

| Check | Result and limits |
| --- | --- |
| Native and ARM | 266 native test programs and 15 ARM tests passed. The native run skipped privileged mounting and the optional vendor Bluetooth scan. The ARM mount test passed. |
| Playback | Six simulated growing-recording scenarios passed. The hardware diagnostic identified the expected playback mode. HDMI playback of a growing recording remains untested. |
| Tools and apps | 56 tooling tests, 643 desktop tests and 711 web tests passed. Emulated ARM checks covered 98 public assets, conditional requests and 89 compressed variants. |
| Installer | The initial run passed 1,261 checks and skipped 13. Two skipped tests passed separately on Linux across 1,487 simulated interruptions during uninstall and uninstall requests. The other 11 require Bun, macOS or PowerShell. |
| Upgrade and recovery | A disposable simulation covered a successful upgrade and 11 failure cases. The live trial replaced three files in separate steps. A power loss between steps can leave a mixed build. Backup verification passed. A hardware restore is still outstanding. |

After reboot the running programs matched the staged build and all 98 uncompressed web assets matched the test manifest. The box advertised the expected MightyBox name and model and retained its device ID. TV streams returned valid data. The DVR kept its schedule and still reported zero errors for a recording that finished before the upgrade.

Game saves and pairing data retained their checksums. The controller diagnostics passed with simulated input. Physical controllers, loading a save in a game and the Plex client interface still need hands-on checks.

## Review a clean checkout

Use a disposable checkout on a native Linux filesystem with a space-free path. Run as a regular user so permission checks run. The installer tests create temporary device files and loopback services. Keep live devices, saved credentials and SSH keys out of the test environment.

The preview CLI accepts only help and version requests. The desktop app requires explicit simulator mode. To try it, run `npm run fake` from `installer-app/` in a POSIX shell with its dependencies installed. The legacy deployment script and its Telnet helper are excluded. Internal installer modules and SSH tools can still change a real device.

For Debian 12, install Git, Clang, build-essential, Python 3, Node 24, npm, libdigest-sha-perl, OpenSSH client, curl, OpenSSL, xz-utils, unzip, xxd, Ruby, net-tools, procps, iproute2 and zsh. The ARM and BusyBox suites need Docker. On x86 Linux, ARM execution also requires QEMU user emulation with binfmt support. Run these commands from the repository root.

```sh
sh tools/check-files.sh
sh freetvboxd/tests/controllers.sh
python3 tools/test_migrate_network_saves.py
node --test tools/release.test.mjs installer/test/desktop-app-sums.test.js installer/test/release-links.test.js installer/test/fetch-drive.test.js web-app/tests/relay-routes.test.mjs
node --test tools/source-bundle.test.mjs installer/test/cli-preview.test.js installer/test/preview-payload.test.js installer-app/test/desktop-preview.test.mjs web-app/tests/assets.test.mjs web-app/tests/intro.test.mjs
(cd installer && node --test --test-concurrency=4 test/*.test.js)
(cd installer-app && npm test)
sh ui/patch-lvgl.sh
CC=clang NATIVE_JOBS=4 sh freetvboxd/tests/run.sh native
```

For the full web suite, make Clang available as `cc` with its matching sanitizer runtime. Browser tests need Playwright and its browsers. Set `PLAYWRIGHT_DIR` to the project containing the Playwright installation if it is outside this checkout. The ARM suite skips itself if the cross-compiler image is missing. Run the mount tests only in a disposable environment.

```sh
node --test web-app/tests/*.test.mjs
docker build -t freetvbox-re tools
sh freetvboxd/tests/run.sh arm
sh tools/shell-tests.sh
```

Report skips separately from passes. Check the logs for browser, platform, mount and vendor checks. The two tests in `installer/test/uninstall-cuts.test.js` need `cut-power` from `tools/box-shell`. Their coverage is limited to uninstall flows.

## Firmware and playback checks

The [build notes](building.md) describe the proprietary inputs. Keep them private. For firmware `1.0.2622`, run `sh freetvboxd/tests/vendor_player_2622.sh` with the local vendor library at `vendor-harvest/home/hybroad/lib/libzebra.so`. Repeat the native suite with that library present. The firmware test identifies the exact library and locates its playback symbol. A simulated length call verifies 64-bit handling without accessing the decoder's private fields.

Freetvbox already has a fallback that reopens a growing recording. MightyBox explicitly selects it for this firmware and retains the last valid position if the clock resets at the previous end. Reopening may cause a brief pause. The expected `freetvboxd --check-playback` result is `Playback mode REOPEN 1.0.2622 OK`. This checks the loaded library without starting video. Direct updates to decoder state still require a recognised signature and matching runtime layout. An unknown signature fails the diagnostic.

Build the ARM games runner and media helper before building the daemon from the same revision. Verify that the daemon build prints a full SHA-256 digest for both `GAMES_RUNNER_SHA256` and `MEDIA_HELPER_SHA256`. A missing digest leaves the corresponding helper unchecked.

## Before sharing source

- Start with a fresh upstream v1.0.17 base and only the reviewed source changes. Check the entire outgoing history and archive for private data, credentials, binaries and local catalogue content.
- Verify attribution, the source offer, licences and dependency provenance. Confirm branch protection, private reporting and read-only automation on the intended destination before announcing it.

## Before distributing a device build

- Rebuild from the exact source archive with matching helpers. Check all notices, dependency sources, installer identity and signing before offering a download.
- On disposable media, verify clean installation and removal on partitioned and whole-disk XFS. Exercise a dirty log, missing and symlinked PVR directories, interrupted operations, manual rollback, offline repair and return to stock. Test a restore and compare recording and save checksums. Back up recordings separately from the application.
- Record a programme from start to finish. While it is still recording, watch over HDMI past the previous end. Check that playback continues from the expected position and the final seconds play. Repeat with Pause and Resume at the boundary, then with Stop. Confirm playback stays stopped and replay the completed recording.
- After a full boot, verify the TV and web companion names, the default DLNA name `MightyBox` and model `MightyBox M616T`. Rename the box during a stream and check continuity. After reboot, verify the new name and unchanged device ID.
- Reconnect two physical [controllers](controllers.md) together, play a two-player game and confirm both players can navigate menus and Yellow swaps players. Save and reload progress in a game. Check audio, cheats, rewind, PiP and display recovery. Picture controls require verified M616T firmware `1.0.2622`.
- Test [network save migration](network-saves.md), unsuccessful and successful SMB login, mode changes, interrupted downloads, forget, reset, backup and restore with disposable credentials. Reboot the server and test before desktop sign-in. Verify HTTPS certificate renewal and game compatibility independently.
- Test [relay routes](relay.md) with the secondary service offline, duplicate routes, shared streams and scheduled recordings. Confirm no false capacity with an empty file. Check discovery and playback in the Plex client.
