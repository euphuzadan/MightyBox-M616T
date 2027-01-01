# MightyBox changelog

## Unreleased · RC3 source preview updates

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
