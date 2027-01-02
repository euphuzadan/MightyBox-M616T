---
title: Move from PhoenixDVR
description: Go from PhoenixDVR to Freetvbox on a Fetch Mighty, keep your recordings, and go back if you change your mind.
---

# Move from PhoenixDVR

> **Freetvbox reference only.** MightyBox RC5 is a [source preview](preview.md). No MightyBox installer, automatic update or verified recovery procedure is available. Do not use upstream tools on a MightyBox installation.

[PhoenixDVR](https://github.com/smd81734/PhoenixDVR) is another free project that turns a Fetch Mighty into a TV recorder. It runs from a USB stick, so to move to Freetvbox you take the stick out and do the normal install.

> [!IMPORTANT]<br>
> This move is currently untested. The steps come from the source code of both projects, so if it's your only box and you depend on it, you may want to wait.

## Contents

- [What to expect](#what-to-expect)
- [Save first](#save-first)
- [Move across](#move-across)
- [Installer messages](#installer-messages)
- [Other starting points](#other-starting-points)
- [The USB stick](#the-usb-stick)
- [Go back](#go-back)
- [Tested and untested](#tested-and-untested)

## What to expect

| Item                  | After the move                                                                                          |
| --------------------- | ------------------------------------------------------------------------------------------------------- |
| PhoenixDVR recordings | They stay on the hard drive, but Freetvbox doesn't show them. [Save the ones you want](#save-first)     |
| Series recordings     | Set them up again in Freetvbox                                                                          |
| Fetch recordings      | You can [import them](/install#fetch-recordings), unless you formatted the hard drive for PhoenixDVR    |
| TV channels           | The installer finds them again                                                                          |
| Wi-Fi                 | The box joins the network that Fetch used. You can [choose another one](/first-run#_2-join-wi-fi) later |

The box may take about 10 seconds longer to start, because one PhoenixDVR start-up setting stays behind.

## Save first

Do this while you can still use PhoenixDVR.

1. Wait until nothing is recording.
2. On a computer at home, open `http://<box-address>:9981`. Sign in as `admin`, with the password from the PhoenixDVR setup.
3. Open the list of finished recordings and download each one you want to keep. VLC plays the files.
4. Write down your series recordings.
5. Delete the recordings that you no longer want. Freetvbox can't delete them later, and it needs at least 4&nbsp;GB free.

## Move across

You need the things in the [install requirements](/install#requirements).

1. Switch the box off at the wall.
2. Take the PhoenixDVR USB stick out of the box. Keep it safe, in case you want to go back.
3. If PhoenixDVR used a USB hard drive, unplug that too. Freetvbox uses the hard drive inside the box.
4. [Install Freetvbox](/install#steps). When you switch the box on, it starts the Fetch software. Put it in [Service Mode](/service-mode) as soon as "Welcome to Fetch" shows, because the Fetch software can download [an update](/faq#can-i-install-on-a-box-with-the-newest-fetch-firmware) while it's online.
5. When the installer shows "Freetvbox is ready", switch the box off at the wall and on again. The TV shows the Freetvbox menu.

> [!WARNING]<br>
> Leave the PhoenixDVR stick out for the whole install. Do not use the hard reset in the Fetch software to clean up: it erases the hard drive, with all the recordings on it.

## Installer messages

| Message                                                                                             | What to do                                                                                                                                                                                                                                                                                                                                                                                                                              |
| --------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| "PhoenixDVR files are on the hard drive"                                                            | Nothing. The install goes on and leaves the files there                                                                                                                                                                                                                                                                                                                                                                                 |
| "The box still has a PhoenixDVR start-up setting"                                                   | Nothing. The install goes on                                                                                                                                                                                                                                                                                                                                                                                                            |
| "This box started without its memory setting (MEMCONFIG), and it has a PhoenixDVR start-up setting" | Nothing has changed on the box. To use PhoenixDVR again, switch the box off, put its stick back and switch the box on. To go back to the Fetch software, leave the stick out and click **Go back to Fetch** in the installer. On the command line, run `freetvbox start-fetch <address>`. If there's no button, or for help, [start a discussion](https://github.com/furey/freetvbox/discussions) with the output of `freetvbox doctor` |
| "The PhoenixDVR USB stick is in the box"                                                            | Nothing has changed on the box. Take the stick out, then try again. If it isn't a PhoenixDVR stick, choose **Install anyway**, or answer `y` on the command line                                                                                                                                                                                                                                                                        |
| "The hard drive has only 2.1 GB free" (or another number)                                           | Put the stick back, restart, and delete recordings in PhoenixDVR. Then start again                                                                                                                                                                                                                                                                                                                                                      |
| "The box did not come back"                                                                         | Check that the stick is out. Switch the box off at the wall and on again, then run the installer again                                                                                                                                                                                                                                                                                                                                  |

With a PhoenixDVR newer than build 50 you may not see any of these messages. Keep the stick out anyway.

## Other starting points

If the PhoenixDVR setup stopped part way, close the setup program on the PC and follow [Move across](#move-across). Do the same if you formatted the hard drive for PhoenixDVR. If the installer can't use the drive, it stops and tells you why.

If the TV is dark or shows Chinese text, the box is probably in Service Mode already. Take the stick out, connect the box to your router and go straight to [Install Freetvbox](/install#_3-install-freetvbox). If the installer doesn't list the box, see [Find the box](/service-mode#find-the-box).

If the hard drive inside the box is dead or missing, stay with PhoenixDVR on its USB hard drive, because Freetvbox needs [a working drive inside the box](/hard-drive).

## The USB stick

If you leave the PhoenixDVR stick in, the box should start PhoenixDVR instead of Freetvbox, and your Freetvbox recordings won't run. To get Freetvbox back, take the stick out and switch the box off and on.

Once you're sure you won't go back, you can format the stick on a computer and use it for [games](/games#add-games-with-a-usb-stick) or [your own media](/your-media#usb-stick).

If the box won't start with some other USB stick in, take that one out, switch the box off and on, and plug it in after the menu shows.

## Go back

To PhoenixDVR:

1. Switch the box off at the wall.
2. Put the PhoenixDVR stick back in the same USB port.
3. Switch the box on. PhoenixDVR should start with its recordings and settings as you left them.

Freetvbox stays on the box and starts again when you take the stick out. If you've formatted the stick since, the PhoenixDVR setup program can make a new one from the copy it saved on your PC. To install PhoenixDVR from scratch, though, you have to [uninstall Freetvbox](/uninstall) first.

To go all the way back to the Fetch software, [uninstall Freetvbox](/uninstall) and leave the PhoenixDVR stick out. Your PhoenixDVR files stay on the hard drive.

## Tested and untested

| Step                                                                | State                                                    |
| ------------------------------------------------------------------- | -------------------------------------------------------- |
| Install Freetvbox on a box that never had PhoenixDVR                | Tested                                                   |
| Take the PhoenixDVR stick out, so that the box starts Fetch         | Reported by PhoenixDVR users. Not tested by this project |
| Put a box that had PhoenixDVR in Service Mode                       | Not tested                                               |
| Install Freetvbox on a box that had PhoenixDVR                      | Not tested                                               |
| Install Freetvbox on a hard drive that was formatted for PhoenixDVR | Not tested                                               |
| Find a PhoenixDVR stick or folder with the installer                | Tested on a computer with made-up files, not on a box    |
| Change between the two with the stick                               | Not tested                                               |
| Download recordings from the PhoenixDVR page on port 9981           | Not tested                                               |

These steps describe PhoenixDVR build 50 from December 2026. MightyBox migration has not been verified.
