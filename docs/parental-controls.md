---
title: Parental controls and PIN
description: Block programmes by rating, block whole channels and lock Settings with a PIN, and what to do if you forget it.
---

# Parental controls and PIN

You can block programmes above a rating, block whole channels, and stop anyone changing the settings. It all works with one 4-digit PIN. If you brought your parental lock across from Fetch, your old PIN and rating limit are already set.

For younger kids, have a look at the [kids menu](/kids) too. It shows only what you pick, and it can close at bedtime.

## Set it up

1. Open Settings › System › Parental controls.
2. Choose Rating limit, then the highest rating the kids can watch without you, such as PG and below.
3. If you don't have a PIN yet, type a new one twice.
4. To block a whole channel, open Blocked channels and press OK on the channel. If it has an HD and an SD copy, block both.

![The Parental controls page, with PG and below as the rating limit and the PIN needed from 6:00am until 8:30pm.](/screens/parental-controls.png)

This also turns on the [Settings lock](#settings-lock). You can do the same from your phone in the [web app](/using-web-app), under Settings › System › Parental controls.

## Watch something blocked

A blocked programme shows a padlock instead of the picture. Press OK and type the PIN. If your remote has no number buttons, pick the digits with Left, Right and OK.

![A blocked MA15+ programme, with a padlock, its title and Enter PIN to watch.](/screens/blocked-programme.png)

A channel stays unlocked until the programme ends, and a recording until you stop it. If you'd rather have a set time, change Unlock duration to anything from 15 minutes to 3 hours, and it locks when the time is up, even halfway through a show. Turning the box off with the Power key locks everything again.

If you get the PIN wrong 5 times you have to wait a minute, and the wait gets longer with each wrong try after that.

## What's blocked {#blocked}

The rating comes from the broadcaster, along with the TV guide. Kids' programmes rated C and P count as G. Once you've set a limit or blocked a channel, this is what needs the PIN:

| What                                            | PIN needed?                                                     |
| ----------------------------------------------- | --------------------------------------------------------------- |
| Live TV and recordings above the rating limit   | Yes                                                             |
| Anything on a blocked channel                   | Yes, and that includes its recordings                           |
| News, sport and other programmes with no rating | No, unless you change Programmes with no rating to Need the PIN |
| [TV streams](/your-streams) you've added        | Yes, because they have no rating                                |
| Videos from a USB stick or a computer at home   | Yes, because they have no rating                                |
| Radio                                           | No, unless you block the station                                |
| Music, photos and games                         | No                                                              |

Blocked channels and programmes still show in Live TV and the guide, so the kids can see the names.

### Only at certain times

If you only need this while the kids are up, open When the PIN is needed and choose Between set hours. It's set to 6:00am until 8:30pm until you change it, and outside those hours everything plays without the PIN. Settings stay locked all day.

After a power cut with no internet, the box may not know the time for a while. Until it does, the PIN is needed at all hours.

## Settings lock

The Settings lock keeps kids out of the settings. It comes on with your first rating limit or block, or you can use it by itself: open Settings › System › Parental controls, choose Lock Settings with a PIN, and type a new PIN twice.

![The PIN screen on the TV, with four boxes and a row of digits.](/screens/settings-pin.png)

With the lock on, you need the PIN to open Settings on the TV or in the web app, to uninstall or reset Freetvbox, to pair a new phone or computer, and to delete a recording for good. Once you've typed it, Settings stay open until you go and do something else, or for 10 minutes if you walk away.

Playing games doesn't require the PIN. The lock covers game options inside Settings. In the [MightyBox preview](preview.md), **Games › Network › Connection settings** opens separately. Anyone with access to that menu can change the library source or forget the saved SMB login. Use a dedicated read-only account.

![The Settings PIN question in the web app on a phone.](/screens/web-settings-pin.png)

To change the PIN, press Green ● on the Lock Settings with a PIN page.

To turn the lock off, choose Don't lock Settings. On the TV, you have to remove the limit and the blocks and turn off the [kids menu lock](/kids#lock) first. In the web app you don't, so be careful: turning off the lock there turns off parental controls and the kids menu lock as well, until you set a new PIN.

## Phones and other screens {#other-devices}

The same rules apply when you watch or download on a phone with the web app, or watch live TV in Plex or Jellyfin. While parental controls are on, Share with other devices is paused, so smart TVs and apps such as Infuse can't play your recordings.

These can still get past it:

- A phone that's paired with the web app doesn't need the PIN to change the channel, set a recording or move one to [Deleted](/recordings#deleted-tab), so don't pair a child's phone or tablet.
- An app with the login from Let other apps use recordings can play anything, blocked or not. So can anyone who signs in to the TVHeadend web page on the box (port 9981). The app login is off unless you turned it on.
- VLC and similar apps can open a blocked channel from the box's channel list. The box cuts it off, usually within about 10 seconds, but in some apps it can take a minute longer.
- With the TV's own remote, anyone can switch to another input, or to the channels and apps built into the TV. Use the TV's parental lock for those.

## Forgotten PIN

> **MightyBox RC4 is a [source preview](preview.md).** Its CLI refuses PIN resets. There is no verified MightyBox recovery procedure. Do not use upstream tools on a MightyBox device.

**Historical Freetvbox command only.** The TV and web app could not show a forgotten PIN. The original [command line](/command-line#run-one-job) allowed the installation computer or another [paired computer](/install#another-computer) to clear it.

```sh
freetvbox reset-pin <box-address>
```

The upstream reset disabled the Settings lock, parental controls and kids menu lock until a new PIN was set. The previous rating limit, blocked channels and kids menu lock then took effect again. The inherited [troubleshooting notes](/troubleshooting#forgot-your-pin) describe Freetvbox recovery.
