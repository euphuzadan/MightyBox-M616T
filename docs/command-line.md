---
title: Command line
description: Get the freetvbox command on your computer, and use it to install, check, repair or report on a box.
---

# Command line

`freetvbox` is a command that you run on your computer, not on the box. It can install Freetvbox, check a box, reset a forgotten PIN and print a report for a bug.

You don't need it if the installer window does what you want.

## Contents

- [Do you have it?](#do-you-have-it)
- [Run one job](#run-one-job)
- [Get the command](#get-the-command)
- [Find the IP address](#find-the-ip-address)
- [Commands](#commands)

## Do you have it?

| How you installed Freetvbox                  | `freetvbox` command                                      |
| -------------------------------------------- | -------------------------------------------------------- |
| With the installer window (Mac or Windows)   | Not on your computer yet. Use either way below to get it |
| Via the command line (Mac, Linux or Windows) | On your computer already                                 |

Use the computer you installed from, because it has the saved login for your box. Any other computer has to [pair with the box](/install#another-computer) first.

## Run one job

This works whether you have the command or not. It downloads the command, then runs the one job that you name at the end.

These examples run `doctor`, which prints a report for a bug. The installer window can [copy the same report](/troubleshooting#bug-reports). Change `192.168.1.50` to the [IP address of your box](#find-the-ip-address) before you press Enter.

On a Mac or Linux, open Terminal and paste this:

```sh
curl -fsSL https://github.com/furey/freetvbox/releases/latest/download/install.sh | sh -s -- doctor 192.168.1.50
```

On Windows, open PowerShell and paste this:

```powershell
& ([scriptblock]::Create((irm https://github.com/furey/freetvbox/releases/latest/download/install.ps1))) doctor 192.168.1.50
```

For a different job, change `doctor` to another one from [Commands](#commands).

> [!IMPORTANT]<br>
> If you leave out the job, it starts an install. It asks you before it changes anything on the box, so you can press Ctrl+C at the first question to stop.

## Get the command

Both lines above leave the `freetvbox` command on your computer. After that, open a new Terminal or PowerShell window and use the short form:

```sh
freetvbox doctor 192.168.1.50
```

The report on the screen is short enough to paste into GitHub, so long logs lose their middle. On a Mac or Linux, you can save the whole report to a file instead:

```sh
freetvbox doctor 192.168.1.50 > report.json
```

To update the command itself, run `freetvbox update`. That doesn't update your box.

## Find the IP address

- If the TV shows Freetvbox, open Settings › Network › IP address. The address is next to Ethernet or Wi-Fi, whichever the box uses.
- If the box is in [Service Mode](/service-mode), the address is at the top right of the TV.
- If you can't see either, run `freetvbox find`. It lists the boxes on your network.

## Commands

Type `freetvbox`, a space, then one of these. Change `<address>` to the IP address of your box. If the address is in square brackets, you can leave it out, and the command looks for the box or asks you for the address.

| Command                             | What it does                                                                                                                                           |
| ----------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `find`                              | Lists the Fetch and Freetvbox boxes on your network                                                                                                    |
| `check <address>`                   | Checks a box                                                                                                                                           |
| `install [address]`                 | Installs, repairs or updates                                                                                                                           |
| `bring-in <address>`                | Brings in recordings or settings that are still on the hard drive                                                                                      |
| `import-fetch <address>`            | Imports Fetch recordings and settings. Add `--dry-run` to see the list first                                                                           |
| `delete-fetch-recordings <address>` | Deletes [old Fetch recordings](/recordings#old-fetch-recordings) to get the space back. Add `--dry-run` to see how much                                |
| `reset-pin <address>`               | Turns the Settings lock off when you [forget the PIN](/troubleshooting#forgot-your-pin)                                                                |
| `doctor <address>`                  | Prints details for a bug report, with no passwords                                                                                                     |
| `uninstall [address]`               | [Uninstalls](/uninstall#uninstall-from-a-computer) Freetvbox                                                                                           |
| `forget-kept <address>`             | Deletes recordings that an uninstall [kept](/uninstall#delete-kept-recordings)                                                                         |
| `start-fetch [address]`             | Starts the Fetch software on a box with a [dead hard drive](/hard-drive#drive-already-dead) or [no memory setting](/troubleshooting#no-memory-setting) |
| `update`                            | Updates the command itself                                                                                                                             |

There are [options for these](/building#installer-options), and a way to [install a particular version](/building#set-version).
