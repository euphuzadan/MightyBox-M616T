---
title: Building and deploying
description: "Build, test, and deploy Freetvbox from source: the main program, the TV app preview, the web app and the installer."
---

# Building and deploying

The box is a 32-bit ARM Linux machine (`armv7`, hard float, glibc `2.18`), so everything for it is cross-compiled in Docker. You can work on most of the TV app and the web app without a box: both also build and run on a Mac.

> [!IMPORTANT]<br>
> The programs for the box link against libraries that are already on it, and those aren't in the repository because they aren't mine to give away. Copy the folders `/lib` and `/home/hybroad` from your own box to `vendor-harvest/lib` and `vendor-harvest/home/hybroad` first. Git ignores `vendor-harvest/`.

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
| `./tools/build-box.sh`                       | All programs for the box in one go, to check that each one links              |
| `cd installer && ./scripts/build-payload.sh` | The files that the installer copies to a box                                  |
| `./ui/host/build-host.sh`                    | A Mac build of the TV app that saves its screens as pictures in `build/host/` |
| `./web-app/build-host.sh`                    | A Mac build of the web app server, for local tests                            |

Finished parts are kept in `~/.cache/freetvbox` and shared between git worktrees, so only the first build is slow. Delete the folder to start fresh.

An installer that you build has no automatic updates. The box keeps your version, and Settings › System › Updates says that it has none. Only an installer with a signed release inside, or one built with the signing key, turns them on.

### Your own releases

To send updates to boxes with your [fork](/forks#make-your-own):

1. Set `FREETVBOX_SIGNING_KEY` to a file outside the repository, then run `node tools/release.mjs keygen`. It makes your private key and replaces `boot-hook/update-key.pub`.
2. Put the address of your release page in `DEFAULT_SOURCE` in `freetvboxd/updates.c` and in `DEFAULT_UPDATE_SOURCE` in `installer/src/kit-source.js`.
3. Change the address in `install.sh` and `install.ps1`, and [make a key for the installer](https://github.com/furey/freetvbox/blob/main/installer/README.md) too.
4. Set the version with `node tools/set-version.mjs`. Releases need three plain numbers, such as `1.2.0`, because the updater refuses anything else.
5. Build and sign with `tools/release.sh`.

The game pictures and the voice search files come from the same release page, so sign and publish those with your key as well.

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
| `sh tools/health/preflight.sh`         | All of the main ones, plus checks for memory leaks    |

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
npm install
bash ../scripts/fetch-docs-media.sh
npm run dev
```

The screenshots aren't in git, so the third line downloads them. Only pages in the sidebar of `docs/.vitepress/config.mjs` are published.

## Installer

These are extra options for the commands in the [Install](/install) guide. To build the installer yourself, see the [installer README](https://github.com/furey/freetvbox/blob/main/installer/README.md).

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
| `--without-tv`           | Installs without TV channels, for a box with [no aerial](/install#no-aerial). Otherwise the installer asks |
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

To use an option without the `freetvbox` command on macOS or Linux, add it like this:

```sh
curl -fsSL https://github.com/furey/freetvbox/releases/latest/download/uninstall.sh | sh -s -- --dry-run
```

On Windows, [get the `freetvbox` command](/command-line#get-the-command) first, then run `freetvbox uninstall --dry-run`.

`--dry-run` shows what "Delete them" would do. Add `--keep-recordings` to see the other one.

In a script, or anywhere without a terminal, add the box address, `--yes` and either `--keep-recordings` or `--delete-recordings`.

`forget-kept <address> <set>` deletes one kept set by its number from the list.

### Set version

The install script installs the latest release, unless `FREETVBOX_VERSION` is set:

```sh
curl -fsSL https://github.com/furey/freetvbox/releases/latest/download/install.sh | FREETVBOX_VERSION=1.0.0 sh
```

```powershell
$env:FREETVBOX_VERSION = '1.0.0'; irm https://github.com/furey/freetvbox/releases/latest/download/install.ps1 | iex
```

On macOS and Linux the program goes to `~/.local/share/freetvbox`, with a launcher in `~/.local/bin`. On Windows both go to `%LOCALAPPDATA%\freetvbox`, and the script adds that folder to the user PATH. Linux needs glibc 2.25 or later. A Windows PC with an ARM processor needs Windows 11.

## Deploying to a box

For a full install or upgrade from your checkout, run `node installer/bin/freetvbox.js install <box-ip>`. To replace only the main program, set the two addresses at the top of `freetvboxd/deploy.py` and run it. `tools/screen-walk.sh -o <dir> <key>...` presses remote keys on the box and saves a screenshot after each one.

> [!IMPORTANT]<br>
> Never run `poweroff` or `halt` on the box. It then ignores the remote and the network until somebody switches it off and on at the wall.

Before you restart a box, check that nothing is recording, and stop TVHeadend first so it can save the guide. After an unclean stop, the box can record episodes that it already has. From an SSH session, this does it in the right order:

```sh
host-shell -c "killall -TERM tvheadend; sleep 10; sync; setsid sh -c 'sleep 2; reboot' > /dev/null 2>&1 &"
```
