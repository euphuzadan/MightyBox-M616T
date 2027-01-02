---
title: Troubleshooting
description: What to do when there's no picture, a channel is missing, the remote does nothing or a recording goes wrong.
---

# Troubleshooting

If you're not sure what's wrong, open Settings › System › Status. It checks the signal, the hard drive, the network and more, and a row with a problem shows a warning. Press OK on the row for the details.

![The Signal details in Status, with the strength and errors of each channel group.](/screens/status.png)

## "Starting up" stays on the screen

Freetvbox normally starts in under a minute. If "Starting up" is still there after 15 minutes, check the hard drive first. If the TV shows "The hard drive isn't working" instead, go to [Failed hard drive](/hard-drive).

1. Switch the box off at the wall, wait a minute and switch it on again. Give it another 15 minutes.
2. If the menu appears, [download the recordings](/using-web-app#downloads) you want to keep and [save a backup](/backup) straight away. The drive may be failing.
3. If it doesn't, follow [Drive already dead](/hard-drive#drive-already-dead) as far as the check. If the check says that the hard drive is "not in use", Freetvbox didn't start from it, and a failing drive is the most likely cause.
4. If you're stuck, post what the check says in [Discussions](https://github.com/furey/freetvbox/discussions).

## No picture

1. Check that the TV is on the right HDMI input for the box.
2. Press Back on the box's remote, in case the box is in standby. Any button except Volume and Mute wakes it, but Power also turns it off again.
3. Check that the HDMI cable is pushed in at both ends.
4. Switch the box off at the wall, wait a few seconds and switch it on again. This cuts off anything it's recording.

If the screen is still black, try the [web app](/using-web-app) on your phone. If that opens, the box is running, so look at the cable, the input or the TV.

## Channels are missing or break up

Start with the aerial cable. It goes in the RF IN socket on the back of the box, and it's easy to knock loose.

Then open Settings › System › Status and choose Signal. Channels that come from the same broadcaster share a row:

- If every row is weak, it's probably the cable, the wall socket or the aerial.
- If one row is weak and the others are fine, it's usually the aerial, or a fault at the transmitter. Give it a day before you call anybody.
- If a row says Unsteady, the signal is strong enough but the picture still breaks up now and then. [Scan again](/channels#channels-that-break-up), because the scan can switch those channels to a stronger transmitter.

If a channel isn't in the list at all, scan again in Settings › Channels › Add channels › Scan for channels. The scan skips weak channels that have errors, and Yellow ● shows you which ones. You can [add them anyway](/channels#weak-channels).

## The remote does nothing

- Point the remote at the box, not the TV, and try new batteries.
- If you use the Fetch Bluetooth remote (the one with a mic button), [pair it again](/remotes#fetch-bluetooth-remote).
- If the TV stays on "Set up your remote", wait about 20 seconds for the address of the web app to appear. Open it on your phone and press an arrow on the Remote page to finish the set-up.
- In the meantime, your phone works as a remote in the [web app](/using-web-app).

If the box is fine but the TV doesn't turn on or off with it, see [TV power](/tv-power#troubleshooting).

## The volume buttons don't work

The Fetch remote needs a code for your brand of TV before its volume and mute buttons do anything. It takes a couple of minutes: see [Volume buttons](/remotes#volume-buttons).

If there's no sound and the TV shows "Muted", "Volume 0" or a crossed-out speaker, see [The "Muted" sign](/remotes#muted).

## "TV, radio and video can't be played"

The video player in the box has stopped and needs a restart. The box does that by itself. If something's recording, it waits until that's finished, or you can choose Restart now and lose the rest of the recording. If it doesn't restart after a few minutes and nothing's recording, choose Restart now yourself.

## "All tuners are busy"

The box can tune to four broadcasters at once, shared between the TV, recordings and [other screens](/other-screens). Stop watching on another screen, or wait for a recording to finish.

If the TV shows "Recording clash", there's more to record at the same time than the box can manage. Pick the one you can live without.

## The guide is empty

The guide comes in with the TV signal, so after an install it takes a while to fill up. To hurry it along, use Settings › Channels › Update guide. If it stays empty, check the [signal](#channels-are-missing-or-break-up).

Settings › System › Status shows "No guide for" when every channel of a network has no guide. You can still watch and record those channels. If it's still there the next day, post a [report](#bug-reports).

## Wi-Fi won't connect

- Check the password. Choose Show on the keyboard to see what you typed.
- The box can't join a network that has no password.
- Plug in a network cable if you can. The box uses the cable whenever there's one in it.

Slow Wi-Fi only affects logos, pictures, updates, streams and [Away from home](/away-from-home). Free-to-air TV doesn't use the internet. To test the speed, open Settings › System › Status › Network and press Green ●. One test can use up to 135 MB, so think twice if the box is on a mobile connection.

## The web app won't open

- Put your phone on your home Wi-Fi, not mobile data. If you're out, use the [Away from home](/away-from-home) address.
- Look up the address again in Settings › Network › Web app. It can change when the router restarts, unless you set a [fixed one](/settings#fixed-ip-address).

## The disk is full

Delete a few recordings you've watched, or have the box delete old episodes for you with Settings › Recordings › [Episodes to keep](/recordings#disk-space).

If the drive is full but you haven't recorded much, [old Fetch recordings](/recordings#old-fetch-recordings) may still be on it. The installer can delete them.

## "The disk is wearing out" or "The disk is failing"

[Download the recordings](/using-web-app#downloads) you want to keep and [save a backup](/backup), today if you can. Then read [Failed hard drive](/hard-drive).

## The box restarts by itself

It does that to install an update, and to recover when something has frozen. Once in a while is nothing to worry about. If it keeps happening, send a [bug report](#bug-reports).

When you restart the box yourself, use Settings › System › Restart and reset instead of the switch at the wall. That gives it a chance to save the guide and your schedule.

## "Update failed"

The new version didn't start, so the box went back to the old one. Your recordings and settings are safe, and you can try again later in Settings › System › Updates.

> [!WARNING]<br>
> Don't unplug the box while the TV shows "Updating Freetvbox. Don't switch off or unplug the box."

## Forgot your PIN?

You can turn the lock off from the computer you installed Freetvbox with:

```sh
freetvbox reset-pin <box-address>
```

If the computer doesn't have the `freetvbox` command, see [Command line](/command-line#run-one-job).

This turns off parental controls too. Set a new PIN and your rating limit and blocked channels come back.

It has to be that computer, because pairing a different one needs the PIN. If you no longer have that computer, but you turned on [SSH access](/developer-mode#reset-the-pin) earlier, you can use that. Otherwise Settings stay locked, though TV, the guide, recordings and games all still work.

## Install problems

The installer tells you what went wrong and how to fix it. These are the usual ones:

- "The PhoenixDVR USB stick is in the box": take it out and try again. See [Move from PhoenixDVR](/from-phoenix#installer-messages).
- "This computer can't reach the servers that the box downloads from": nothing has changed on the box. Check that your internet works, then try again. If a firewall blocks only your computer, choose **Install anyway**.
- "The box couldn't download from any Alpine server": check that your router gives the box internet access, then try again. To go back to Service Mode instead, switch the box off at the wall and on again.
- "The box did not come back", or "The box is on your network, but Freetvbox isn't answering": switch the box off at the wall and on again. If the TV shows the Service Mode screen, click **Find the box again** and type the new IP address. If it shows Freetvbox, click **Try again**.

  ![The install stopped page of the installer, after the box did not come back](/installer/installer-stopped.png)

- The TV shows "The install stopped": open the installer on the computer and click **Finish the install**. You can press any button on the remote to use the TV as it is in the meantime.
- "The hard drive has only 2.1 GB free": it needs 4&nbsp;GB. Delete some recordings in the software that made them.
- "Freetvbox can't go on this box yet", or a message about the `MEMCONFIG` boot setting or a memory setting on the command line: see [No memory setting](#no-memory-setting).
- The TV went black after the keys: the box is usually in Service Mode and not dead. In the installer, click **Find the box**, then **Find it for me**. See [Black screen](/service-mode#black-screen).
- "This is probably not a Fetch box": you've chosen another device, such as a router or a recorder. Nothing has changed on it. Check the IP address on the TV and choose or type that one.
- The box won't go into Service Mode: see [If nothing happens](/service-mode#if-nothing-happens).

### No memory setting

A few older boxes can't start Freetvbox. Some have no memory setting that it needs, and others don't start with it. The installer stops before it changes anything.

I recommend going back to Fetch. Until you do, the TV shows only the Service Mode screen. If an earlier install left files on the box, going back removes them, and any Freetvbox recordings stay on the hard drive.

A future update from Fetch may close Service Mode. If that happens, you won't be able to install Freetvbox later.

1. Click **Go back to Fetch** in the installer. On the command line, run `freetvbox start-fetch <address>`.
2. Wait for "Welcome to Fetch" on the TV.

If the TV still shows the Service Mode screen after 5 minutes, switch the box off and on at the wall. Don't do that if the installer told you to leave the box on.

Don't change the start-up settings yourself. A mistake there could stop the box from starting.

If there's no **Go back to Fetch** button, something else about the box is unusual. Click **Copy the details for a bug report** and paste them into a thread in [Discussions](https://github.com/furey/freetvbox/discussions). If you installed via the command line, run `freetvbox doctor <address>` and paste what it prints.

## The installer can't reach the box

Check the address on the TV first, because it changes each time the box restarts. If the TV is black or shows no address, click **Find it for me**, or run `freetvbox find`. Service Mode can also take a minute to start.

- Plug the box into your router, not into your computer. If it's plugged into a network switch or a mesh Wi-Fi unit, try the main router.
- Put the computer on your main Wi-Fi. Guest networks often keep devices apart.
- Turn off any VPN.
- If you use a program that asks before others go online, such as Little Snitch, allow the Freetvbox installer in it.
- If none of that helps, plug the computer into the router with a cable as well.

If **Find it for me** doesn't find the box, switch the box off and on at the wall, wait a minute and try once more. The box stays in Service Mode when you do that. If there's still nothing:

1. Unplug the HDMI cable from the box.
2. Switch the box off and on at the wall.
3. Wait a minute, then click **Find it for me** again.

I haven't confirmed that this helps, but the cable is quick to unplug. Plug it back in once the installer has found the box.

If that doesn't work either, plug the box into another TV or a computer monitor and switch it off and on. If you then see the IP address, type it in the installer. You don't need the remote keys again, because the box is still in Service Mode.

If Windows asks whether the installer may use your network, click **Allow**.

If the installer says that another device uses `10.0.0.88`, switch that device off for now. The page of your router shows which one it is.

If the installer says there's still a spare address on your computer, restart the computer to clear it. On Windows, choose **Restart**, not **Shut down**. Your usual address hasn't changed.

### The log

The installer writes one log file for each run, from the time you open it until it finishes, stops or closes. The file has each screen you opened, each button you clicked, each step with its time, and the result. It's a text file, so you can read it before you share it. The installer leaves out what you type, passwords, MAC addresses, the addresses of your home network, your user name and the name of your computer.

1. Under the message, click **Copy the details for a bug report**. That copies the log of this run.
2. Click **Post it on GitHub**. Your browser opens a new thread in [Discussions](https://github.com/furey/freetvbox/discussions) with a short summary filled in.
3. Paste the details below the summary, read it through and post it.

You can also send the newest file from the log folder. In the installer, choose Help › Open the log folder. On the command line, a run that fails prints the path of its file. The folder is:

- Mac and Linux: `~/.config/freetvbox/logs`. On a Mac, choose Go › Go to Folder in Finder and paste the path.
- Windows: `%USERPROFILE%\.config\freetvbox\logs`. Paste the path into the address bar of File Explorer.

Each file name starts with the date and time, such as `2026-12-28-091533-app.log`. The installer keeps the newest 20 files.

## The installer window is blank or closes

If the window can't be drawn, the installer closes and opens again by itself, up to twice, with simpler graphics. If that doesn't help, it shows a message. If it closes with no message, open it again, up to three times.

An old graphics driver can cause this. Install the newest one for your graphics card, restart the computer and open the installer again. You can also install [via the command line](/install#via-the-command-line), which has no window.

If you ask for help, add the newest file from the [log folder](#the-log). In the installer, choose Help › Open the log folder (on Windows, press Alt to see the menu).

On Linux there's no installer window, only the command line.

## Bug reports

If you're still stuck, or you think it's a bug, start a thread in [Discussions](https://github.com/furey/freetvbox/discussions) on GitHub. Say what you did and what the TV showed. Then add a report from the box:

1. Open Freetvbox Installer on the computer you installed from. If you deleted the installer, [download it again](/install#download-the-installer).
2. Click **Freetvbox is already on my box** and choose your box.
3. Choose **Copy a report**, then click **Copy the report**. It can take a minute or two.
4. Paste it into your thread. To send it in Messenger or on Facebook, click **Save as a file** and attach the file.

![The page with the finished report, with what is in it, what is left out and where to send it](/installer/installer-report.png)

The report has the Freetvbox and Fetch versions, the space on the hard drive and what your recordings take up, your TV channels and their signal, your TV model, home network addresses and the latest log lines, such as starts, standby and updates. Passwords, serial numbers, MAC addresses, your Wi-Fi name and the titles of your recordings are left out. Click **Show the report** to read it before you post it. Your channels show which area you live in.

On Linux, or if you installed via the command line, [run `doctor`](/command-line#run-one-job) for the same report.

If the problem is with the install, add the two Fetch versions from the [Service Mode screen](/service-mode#reading-the-screen), next to `kernel0` and `kernel1`.

> [!IMPORTANT]<br>
> Type the versions in. Don't post a photo of that screen, because it shows the serial number and the MAC address of your box.
