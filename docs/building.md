---
title: Building and deploying
description: "Build and test the MightyBox RC4 source preview locally. The installer options describe upstream Freetvbox."
---

# Building and deploying

> **Source review only.** Start with the [MightyBox RC4 checks](preview.md). The toolchain and component list come from Freetvbox v1.0.16. Keep this checkout separate from live boxes and saved maintenance credentials.

The Fetch Mighty runs 32-bit ARM Linux (`armv7`, hard float, glibc `2.18`). Device builds use a Docker cross-compiler. You can also build and run the TV and web apps on a Mac without a box.

> [!IMPORTANT]<br>
> Device builds need proprietary libraries from your own box. Use private local copies of `/lib` and `/home/hybroad` in `vendor-harvest/lib` and `vendor-harvest/home/hybroad`. Git ignores `vendor-harvest/`. Keep it out of shared archives and remote builds.

## Prerequisites

- Docker, with the image that all box builds use: `docker build -t freetvbox-re tools`
- A `vendor-harvest/` folder from your own box
- Node.js `22.13` or later, for the installer and this site
- A Mac, for the preview of the TV app

## Build

Build the games and media programs before `freetvboxd`, because it stores their checksums.

| Command                                      | What you get                                                                  |
| -------------------------------------------- | ----------------------------------------------------------------------------- |
| `./freetvbox-games/build.sh`                 | The built-in games and the console emulators                                  |
| `./recorder/build.sh`                        | The recorder program: TVHeadend with crash fixes                              |
| `./freetvbox-media/build.sh`                 | The program that reads USB sticks, home servers and streams                   |
| `./freetvboxd/build.sh`                      | `freetvboxd`, the main program, with the TV app inside                        |
| `./web-app/build.sh`                         | `freetvbox-web`, the web app server                                           |
| `./boot-hook/build.sh`                       | `hook.so`, the start-up part                                                  |
| `./ui/host/build-host.sh`                    | A Mac build of the TV app that saves its screens as pictures in `build/host/` |
| `./web-app/build-host.sh`                    | A Mac build of the web app server, for local tests                            |

Finished parts are kept in `~/.cache/freetvbox` and shared between git worktrees, so only the first build is slow. Use an isolated home directory for clean builds.

### Your own releases

MightyBox RC4 disables signing, publication and stock software updates. Keep the `-mighty` version suffix. Review the [source checklist](preview.md) before testing and the [fork guide](forks.md) before planning an independent distribution.

## Test

| Command                                | What it tests                                         |
| -------------------------------------- | ----------------------------------------------------- |
| `freetvboxd/tests/run.sh`              | The main program and the rules of the games, on a Mac |
| `node --test web-app/tests/*.test.mjs` | The web app, the HTTP API and the MCP server          |
| `sh tools/shell-tests.sh`              | The shell scripts of the box, in Docker               |
| `./recorder/tests/run.sh`              | The crash that the recorder program fixes             |
| `sh freetvbox-media/tests/run.sh`      | Media files, damaged files, streams and home servers  |
| `cd installer && npm test`             | The installer                                         |
| `sh tools/check-files.sh`              | No video, and no large file outside its list          |
| `sh tools/health/preflight.sh`         | Local Mac builds, tests and checks for memory leaks   |

Both full and `--quick` preflight run in this checkout. RC4 ignores `FTB_REMOTE` and skips the legacy `ftb-remote` helper. Use a local Docker engine and builder. The builds can still download dependencies. Run the checks in an isolated account with no saved box logins.

If you add a file to `/tmp/sda1/freetvbox` on the box, say in `freetvboxd/reset_settings.c` whether [Reset settings](/reset-settings) clears it. A test fails until you do.

## Find your way around

| Folder                         | What's in it                                                                  |
| ------------------------------ | ----------------------------------------------------------------------------- |
| `freetvboxd/`                  | The main program: tuners, player, remotes, Wi-Fi, HDMI-CEC, settings, updates |
| `ui/`                          | The TV app, and its Mac preview in `ui/host/`                                 |
| `web-app/`                     | The web app, the HTTP API and the MCP server                                  |
| `freetvbox-games/`             | The games and the emulators                                                   |
| `recorder/`                    | The build of the recorder program and its patches                             |
| `freetvbox-media/`             | The program for your own media and streams                                    |
| `voice/`                       | Speech to text                                                                |
| `tailnet/`                     | Away from home, in Go                                                         |
| `boot-hook/`                   | The scripts that start and update Freetvbox                                   |
| `alpine/`                      | The Alpine Linux system that TVHeadend runs in                                |
| `installer/`, `installer-app/` | The installer for the command line, and the desktop app around it             |
| `docs/`                        | This site, and the OpenAPI files in `docs/api/`                               |

## Docs site

```sh
cd docs
npm ci
npm run dev -- --host 127.0.0.1
```

The local site runs at `/MightyBox/`. Missing reference screenshots and videos have text descriptions. To include the original Freetvbox media, optionally run `bash ../scripts/fetch-docs-media.sh` from `docs/` before starting the server. It downloads files from the `docs-media` release of `furey/freetvbox` by default. The preview disables media uploads.

## Installer

These options document the upstream installer. The MightyBox RC4 desktop app runs in simulator mode only. The [preview command line](command-line.md) accepts only help and version requests. A separately installed Freetvbox command can reuse saved credentials and modify an existing box. Keep it out of the review environment.

The installer keeps the details and logins of your box on the computer, in `~/.config/freetvbox`, or in the folder that `FREETVBOX_HOME` names.

### Installer options

| Option                   | What it does                                                                                               |
| ------------------------ | ---------------------------------------------------------------------------------------------------------- |
| `--yes`                  | Skips the question before the install                                                                      |
| `--details`              | Shows every technical step of the install                                                                  |
| `--strict`               | Installs on a tested factory version only                                                                  |
| `--backup <file>`        | Takes the settings from a [backup file](/backup), and from nowhere else                                    |
| `--region <code>`        | The channel plan: `au` (7 MHz) or `eu` (7 and 8 MHz). The default comes from the time zone of the computer |
| `--timezone <zone>`      | The time zone of the box. The default is the one from Fetch, or else the one of the computer               |
| `--ignore-phoenix-stick` | Goes on when a USB stick is [taken for a PhoenixDVR stick](/from-phoenix#installer-messages) by mistake    |
| `--skip-internet-check`  | Goes on when only this computer can't reach the download servers, for example because of a firewall        |
| `--without-tv`           | Goes on without TV channels when there's [no TV signal](/install#no-aerial). Otherwise the installer asks  |
| `--skip-recording-test`  | Skips the test recording                                                                                   |
| `--skip-reboot-test`     | Skips the last restart                                                                                     |
| `--skip-import`          | Skips the Fetch import                                                                                     |
| `--update-source <url>`  | The release server for the game art and the speech kit                                                     |

`import-fetch` has `--dry-run`, `--redact` (hides the titles in the list), `--include-deleted` (adds recordings deleted in Fetch) and `--fix-imported` (repairs the links of recordings from an older installer).

`delete-fetch-recordings` has `--dry-run`. It asks you to type `delete`, so `--yes` alone deletes nothing.

`freetvbox status <address>` prints the tuners and the state of TVHeadend. `freetvbox --version` prints the version of the command. `freetvbox --help` lists the commands and options.

### Uninstall options

| Option                | What it does                                                                                                                                                   |
| --------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `--dry-run`           | Lists every file move, every deleted folder and the start-up setting                                                                                           |
| `--keep-recordings`   | Answers "Keep them". The files go to `/tmp/sda1/freetvbox-kept` on the box                                                                                     |
| `--delete-recordings` | Answers "Delete them"                                                                                                                                          |
| `--service-mode`      | Answers "Keep them", and restarts in Service Mode, ready to reinstall. `freetvbox restore` does the same                                                       |
| `--finish`            | Finishes an uninstall that stopped, without asking. You don't need it: a second run offers to finish. Either way, it can't change "Delete them" to "Keep them" |
| `--cancel`            | Cancels a request that has not started. A request also expires after 10 minutes without a restart                                                              |

On an upstream installation, `freetvbox uninstall --dry-run` previews changes.

`--dry-run` shows what "Delete them" would do. Add `--keep-recordings` to see the other one.

In a script, or anywhere without a terminal, add the box address, `--yes` and either `--keep-recordings` or `--delete-recordings`.

`forget-kept <address> <set>` deletes one kept set by its number from the list.

### Set version

The upstream version selector cannot install this source preview.

On macOS and Linux the program goes to `~/.local/share/freetvbox`, with a launcher in `~/.local/bin`. On Windows both go to `%LOCALAPPDATA%\freetvbox`, and the script adds that folder to the user PATH. Linux needs glibc 2.25 or later. A Windows PC with an ARM processor needs Windows 11.

## Deploying to a box

RC4 has no supported deployment procedure. The legacy deployment script and Telnet helper have been removed. Any future device tests need a clean build and a verified rollback path. See [the device checklist](preview.md#before-distributing-a-device-build).

> [!IMPORTANT]<br>
> Never run `poweroff` or `halt` on the box. It then ignores the remote and the network until somebody switches it off and on at the wall.

Before any planned restart, check for active recordings and allow TVHeadend to save its guide. An unclean shutdown can lead to duplicate recordings.
