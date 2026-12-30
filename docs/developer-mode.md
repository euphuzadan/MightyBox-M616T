---
title: SSH access
description: Open a terminal on the box with your own SSH key.
---

# SSH access

With SSH access on, you can open a terminal on the box as `root`, read the logs and change things that have no setting. It's off until you turn it on.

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

Remove one key on the same page of the web app, or choose "Remove all developer keys" on the TV. The key of the computer that installed Freetvbox keeps working, because repairs and updates from that computer need it.

Turning SSH access off doesn't cut off somebody who's already signed in. Restart the box to do that.

## Reset the PIN

If you've [forgotten the PIN](/troubleshooting#forgot-your-pin) and SSH access was already on, sign in and run this. It turns off the Settings lock and parental controls:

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

It's your box, so you're welcome to change the code on it. Every update replaces the Freetvbox programs and start scripts, so your changes to those are lost. Your own scripts, extra Alpine packages, recordings and settings stay.

To keep your changes, turn off Automatic in [Settings › System › Updates](/updates#update-it-yourself). An update you install yourself still replaces them, so keep a copy, for example in [your own fork](/forks#make-your-own) on GitHub. If you [build your own version](/building), leave Automatic off and add a word to its version, such as `1.0.15-custom`. From Freetvbox `1.0.15`, a box with a version like that never installs a release by itself.

> [!WARNING]<br>
> Don't change the files in `/host/root/freetvbox/` or lock files with `chattr`. Either can stop updates.

To go back to normal, unlock any files you locked, then choose [Repair, Update or Install](/install#reinstall) in the installer. It puts the Freetvbox files back and keeps your recordings and settings. Then turn Automatic on again.
