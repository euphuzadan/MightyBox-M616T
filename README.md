# MightyBox RC4

MightyBox turns a Fetch Mighty M616T into a TV recorder and a two-player games console. It adds Bluetooth gamepad support for a second player, network game libraries and optional tuner sharing to [James Furey’s Freetvbox v1.0.16](https://github.com/furey/freetvbox/releases/tag/v1.0.16).

> [!IMPORTANT]
> **Source preview for code review. Keep your current installation in place.** RC4 has no supported installer, firmware download or online updates. The CLI accepts help and version requests only. The [desktop app](installer/README.md) runs in simulation mode. The [original Freetvbox instructions](README-upstream.md) can change a real box and do not install MightyBox.

[Review checklist](docs/preview.md) · [Build notes](docs/building.md) · [Security](SECURITY.md) · [Fork and recovery notes](docs/forks.md)

| Game library | Virtual gamepad | TV guide |
| --- | --- | --- |
| ![Games](docs/preview/games.png) | ![Remote](docs/preview/remote.png) | ![Guide](docs/preview/guide.png) |

*The web companion with sample data. The TV uses a separate interface.*

## What changed in RC4

- **Freetvbox 1.0.16** adds guide retries for missed channels, separates regional channel scans and improves playback while recording. Games also gain Runner ropes and a colour fix when restoring a Mega Drive game.
- **Display and playback** keep automatic resolution separate from manual 2160p. The player stops direct updates when the stream layout is no longer valid.

## MightyBox features carried forward

- **Tuner recovery** — The optional [SAT>IP watchdog](tools/tuner-recovery/README.md) can rediscover a missing four-tuner server after it comes back online. It checks for active viewing and upcoming recordings before acting. It requires a separately supervised secondary TVHeadend and is disabled unless you start it.
- **Remote control** — Both the original Fetch OK code and the alternate infrared centre button select an item. Outgoing OK still uses the original code.
- **HDMI input** — Ordinary navigation and Select no longer request a switch to MightyBox. Use Menu or Guide on the Fetch remote or a supported Bluetooth remote to request the input. Power and wake handling are unchanged.
- **Startup** — The boot log now shows when the box waits for drivers or storage, mounts the disk and starts the TV software and supporting services. Disk retries distinguish a missing device from a failed mount.

See the [changelog](CHANGELOG.md) for diagnostic and test instructions.

## Preview details

- **On the TV and the web** — About identifies RC4 and the device reports `1.0.16-mighty`. The web API descriptions, documentation and source offer use the same preview label.
- **On the network** — The default DLNA name is `MightyBox` and the model is `MightyBox M616T`. A custom name takes precedence. Windows may also show MiniDLNA’s own manufacturer link and version.
- **For contributors** — The desktop simulator keeps its logs and test credentials separate from Freetvbox. The installer package is marked private and excludes local payloads. The licence generator refuses unrelated files and includes the Vue and Figtree notices.

## What we tested

On 2 January 2027 we upgraded one M616T running factory firmware `1.0.2622` with a private RC4 build. The upgrade replaced the daemon, web companion, games runner and recorder. The startup scripts, media helper and factory firmware stayed in place. This repository excludes device settings, credentials and the private cheat catalogue.

| Check | Result |
| --- | --- |
| Backup and reboot | The rollback archive passed checksum verification. After reboot, all four installed files matched the staged binaries. |
| Live TV | Short streams from ABC, Seven, Nine, SBS and Ten returned HTTP 200 with no MPEG transport packet sync errors. |
| Recordings and recovery | Channel mappings and scheduled recording times were unchanged. The optional tuner watchdog resumed monitoring. |
| Games | Pairing data and saves retained their checksums. Audio and simulated two-player input checks passed. |

A fresh installation from this checkout, watching a recording grow over HDMI, reconnecting two physical controllers and loading a save in a game still need hardware tests. The [verification notes](docs/preview.md) separate the automated checks, skipped tests and remaining work.

## Recording and playback

New recordings use the scheduled start date in the box’s local time. With the default TVHeadend filename pattern, a recording might appear as `Paramedics - S05E13 - 2027-01-01.ts`. MightyBox uses guide numbers first and can fill gaps from a subtitle such as `Episode 13 of Season 5` or `S05E13`.

If either number is still missing, the filename uses just the title and date, for example `RBT - 2027-01-01.ts`. A second recording with the same name gets a suffix such as `-1.ts`. Existing files and custom filename patterns stay unchanged.

To run the 14 filename regression checks from the repository root, use `node recorder/test-recording-names.cjs` with a C11 compiler available as `cc`, or `node recorder/test-recording-names.cjs zig cc` with Zig.

For growing recordings, RC4 can feed new data to the player. On firmware `1.0.2622`, a reopen fallback is available when feeding is unavailable. Reopening can cause a short pause. The device diagnostic confirmed the fallback, but continuous HDMI playback still needs a viewing test.

The ARM daemon handles large directory offsets and rejects symbolic links in the save directory. Startup leaves existing recovery files in place. Keep the boot files, daemon, media helper and games runner together as a matched set.

## MightyBox features

- [Two Bluetooth gamepads](docs/controllers.md) for compatible local multiplayer games. Player 1 controls the menus. On Xbox controllers, Menu maps to Start and View to Select.
- Player 1 shortcuts for compatible user-added games with the Xbox BLE controller (`045e:0b13`) include options (R3 + Menu), rewind (L3), and two save/load pairs (R3 + A/B and R3 + X/Y).
- Game speed, sound adjustments and manual cheat entry. Double speed mutes game audio. The catalogue starts empty. Developers can [import their own authorised data locally](scripts/import-catalog.py).
- Experimental picture controls on M616T firmware `1.0.2622`, timed 4K trials, picture-in-picture changes and additional checks for whole-disk XFS.
- Up to 16 shared stream slots with a second TVHeadend instance. Actual capacity depends on the available tuners and services.

## Optional local configuration

These settings describe an existing development installation. Keep credentials, network configuration, saved games and backups outside the checkout.

Open **Games → Network → Connection settings**. Choose **SMB 2/3** for a Windows or NAS share, or **HTTPS** for an existing compatible library service. Use **Test and save** to refresh the catalogue. The box saves the settings only after a successful listing. Back up `games/network-saves` before switching builds. [Network save migration](docs/network-saves.md) explains how to keep your existing progress.

- **SMB 2/3** requires the [optional Alpine helper](alpine/mighty-smb.md). Enter a private IPv4 address, username, password, share name and optional subfolder. Use a dedicated read-only account on a trusted LAN. SMB encryption is optional. The login is stored locally in a root-only file without encryption. **Forget login** removes it. Switching to HTTPS retains it.
- **HTTPS** remains the default. In Alpine, place the private server IPv4 address in `/var/lib/mighty-games/host` and its trusted public certificate in `/var/lib/mighty-games/server.pem`. The certificate must cover the configured IP. Port 8792 and the existing catalogue protocol are unchanged.

Tuner sharing defaults to the original local behaviour. [Relay configuration](docs/relay.md) explains how to connect another TVHeadend instance. Existing installations must explicitly opt into 16 slots with `slots=16`, at least one secondary route and a sharing setting of 2–4.

## Feedback and attribution

Please bring MightyBox questions to this repository and include the Git commit. Several builds share the same device version. Follow [SECURITY.md](SECURITY.md) for sensitive reports. Keep backups, raw logs, tokens and private network details out of public posts.

MightyBox is an independent adaptation by @euphuzadan, modified 31 December 2026. James Furey maintains [Freetvbox](https://github.com/furey/freetvbox). See [GPLv3 and the additional permission in LICENSE](LICENSE) and the [third-party notices](THIRD-PARTY-NOTICES.md).
