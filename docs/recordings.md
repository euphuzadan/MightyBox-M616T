---
title: Recordings
description: Watch, keep and delete recordings, detect ad breaks, and change what's set to record.
---

# Recordings

Everything you record is saved on the box's own hard drive, ready to watch when you are. To record something, press Record in the [TV guide](/tv-guide#record-a-programme) or while you [watch it live](/live-tv#record-live-tv), or set it from your [phone](/using-web-app).

![The Recordings tab, with a recording in progress, series folders and single recordings.](/screens/recordings.png)

## Watch a recording

Choose a recording and press OK. If you've already watched some of it, it carries on from where you stopped. Episodes of a series go in a folder together, and you can start watching a show while it's still recording.

Left goes back 10 seconds and Right goes forward 30. Green ● plays it faster, up to 1.75×.

For more choices, press Info on a recording:

![The choices for an episode: Continue, Start from the beginning, Mark as watched, Pin to top, Protect from auto-delete and Delete.](/screens/recording-options.png)

Press Info on a series folder to play all the episodes in a row. When the list gets long, Green ● sorts it and Yellow ● shows only what you haven't watched.

### Next episode

When an episode finishes, the next one you haven't watched starts by itself after 10 seconds. Press Back if you've had enough. When nothing follows, you go back to where you started the recording. After three in a row without a button press, it waits a minute for you to press OK, in case you've fallen asleep. To turn it off, go to Settings › Recordings › Playback › Play the next episode automatically.

### Damaged recordings

A yellow triangle means the signal broke up so badly that you can't watch most of the recording. Press Info on it, and if the same episode is on again, you can choose Record the next airing. If it keeps happening, [check your aerial](/troubleshooting).

### Power cuts

If the power goes off during a recording, the box starts recording again when the power comes back. For a while, Recordings shows only the part after the power cut. Once the recording has finished, the box joins the parts into one again. Only the time without power is missing, and up to half a minute before it.

## Ad breaks

If the ads bug you, go to Settings › Recordings › Playback › Ad break detection and turn on Find ad breaks. It's off until you do.

The box finds the ad breaks while a programme records, and they're all marked a minute or two after it ends. If you start watching before then, the breaks found so far are marked and the rest appear as you watch.

Recordings from before you turned it on, and ones brought over from Fetch, are done while the box is in standby. So is a recording that a power cut split in two. If you leave the box on all day, put it in standby with the Power button when you've finished watching. It still records in standby.

When a break comes up, press OK to skip it. If you'd rather not press anything, turn on Skip ad breaks automatically on the same page.

## Scheduled recordings

The Scheduled tab shows what's going to record, along with any reminders you've set.

![The Scheduled tab with series and single recordings.](/screens/scheduled.png)

Press OK on a recording to change its extra time or cancel it. On a series, OK shows the episodes coming up, so you can skip one without losing the rest. Red ● pauses a series until you press it again. If you cancel a series, you keep the episodes you already have.

Press Info on a series to change its extra time or to keep only the newest few episodes.

### Late programmes

Recordings start 2 minutes early and finish 10 minutes late, unless you [change that](/tv-guide#record-a-programme). If a programme runs over by more than that and the channel says so in its signal, the box keeps recording for up to 90 minutes past the planned end.

### Repeats

A series records each episode once. Repeats are skipped, even when you've deleted the first recording, so don't worry if an episode is in the guide but isn't set to record. If you do want repeats, press Info on the series, choose Extra time and episodes to keep, and turn off Skip episodes already recorded.

### Watchlist

The Watchlist records anything that mentions a word or a name, on any channel. It's good for a team, an actor, or a show that isn't in the guide yet.

1. On the Scheduled tab, press Yellow ●.
2. Type the word or name and choose Add.
3. Choose whether to look in titles only, or in descriptions too.
4. Press OK to see what's coming up, then OK again to add it.

Everything that matches gets recorded, so use a full name instead of a common word.

### Clashes

The box has four [tuners](/live-tv#tuners). If you set more recordings than they can handle at once, the TV asks which one to skip. To choose which ones come first in a clash, press Green ● on the Scheduled tab and move those to the top.

## Deleted recordings {#deleted-tab}

Press Red ● to delete a recording. It goes to the Deleted tab first, so if you change your mind, open that tab and press Green ● to restore it.

A recording in Deleted still takes up space. To get the space back now, press Red ● on the recording in that tab. To empty Deleted completely, go up to the name of the tab and press Red ●. You can't undo either of those, and with the [Settings lock](/parental-controls#settings-lock) on, both need the PIN.

If you don't want the extra step, turn off Settings › Recordings › Disk space › Keep deleted recordings. Then a recording you delete is gone for good. With the Settings lock on, you need the PIN each time.

## Disk space

> [!IMPORTANT]<br>
> When space runs low, the box makes room for new recordings by itself. It clears out Deleted first, then deletes the oldest recordings that you finished watching at least 7 days ago.

Anything you haven't finished watching stays. If there's one you've watched and want to keep, press Info on it and choose Protect from auto-delete. To stop the box from deleting watched recordings at all, go to Settings › Recordings › Disk space › Make room for new recordings.

If the drive does fill up, new recordings fail, so delete a few when the TV tells you that recording space is almost full. The free space is at the bottom of the Recordings screen, and Settings › Recordings › Disk space shows about how many hours that is.

On the same page, Auto-delete watched recordings deletes each one 7 days after you watch it, even when there's plenty of room. It's off at first.

### Old Fetch recordings

Recordings made by the Fetch software stay on the drive until you delete them, even if they never show on the TV. On a second-hand box, they can be somebody else's. To get the space back:

1. Open Freetvbox Installer on the computer you installed from. If you deleted the installer, [download it again](/install#download-the-installer).
2. Click **Freetvbox is already on my box** and choose your box.
3. Choose **Delete old Fetch recordings**. It shows how many there are and how much space you get back. If it isn't in the list, there are none.
4. Click **Next**, type `delete` and click the red button.

It usually takes a few minutes, and you can keep watching and recording. Everything you recorded with Freetvbox stays, and so do the recordings you brought in from Fetch. Other files of the Fetch software stay too, and the installer shows how much space they take up.

> [!WARNING]<br>
> You can't undo this. If you [uninstall](/uninstall) Freetvbox later, the Fetch software won't have these recordings. To keep some, [bring them into Freetvbox](/install#fetch-recordings) first.

If the power goes out or the connection drops, do the same steps again to delete the rest.

There's a [command](/command-line) for it too. Add `--dry-run` to see the number and the space without deleting anything:

```sh
freetvbox delete-fetch-recordings <box-address>
```

## Recording light

The light on the front of the box is on whenever something is recording, even in standby. Don't switch the box off at the wall while it's on.
