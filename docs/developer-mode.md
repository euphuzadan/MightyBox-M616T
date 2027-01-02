---
title: SSH access
description: How developer and maintenance keys control SSH access on an existing box.
---

# SSH access

> **MightyBox RC5 is a [source preview](preview.md).** Reviewing it requires no SSH connection or saved keys. The commands below describe an existing development installation and can change the device.

The TV's **SSH access** setting controls developer keys. These are off by default. The SSH server still runs and accepts existing installer maintenance keys. Either type of authorised key gives `root` access.

> [!WARNING]<br>
> `root` can do anything on the box, and a wrong command can stop it from starting. Only add keys of people and programs you trust.

## Set it up

You sign in with an SSH key, not a password. If you don't have one yet, make it on your computer with `ssh-keygen -t ed25519`.

1. On the TV, go to Settings › System › Developer › SSH access and choose On. You can only do this at the TV.
2. Open the [web app](/using-web-app) and go to Settings › System › Developer › SSH access.
3. Paste your public key, the line in the `.pub` file, and tap "Add key".
4. Sign in from your computer:

   ```sh
   ssh root@<box-address>
   ```

![The Developer page of the web app on a phone, with SSH access, MCP server and HTTP API.](/screens/web-settings-developer.png)

The box takes `ssh-ed25519`, `ssh-rsa` (2048 bits or more) and `ecdsa-sha2-nistp256`, `384` or `521` keys. Paste the key on its own, with no options such as `command=` in front.

## Find your way around

SSH puts you inside a small Alpine Linux system, next to the box's own system:

- The box's own files are under `/host`, and Freetvbox is in `/host/tmp/sda1/freetvbox/`. The logs are there too, such as `freetvboxd.log`.
- To run a command on the box's own system, use `host-shell -c '<command>'`.

> [!IMPORTANT]<br>
> Never run `poweroff` or `halt`. The box then ignores the remote and the network, and you have to switch it off and on at the wall. To restart it, use Settings › System › Restart and reset, so that your guide and schedule are saved first.

## Remove a key

Remove one key on the same page of the web app, or choose "Remove all developer keys" on the TV. The installation computer's maintenance key remains active. Turning developer access off also leaves existing sessions open.

## Reset the PIN

The original [forgotten PIN procedure](/troubleshooting#forgot-your-pin) used the local daemon route below. It disables the Settings lock and parental controls. The MightyBox preview CLI refuses PIN resets. Do not run the command to test the preview.

```sh
curl -X POST http://127.0.0.1:9990/settings-lock/off
```

## Switch files

A few things have no setting on the TV, but you can change them with a file. For example, this turns off pause and rewind for live TV:

```sh
touch /host/tmp/sda1/freetvbox/timeshift.disabled
```

Then restart from Settings › System › Restart and reset. To go back, delete the file and restart again.

| File                          | What it does                                                                                                                                            |
| ----------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `timeshift.disabled`          | No pause and rewind for live TV, so nothing is written to the hard drive while you watch                                                                |
| `audio-tracks.disabled`       | Always plays the first audio track of a channel                                                                                                         |
| `bluetooth.disabled`          | Leaves Bluetooth off                                                                                                                                    |
| `recording-pictures.disabled` | Makes no small pictures for fast-forward and rewind. Needs no restart                                                                                   |
| `watchdog.disabled`           | Doesn't restart programs that stop. Only for debugging                                                                                                  |
| `tvheadend-debug.enabled`     | Writes a debug log for TVHeadend, the recorder                                                                                                          |
| `tv-off.txt`                  | How the box turns the TV off: `broadcast` (the default), `direct`, `direct-after-mute`, `inactive-then-direct`, `active-then-direct` or `power-off-key` |
| `cec-device.txt`              | What the box says it is to the TV: `playback` (the default), `recorder` or `tuner`                                                                      |

The last two hold one word each. They're worth a try if [HDMI-CEC is on](/tv-power) and your TV still won't turn off, or its remote doesn't work the box.

## Your own changes

Keep changes in [your own fork](/forks#make-your-own) and [build locally](/building). MightyBox RC5 blocks [stock software updates](/updates#update-it-yourself) even if an earlier installation saved the automatic update preference. A local rollback can still replace files and reboot the device.

The original Freetvbox installer replaced its programs and startup scripts during an update. It kept user scripts, extra Alpine packages, recordings and settings. Freetvbox `1.0.15` also recognised custom version suffixes such as `1.0.15-custom` and skipped automatic installation for those versions.

> [!WARNING]<br>
> Don't change the files in `/host/root/freetvbox/` or lock files with `chattr`. Either can stop updates.

The original [Repair, Update or Install](/install#reinstall) procedure applies only to Freetvbox. MightyBox recovery remains unverified. Keep independent backups outside the checkout.
