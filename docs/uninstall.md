---
title: Uninstall
description: Remove Freetvbox and go back to the Fetch software.
---

# Uninstall

> **Freetvbox reference only.** MightyBox RC3 is a [source preview](preview.md). No MightyBox installer, automatic update or verified recovery procedure is available. Do not use upstream tools on a MightyBox installation.

You can take Freetvbox off the box and go back to the Fetch software it came with. It takes about 5 minutes, and your old Fetch recordings go back to where the Fetch software can find them.

## Contents

- [Before you start](#before-you-start)
- [Keep or delete](#keep-or-delete)
- [Uninstall on the TV](#uninstall-on-the-tv)
- [Uninstall from a computer](#uninstall-from-a-computer)
- [During the uninstall](#during-the-uninstall)
- [After the uninstall](#after-the-uninstall)
- [Problems](#problems)
- [Restore kept recordings](#restore-kept-recordings)
- [Delete kept recordings](#delete-kept-recordings)

## Before you start

The Fetch software can't play anything you recorded with Freetvbox, so [download the recordings](/using-web-app#downloads) you want to watch somewhere else.

You'll also need a Fetch subscription to use the Fetch service again. If Fetch or your internet provider cancelled the box, it may stay cancelled, so call Fetch with the serial number before you uninstall.

Keep the `~/.config/freetvbox` folder on the computer you installed from until Fetch is back on the TV. You'll need that computer and the folder if the uninstall stops part way.

You can't uninstall while something is recording, or if a recording is due to start in the next 30 minutes.

## Keep or delete

If there's a chance you'll use Freetvbox again, choose **Keep them** when you're asked about your recordings and settings. They stay on the box's hard drive, and you can restore them when you reinstall. **Delete them** removes your Freetvbox recordings and settings for good.

Your Fetch recordings stay on the box either way, even the ones you imported into Freetvbox.

| What's kept                                                                       | What you set up again after a reinstall               |
| --------------------------------------------------------------------------------- | ----------------------------------------------------- |
| Freetvbox recordings, including where you left off                                | Paired phones and computers                           |
| Series recordings, scheduled recordings, reminders and the order of the Watchlist | The Bluetooth remote                                  |
| Settings, favourite channels, your streams and the remote set-up                  | The Away from home sign-in                            |
| Game saves, high scores and the games that you added                              | The Settings PIN, parental controls and the kids menu |

## Uninstall on the TV

1. Open Settings › System › About.
2. Press Red ● (Uninstall Freetvbox).
3. Choose **Keep them** or **Delete them**.
4. Read each page and choose **Continue**. If you chose **Delete them**, the last page shows how many recordings will be deleted. Choose **Delete them** again to confirm.
5. Type the 4-digit code from the screen with the number keys on the remote.

If the TV shows "Uninstall from a computer", use the steps below.

## Uninstall from a computer

Use a computer on the same network as the box. It's best to [download the newest installer](/install#download-the-installer), because an old one can't uninstall a newer Freetvbox.

1. Open **Freetvbox Installer** and click **Freetvbox is already on my box**. If you have more than one box, choose yours and click **Continue**.
2. Choose **Uninstall**, then click **Next**.
3. Choose **Keep them** or **Delete them**, then click **Uninstall**.

   ![The uninstall page of the installer, with Keep them and Delete them](/installer/installer-uninstall.png)

4. Leave the box on and the installer open until it shows "Freetvbox is uninstalled".

If you choose **Keep them** here, you also get a copy of your settings on the computer, but not of the recordings.

If the installer loses touch with the box, look at the TV. Once "Welcome to Fetch" shows, the uninstall is done.

### Via the command line

The upstream uninstaller can delete files and recordings. MightyBox recovery testing is pending, so this preview omits those commands.

### Remove the command

Keep the original Freetvbox tools, recovery notes and saved logins until you have verified recovery. This preview does not provide a replacement.

## During the uninstall

The TV shows "Uninstalling Freetvbox", and the box restarts twice. Don't unplug it. If the power does go off, the uninstall carries on the next time the box starts.

If it stops part way, you need a network cable and the computer you installed from to finish it. See [Problems](#problems).

## After the uninstall

If you have a Bluetooth remote, pair it again in the Fetch menus. And if you used [Away from home](/away-from-home), check whether the box is still listed in your [Tailscale account](https://login.tailscale.com/admin/machines) and remove it there.

The installer deletes the box's login details from your computer when it can tell that the box is back on Fetch. After an uninstall on the TV or via the command line, they stay in `~/.config/freetvbox/boxes`. You can delete the box's folder there once the TV shows the Fetch software, but hang on to it if you kept your settings, because there may be a copy of them in it.

## Problems

| On the screen                                     | What to do                                                                                                                                                                                                                                                                                      |
| ------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| "Can't uninstall now" or "Uninstall didn't start" | Nothing was deleted. Do what the message says, then try again                                                                                                                                                                                                                                   |
| "Uninstall paused"                                | Wait. The box restarts and tries again, up to 3 times                                                                                                                                                                                                                                           |
| "Uninstall didn't finish"                         | Freetvbox stays installed and comes back after the box restarts. Then try the uninstall again                                                                                                                                                                                                   |
| "Uninstall stopped"                               | Don't unplug the box. Plug in a network cable, because Wi-Fi doesn't work at this point. On the computer you installed from, open the installer, click **Freetvbox is already on my box**, then **Finish the uninstall**. Via the command line, run the uninstall again and it offers to finish |
| A test screen in Chinese                          | In the installer, click **Freetvbox is already on my box**, type the IP address from the TV and click **Connect**. Then click **Finish the uninstall**. Keep the original installer and credentials available.                                                                                |
| "Welcome to Fetch", but the Fetch service fails   | The uninstall worked. The Fetch service needs a Fetch subscription                                                                                                                                                                                                                              |

## Restore kept recordings

[Install Freetvbox](/install#steps) again. Leave the tick next to your Freetvbox recordings, and leave **Your last install** chosen under **Where should your settings come from?**. On the command line, press Enter at both questions.

Your recordings come back with their titles. Your old favourites, reminders and remote set-up replace the current ones, but any recordings you've made since stay. The only things that come from Fetch are its recordings.

The parental lock and Settings PIN aren't kept, so [set them again](/parental-controls#set-it-up) on the TV.

If it stops part way, run the installer again and it carries on from there. You won't lose any recordings.

If an older install also left settings, it's in the list as **An earlier install**, with its date. An install that has no series recordings, favourites, reminders, hidden channels or streams comes after the others; if it's newer, it's in the list as **A later install**. The one you don't choose stays on the hard drive.

If a channel isn't found after the reinstall, the last page of the installer lists each series, favourite, reminder and remote button that didn't come back. They stay on the hard drive. To try again, open the installer and choose **Freetvbox is already on my box**, then **Bring in recordings or settings**. On the command line, run `freetvbox bring-in <box-address>`.

## Delete kept recordings

The upstream removal tool can permanently delete the only remaining copy of a recording. It is unavailable in this preview. Keep the saved recordings and settings until you have verified a restore.
