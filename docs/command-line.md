---
title: Command line
description: Historical Freetvbox command reference and the limits of the MightyBox source preview.
---

# Command line

> **MightyBox RC3 is for [source review](preview.md) only.** The CLI in this checkout supports only help and version information. It refuses all device commands, including discovery, checks, installation, repair and removal. There is no supported MightyBox installer or verified recovery procedure. Do not use a separately installed Freetvbox command to bypass this guard.

The rest of this page describes the original Freetvbox command, which ran on a computer. Command names, options and links are retained for historical reference. Reviewing MightyBox requires no box address, pairing or saved login.

## Contents

- [Do you have it?](#do-you-have-it)
- [Run one job](#run-one-job)
- [Get the command](#get-the-command)
- [Find the IP address](#find-the-ip-address)
- [Commands](#commands)

## Do you have it?

| How you installed Freetvbox                  | `freetvbox` command                                      |
| -------------------------------------------- | -------------------------------------------------------- |
| With the installer window (Mac or Windows)   | Not installed by the desktop app                         |
| Via the command line (Mac, Linux or Windows) | On your computer already                                 |

The original installer stored the box login on the installation computer. Other computers needed to [pair with the box](/install#another-computer) first. Keep that login and the maintenance key private.

## Run one job

The upstream `doctor` command generated a diagnostic report from a box. Keep any existing reports private. For MightyBox, follow the [reporting instructions](troubleshooting.md#bug-reports).

## Get the command

The original bootstrap scripts downloaded upstream software. The preview ships without an installer signing key and omits the download commands here.

## Find the IP address

- Freetvbox showed the address under Settings › Network › IP address, next to Ethernet or Wi-Fi.
- [Service Mode](/service-mode) displayed it at the top right of the TV.
- The upstream `freetvbox find` command searched the local network.

## Commands

**Historical Freetvbox commands only.** The original syntax used `freetvbox` followed by a command from this table. `<address>` meant the box's IP address. Square brackets marked an optional address. Some commands permanently delete data.

| Command                             | What it does                                                                                                                                           |
| ----------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `find`                              | Lists the Fetch and Freetvbox boxes on your network                                                                                                    |
| `check <address>`                   | Checks a box                                                                                                                                           |
| `install [address]`                 | Installs, repairs or updates                                                                                                                           |
| `bring-in <address>`                | Brings in recordings or settings that are still on the hard drive                                                                                      |
| `import-fetch <address>`            | Imports Fetch recordings and settings. Add `--dry-run` to see the list first                                                                           |
| `delete-fetch-recordings <address>` | Deletes [old Fetch recordings](/recordings#old-fetch-recordings) to get the space back. Add `--dry-run` to see how much                                |
| `reset-pin <address>`               | Turns the Settings lock off when you [forget the PIN](/troubleshooting#forgot-your-pin)                                                                |
| `doctor <address>`                  | Prints a diagnostic report that may contain private device information                                                                                 |
| `uninstall [address]`               | [Uninstalls](/uninstall#uninstall-from-a-computer) Freetvbox                                                                                           |
| `forget-kept <address>`             | Deletes recordings that an uninstall [kept](/uninstall#delete-kept-recordings)                                                                         |
| `start-fetch [address]`             | Starts the Fetch software on a box with a [dead hard drive](/hard-drive#drive-already-dead) or [no memory setting](/troubleshooting#no-memory-setting) |
| `update`                            | Updates the command itself                                                                                                                             |

The inherited build notes describe the upstream [installer options](/building#installer-options) and [version selection](/building#set-version).
