# MightyBox RC5

MightyBox turns a Fetch Mighty M616T into a TV recorder and a two-player games console. It builds on [James Furey’s Freetvbox v1.0.17](https://github.com/furey/freetvbox/releases/tag/v1.0.17) with network game libraries, Xbox shortcuts, recording filenames and optional tuner sharing.

> [!IMPORTANT]
> **Source preview for code review. Keep your current installation in place.** RC5 has no supported installer, firmware download or online updates. The CLI accepts help and version requests only. The [desktop app](installer/README.md) runs in simulation mode. The [original Freetvbox instructions](README-upstream.md) can change a real box and do not install MightyBox.

[Review checklist](docs/preview.md) · [Build notes](docs/building.md) · [Security](SECURITY.md) · [Fork and recovery notes](docs/forks.md)

| Game library | Virtual gamepad | TV guide |
| --- | --- | --- |
| ![Games](docs/preview/games.png) | ![Remote](docs/preview/remote.png) | ![Guide](docs/preview/guide.png) |

*The web companion with sample data. The TV uses a separate interface.*

## What changed in RC5

### Network mode

Open **Settings → Network → Network mode** with the TV remote. If you use a network tuner or library, wait until recordings and playback have finished before changing connections.

| Mode | What happens |
| --- | --- |
| **Automatic** (default) | Prefers Ethernet and keeps configured Wi-Fi available as a fallback. |
| **Ethernet only** | Turns off the Wi-Fi radio and keeps the saved Wi-Fi details. |
| **Wi-Fi only** | Brings the Ethernet interface down. Set up Wi-Fi in Automatic first. |

Press **OK** on a single-interface mode to start a 45-second trial. Once the connection has an address, check that the services you need work and press **OK** again to save. **Back** cancels. If you leave the trial unconfirmed, the previous mode returns when the timer expires.

A saved choice survives restarts. If the selected connection later becomes unavailable, use the TV remote to choose **Automatic**. The setting takes effect when the network manager starts, so an interface may still come up briefly during boot.

### Other RC5 changes

- **Two controllers** — Both players can navigate menus. Yellow swaps players. A single connected pad takes Player 1. Mini golf supports two players, and disconnecting an active pad pauses the game.
- **Game performance** — Fill mode uses hardware scaling for eligible frames up to 640 × 576 and falls back to software scaling on failure. Games request a supported 50 or 60 Hz mode once the core reports its rate. Status follows the temporary mode and the previous mode returns on exit.
- **TV controls** — RC5 brings in upstream voice search, named game launching, box volume and mute feedback, picture-in-picture indicators and last-channel recovery after standby.

## Earlier RC4 changes

- **Freetvbox 1.0.16** adds guide retries for missed channels, separates regional channel scans and improves playback while recording. Games also gain Runner ropes and a colour fix when restoring a Mega Drive game.
- **Display and playback** keep automatic resolution separate from manual 2160p. The player stops direct updates when the stream layout is no longer valid.

## MightyBox features carried forward

- **Tuner recovery** — The optional [SAT>IP watchdog](tools/tuner-recovery/README.md) can rediscover a missing four-tuner server after it comes back online. It checks for active viewing and upcoming recordings before acting. It requires a separately supervised secondary TVHeadend and is disabled unless you start it.
- **Remote control** — Both the original Fetch OK code and the alternate infrared centre button select an item. Outgoing OK still uses the original code.
- **HDMI input** — Ordinary navigation and Select no longer request a switch to MightyBox. Use Menu or Guide on the Fetch remote or a supported Bluetooth remote to request the input. Power and wake handling are unchanged.
- **Startup** — The boot log now shows when the box waits for drivers or storage, mounts the disk and starts the TV software and supporting services. Disk retries distinguish a missing device from a failed mount.

See the [changelog](CHANGELOG.md) for diagnostic and test instructions.

## Preview details

- **On the TV and the web** — About identifies RC5 and the device reports `1.0.17-mighty`. The web API descriptions, documentation and source offer use the same preview label.
- **On the network** — The default DLNA name is `MightyBox` and the model is `MightyBox M616T`. A custom name takes precedence. Windows may also show MiniDLNA’s own manufacturer link and version.
- **For contributors** — The desktop simulator keeps its logs and test credentials separate from Freetvbox. The installer package is marked private and excludes local payloads. The licence generator refuses unrelated files and includes the Vue and Figtree notices.

## What we tested

On one M616T running factory firmware `1.0.2622`, we verified a rollback backup and upgraded a private RC4 installation to RC5. The daemon, games runner and web companion matched the staged binaries after reboot. The recorder, media helper and startup scripts stayed in place. Channel mappings, scheduled recordings, controller pairings and saves passed the post-boot comparison.

| Check | RC5 result |
| --- | --- |
| Native and ARM | 303 native test programs completed and the ARM suite passed. The optional Bluetooth scan and native second-disk mount were skipped. |
| Web companion | All 728 tests passed on the development build before the final source-preview label changes. |
| Retro games | Synthetic two-player and save compatibility tests passed on NES, SNES, Mega Drive, Master System and Atari 2600. |
| Display | Simulated 1080p rate switching and 50 cycles of 4K switching and restoration passed. |

The private build included locally imported cheats. The repository excludes those codes, credentials and device settings. Physical pad reconnection, real-game HDMI switching on RC5 and a fresh installation still need hardware verification.

See the [verification checklist](docs/preview.md) for the remaining hardware checks.

## Recording and playback

New recordings use the scheduled start date in the box’s local time. With the default TVHeadend filename pattern, a recording might appear as `Paramedics - S05E13 - 2027-01-01.ts`. MightyBox uses guide numbers first and can fill gaps from a subtitle such as `Episode 13 of Season 5` or `S05E13`.

If either number is still missing, the filename uses just the title and date, for example `RBT - 2027-01-01.ts`. A second recording with the same name gets a suffix such as `-1.ts`. Existing files and custom filename patterns stay unchanged.

To run the 14 filename regression checks from the repository root, use `node recorder/test-recording-names.cjs` with a C11 compiler available as `cc`, or `node recorder/test-recording-names.cjs zig cc` with Zig.

For growing recordings, RC5 can feed new data to the player. On firmware `1.0.2622`, a reopen fallback is available when feeding is unavailable. Reopening can cause a short pause. The device diagnostic confirmed the fallback, but continuous HDMI playback still needs a viewing test.

The ARM daemon handles large directory offsets and rejects symbolic links in the save directory. Startup leaves existing recovery files in place. Keep the boot files, daemon, media helper and games runner together as a matched set.

## MightyBox features

- [Two Bluetooth gamepads](docs/controllers.md) for compatible local multiplayer games. Both players control the menus. On supported Xbox controllers, tap the Xbox logo to pause, Menu for Start and View for Select. The pad that opens Options can navigate immediately.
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
