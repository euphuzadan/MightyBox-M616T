# MightyBox changelog

## 1.0.17-mighty RC5 · Network modes

- Add Automatic, Ethernet only and Wi-Fi only under Settings → Network. Existing installations default to Automatic and retain their saved Wi-Fi details.
- Require a second OK after the selected interface gets an address. Back or a 45-second timeout cancels an unconfirmed switch.
- Add a simulated [network mode regression test](freetvboxd/tests/network_mode_test.sh) covering missing leases, timeout, cancellation, saved choices, invalid settings, late Wi-Fi detection and DHCP process checks.
- Verified Automatic after reboot on an M616T. Tests simulated interface shutdown and recovery. Live switching between the two exclusive modes still needs a TV remote test.

## 1.0.17-mighty RC5 · Controller and audio update

- Map decoded Home presses to the pause menu on both pads. Preserve Start and Select. Give the Player 1 R3 + Menu shortcut immediate navigation even with reversed controller assignments.
- Start game audio at a 30 ms buffer target. After starvation, increase the target by 10 ms up to 50 ms until the next attachment. This can increase audio latency.
- Limit catch-up after large frame overruns. Report deadline counters at game exit and buffer statistics at audio detach. These counters measure software timing only.

## 1.0.17-mighty RC5 · Source preview

- Merge Freetvbox v1.0.17 with MightyBox controller shortcuts, rewind, saves, network libraries, tuner recovery and firmware-specific playback handling.
- Allow both gamepads to navigate menus, swap players with Yellow and keep the RC4 second pairing filename. Reserve Xbox quick actions for Player 1.
- Add two-player Mini golf, voice search updates, volume feedback, clearer picture-in-picture focus and last-channel recovery.
- Use the hardware scaler for supported Fill frames. Select 50 or 60 Hz from the game rate and publish the active rate on switch and restore.
- Update the shared game layout and its compatibility marker. Keep the daemon and games runner together.
- Include display, controller, volume, startup, standby and two-player regression tests. See [verification notes](docs/preview.md) for results and limitations.

## 1.0.16-mighty RC4 · Source preview

- Integrate Freetvbox v1.0.16, including recorder guide retries, playback of growing recordings, game colour restoration and web settings changes.
- Retain MightyBox recording names, tuner recovery, dual-controller support, network libraries, HDMI recovery and the optional local catalogue.
- Distinguish automatic display selection from manual 2160p and revoke direct recording updates if the stream layout becomes invalid.
- Keep device configuration and local catalogue data outside the source preview.
- Include regression checks for display selection, recording growth, relay routing and two-player Bluetooth linking. Isolate the artwork cleanup test from the host’s update state.
- Verify the upgrade on one M616T with five network stream samples. See [test results and limitations](docs/preview.md).

## RC3 source preview updates

### Optional SAT>IP tuner recovery

- Check for an empty secondary adapter list every 60 seconds. Request rediscovery after two eligible checks. After four, recheck service availability, recording safety and process identity before asking the supervisor to restart only its secondary child.
- Defer recovery during playback, subscriptions, scans, updates and the 30 minutes before a padded recording start. Limit restarts to two per watchdog run, at least 30 minutes apart.
- Add [build instructions and regression tests](tools/tuner-recovery/README.md) covering outages, successful rediscovery, restart limits and incomplete recording data. The supervisor and site configuration are supplied separately.

### Remote and HDMI

- Accept alternate infrared Select (0xc500) while retaining Fetch OK (0x1004) for outgoing commands.
- Limit remote-triggered HDMI input requests to Fetch and Bluetooth Menu or Guide. Keys forwarded by the TV do not request the input through this path. Power and wake use separate logic.
- Add regression checks in freetvboxd/tests/remote_test.c for input selection, navigation and both OK codes.

### Startup diagnostics

- Record progress before driver detection, disk detection, mounting, daemon startup and supporting service startup. Report elapsed retry time and distinguish device detection failures from mount failures. Retry limits are unchanged.
- From an existing host shell with access to the logs, run `sh tools/startup-status.sh` from the source tree. This read-only helper shows recent startup events from the previous and current boots, disk and mount presence, and daemon status. It does not establish remote access. Review output before sharing.
- Run `sh tools/test-late-disk.sh boot-hook/boot.sh` from the repository root on Linux. The test simulates timeout and delayed recovery without touching a disk.

### Recordings

- Default recording names now include the local broadcast date and season and episode numbers when available.

## RC3

See the [RC3 overview](README.md#what-changed-in-rc3) for the original preview changes and limitations.
