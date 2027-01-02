---
title: Install
description: Put Freetvbox on a Fetch Mighty from a computer at home, with the installer or via the command line.
---

# Install

You put Freetvbox on the box once, from a computer at home. On a Mac or a Windows PC, the easy way is to [download the installer](#download-the-installer) and follow the steps on the screen. You can also install [via the command line](#via-the-command-line), which works on Linux too.

Allow about half an hour. You're only busy for the first few minutes, and then it's mostly waiting while the box looks for TV channels. Your Fetch recordings stay on the box, and if you change your mind you can [go back to the Fetch software](/uninstall).

## Requirements

- A Fetch Mighty (model `M616T`) that [belongs to you](/faq#is-my-box-mine-to-change). Other Fetch boxes won't work, and neither will the newer Mighty (model `M681T`). [Check your model](/faq#which-fetch-boxes-does-it-work-on).
- A closed Fetch account. Paused or suspended [isn't enough](/faq#does-my-fetch-account-have-to-be-closed).
- The Fetch remote.
- A network (Ethernet) cable that reaches from the box to your router. [Wi-Fi won't work for the install](/faq#can-i-install-over-wi-fi), but you can switch to it afterwards.
- The TV aerial cable, plugged into the box. The install uses it to find your channels, but you can also [install without an aerial](#no-aerial). Your computer can be in another room, as long as it's on the same home network.
- A Mac (macOS 13 or later), a Windows 10 or 11 PC, or a [Linux PC](#via-the-command-line), on the same home network. It's fine if the computer is on Wi-Fi. You'll need an administrator account on it.
- An internet connection, for about 160&nbsp;MB of downloads as well as the installer.

If you've put PhoenixDVR on the box, read [Move from PhoenixDVR](/from-phoenix) first.

## Download the installer

| Computer                             | Download                                                                                                                                                          |
| ------------------------------------ | ----------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Mac with Apple silicon (M1 or later) | [Freetvbox-Installer-1.0.17-Mac-Apple-silicon.dmg](https://github.com/furey/freetvbox/releases/download/v1.0.17/Freetvbox-Installer-1.0.17-Mac-Apple-silicon.dmg) |
| Mac with an Intel processor          | [Freetvbox-Installer-1.0.17-Mac-Intel.dmg](https://github.com/furey/freetvbox/releases/download/v1.0.17/Freetvbox-Installer-1.0.17-Mac-Intel.dmg)                 |
| Windows 10 or 11                     | [Freetvbox-Installer-1.0.17-Windows.exe](https://github.com/furey/freetvbox/releases/download/v1.0.17/Freetvbox-Installer-1.0.17-Windows.exe)                     |

If you're not sure which Mac you have, choose Apple menu › **About This Mac**. It lists a **Chip** if it's Apple silicon, or a **Processor** if it's Intel.

### First open

The first time you open the installer, your computer warns you about it. That's because it has no paid signing certificate, and you only have to get past the warning once.

#### Mac

1. Open the `.dmg` and drag **Freetvbox Installer** to Applications.
2. Open **Freetvbox Installer**. At "Not Opened", click **Done**.

   ![The macOS "Not Opened" message with the Done button](/installer/first-open-mac-1.png)

3. In **System Settings** › **Privacy & Security**, click **Open Anyway**.

   ![Privacy & Security with the Open Anyway button](/installer/first-open-mac-2.png)

4. Click **Open Anyway** again and type your Mac password.
5. When the Mac asks to find devices on local networks, click **Allow**. The installer needs this to reach the box.

   ![The local network question with the Allow button](/installer/first-open-mac-3.png)

On macOS 14 or earlier, Control-click the installer, choose **Open**, then click **Open**.

#### Windows

If Microsoft Edge says that the file "isn't commonly downloaded", click the three dots next to it, then **Keep**. Click **Show more**, then **Keep anyway**.

1. Open the `.exe`. At "Windows protected your PC", click **More info**.

   ![The SmartScreen message with the More info link](/installer/first-open-windows-1.png)

2. Click **Run anyway**, and the installer opens.

   ![The SmartScreen message with the Run anyway button](/installer/first-open-windows-2.png)

3. If Windows Firewall asks about network access, tick **Private networks**, then click **Allow access**.

   ![The Windows Firewall question with Private networks ticked](/installer/first-open-windows-3.png)

Now go to [Steps](#steps).

## Via the command line

macOS or Linux:

```sh
curl -fsSL https://github.com/furey/freetvbox/releases/latest/download/install.sh | sh
```

Linux without `curl`:

```sh
wget -nv -O - https://github.com/furey/freetvbox/releases/latest/download/install.sh | sh
```

Windows, in PowerShell:

```powershell
irm https://github.com/furey/freetvbox/releases/latest/download/install.ps1 | iex
```

This puts the `freetvbox` command on your computer, then starts the install. It asks you before it changes anything on the box. Follow the prompts, which take you through the same [steps](#steps).

If you want a different job, such as a check of the box, see [Command line](/command-line).

This video shows the whole install on the command line, with the wait of about 20 minutes cut short:

<FilmPlayer name="install-cli" label="Install Freetvbox on the command line" />

When it asks for the IP address, type the one from the top right of the TV. If the TV is black, type `find` instead. It may then ask for your computer's password, or for a **Yes** in Windows, to make a [temporary network change](/service-mode#find-the-box).

On Linux you'll need a 64-bit system such as Ubuntu, Debian, Fedora, Arch or the 64-bit Raspberry Pi OS, but not Alpine Linux. Some work and school PCs block PowerShell, and then you'll have to use another computer.

## Steps

This video shows the whole install with the installer, with the wait of about 20 minutes cut short:

<FilmPlayer name="install-app" label="Install Freetvbox with the installer" />

### 1. Connect the box

1. Open **Freetvbox Installer** on the computer and click **Install Freetvbox**.

   ![The first screen of the installer, with Install Freetvbox and Freetvbox is already on my box](/installer/installer-start.png)

2. Plug one end of the network cable into the port labelled **INTERNET** on the back of the box, and push until it clicks.
3. Plug the other end into a free port on the back of your router or modem. Those ports are usually in a row, labelled **LAN** or numbered 1 to 4. Leave the one labelled **WAN** or **INTERNET** on the router alone.
4. If you have a TV aerial, check that its cable is in the RF IN socket on the back of the box. If you don't have one, see [No aerial](#no-aerial).
5. Turn on the TV and choose the input for the box.
6. If the box is yours to change, tick the line that says so and click **Next**. If you're not sure, read [Is my box mine to change?](/faq#is-my-box-mine-to-change)

### 2. Put the box in Service Mode

The box only lets the installer in while it's in [Service Mode](/service-mode), a test mode that the factory left on it. You open it with the remote, and you only have 14 seconds to press the keys, so read these steps through before you start. The installer asks which remote you have and shows the keys for it.

1. Switch the box off at the wall, then on again.
2. Wait for "Welcome to Fetch" on the TV. The 14 seconds start here.
3. Press the keys for your remote, [Number keys](#number-keys) or [123 button](#_123-button), in the order below. Up, Down, Left and Right are on the ring around OK.
4. Wait for the box to restart. The TV shows the Service Mode screen, which is in Chinese.

<ServiceModeKeys />

> [!WARNING]<br>
> Put the remote down once the box restarts. The number keys start factory tests on the Service Mode screen, and some of those can erase data on the box.

#### Number keys

1. Press Up, Down, Left, Right on the ring around OK.
2. Press `6`, `9`, `1`, `5`.
3. Press Red ●.

#### 123 button

If your remote has [a 123 button](/service-mode#remotes-with-a-123-button) instead of number keys, cup your hand over the top end of the remote each time you press 123. That's where its signal comes out, and the signal from 123 breaks the sequence.

1. Press Up, Down, Left, Right on the ring around OK, before you touch 123. The small marks that light up on the corners of `1`, `3`, `7` and `9` aren't arrows.
2. Cup your hand over the top end of the remote and press 123.
3. Lift your hand off and press `6`, `9`, `1`, `5` straight away. Number mode lasts about 4 seconds.
4. Cup your hand over the top end again and press 123 to leave number mode.
5. Lift your hand off and press Red ●.

#### After the keys

You'll know within a few seconds of the last key, because the box restarts by itself. If it doesn't, the keys didn't work, so switch the box off and on and have another go. It often takes a few tries. See [If nothing happens](/service-mode#if-nothing-happens).

If the TV goes black after the keys and stays that way, carry on to the next step. It usually means the box is in Service Mode and not dead. If the installer then can't find it, unplug the HDMI cable from the box, switch the box off and on at the wall, wait a minute and search again. There's more help in [Black screen](/service-mode#black-screen).

### 3. Install Freetvbox

1. In the installer, click **Find the box**.
2. Type the IP address from the top right of the TV and click **Connect**. If the installer lists your box instead, choose it and click **Continue**. "Another device" in the list is probably a router or a recorder, so leave it alone unless the TV shows its IP address.
   If the TV is black or shows no IP address, click **Find it for me** instead.

3. If you see "Let the installer reach the box" or "Let the installer find the box", click **Continue**, then type your Mac password, or click **Yes** in Windows. The installer needs this to [reach the box](/service-mode#find-the-box).

   ![The "Let the installer reach the box" window on a Mac, with Continue and Cancel](/installer/installer-network-change.png)

4. Leave **Find my TV channels** chosen if the aerial is connected. If it isn't, choose [Install without TV channels](#no-aerial).
5. Untick anything you don't want from Fetch. If you've had Freetvbox before or you choose a [backup file](/backup), pick the recordings you want, then the one place your settings come from: your last install, a backup file, a fresh start or Fetch.

   ![The page before the install, with the choice of TV channels, and Fetch recordings, series recordings, favourite channels, settings and the parental lock ticked](/installer/installer-confirm.png)

6. Click **Install**.
7. Stay nearby until the box is back from its first restart. After that you can leave it, as long as the computer and the box stay on and the installer stays open. Don't touch the remote while the TV shows "Installing".

It usually takes about 20 minutes. You're done when the installer shows "Freetvbox is ready". If Fetch was on your Wi-Fi, the box joins it again and you can unplug the network cable; the installer tells you when that's safe. If Fetch used a cable, leave it in for now.

![The last page of the installer, with what to do on the TV and on your phone, and that you can unplug the network cable](/installer/installer-ready.png)

Now pick up the remote and go to [First-run setup](/first-run).

## If the install stops

The installer shows what went wrong and how to fix it. Do that, then click **Try again**. If you closed it by accident or the computer lost power, open it again and find the box. It offers **Finish the install**, with the choices you made the first time. On the command line, run the same command again. For TV channels, recordings and settings, press Enter to keep your choice from last time. If your settings are back already, Enter keeps the settings on the box.

If the box doesn't come back after its first restart, switch it off at the wall and on again. The TV may then show the Service Mode screen with a new IP address, so click **Find the box again** and type that one. If the installer shows [No TV signal](#no-tv-signal), check that the aerial cable is in the RF IN socket on the back of the box.

If it still won't finish, click **Copy the details for a bug report** and paste them into a thread in [Discussions](https://github.com/furey/freetvbox/discussions) on GitHub. There are no passwords in there.

## No aerial

If you don't have an aerial, or it isn't connected yet, choose **Install without TV channels** on the page before the install. The installer then doesn't look for channels, so it's done in about 10 minutes. Games, [videos on USB](/your-media#usb-stick) and [your own TV and radio streams](/your-streams) work without an aerial. The command line has the same question. Add `--without-tv` if nobody is there to answer.

Your recordings and settings from Fetch need TV channels first. They stay on the hard drive until then.

When you connect an aerial later:

1. On the TV, open Live TV and press OK to scan for channels. It takes about 5 minutes.
2. If you chose recordings or settings to bring in, open the installer again after the scan. The TV reminds you when the scan ends. Click **Freetvbox is already on my box**, then choose **Bring in recordings or settings**. They stay on the hard drive until then.

On a version of the Fetch box that Freetvbox hasn't been tested on, the installer says so before you install. It plays a short video to check the picture and sound, but it can't check TV without channels. If TV doesn't work after the scan, [uninstall Freetvbox](/uninstall) to go back to the Fetch software.

### No TV signal

If you chose **Find my TV channels** and there's no signal, the installer shows "No TV signal". Check that the aerial cable is in the RF IN socket on the back of the box and in the wall, then click **Try again**. To go on without an aerial, click **Continue without TV**.

On an untested version, you can also click **Go back to Fetch** there to leave the box as it was. The box then restarts in Service Mode with the Fetch software.

## Fetch recordings

You can bring these across from Fetch, even if you closed your Fetch account long ago:

- your recordings
- your series recordings
- your favourite channels, in the same order
- the subtitle and picture settings
- the parental lock, with the same PIN and the same rating limit

The recordings move on the same hard drive, so they don't take any extra space. If you skip something now and want it later, open the installer, click **Freetvbox is already on my box** and choose **Bring in recordings or settings**. If you've already picked favourites in Freetvbox, leave the Fetch ones unticked, because they'd replace yours.

There's a [command](/command-line) for it too:

```sh
freetvbox import-fetch <box-address>
```

Recordings you don't bring across stay on the hard drive and take up space. If you don't want them, or the box came with somebody else's, you can [delete the old Fetch recordings](/recordings#old-fetch-recordings).

## Reinstall

If Freetvbox is already on the box and you want to repair or update it, open the installer and click **Freetvbox is already on my box**. If you have more than one box, choose yours and click **Continue**. Then choose **Repair**, or **Update to** and the new version. If the box has [another version of Freetvbox](/forks), choose **Install Freetvbox** and the version. You don't need Service Mode for this, and your recordings, channels and settings stay as they are.

The box updates itself but the installer doesn't, so an old copy may tell you to get the newest installer first.

If you [uninstalled](/uninstall) Freetvbox and want it back, just do the steps on this page again. You can [restore your recordings and settings](/uninstall#restore-kept-recordings) if you kept them, or load the settings from a [backup file](/backup).

### Another computer

If you use a different computer from the one you installed with, it has to pair with the box first. Turn on the TV with Freetvbox showing, then start the repair, update or command. A code shows on the TV: type it on the computer, then press OK on the remote.

A paired computer has full control of the box, so only pair one that you trust. You can remove it with Red ● in Settings › Network › Paired computers.

> [!WARNING]<br>
> The installer saves the box's login details in the folder `~/.config/freetvbox` on your computer. Keep that folder private.

## Run commands later

The `freetvbox` command does other jobs too, such as a check of the box or a reset of a forgotten PIN. The installer window doesn't put it on your computer. [Command line](/command-line) shows how to get it and what it can do.

## Box checks

Freetvbox is tested on factory version `1.0.1832`. If your box has another one, the installer checks it over and gives Freetvbox a trial start. If it can't start, record and play TV, the box goes back to Service Mode with the Fetch software, and your Fetch recordings aren't touched. If only the SSH connection (port 22) from your computer fails, Freetvbox stays on the box, and you can click Try again. On anything that isn't a Fetch Mighty, the installer stops before it changes a thing.
