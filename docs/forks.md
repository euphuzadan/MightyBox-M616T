---
title: Forks
description: What a fork of Freetvbox is, how to try one, how to come back, and how to make your own.
---

# Forks

A fork is somebody else's own version of Freetvbox. They take a copy of the code, change what they like, and share the result. The code is free and open so that anyone can do this, and I'd love to see it happen.

I make Freetvbox in my spare time and nobody pays me for it, so I can't add every good idea. In a fork, other people can build the features I never get to, or give the box their own style. You're welcome to try them.

To find a fork or share yours, look in [Show and tell](https://github.com/furey/freetvbox/discussions/categories/show-and-tell) on GitHub.

## Before you try one

A fork can do anything on your box, so have a quick look first:

- **Who made it?** Look for a name, a page that says what's different, and a place to ask questions.
- **Can you see the code?** It should be public, like it is for Freetvbox.
- **Is it looked after?** Check the date of the last change.
- **How do updates come?** Ask if the maker sends out their own updates.
- **Is there a way back?** Ask if it keeps your recordings and settings where Freetvbox has them.

## Switch to a fork

1. [Make a backup](/backup) and keep the file on your phone or computer.
2. [Download](/using-web-app#downloads) any recordings you couldn't bear to lose.
3. Use the computer that you installed Freetvbox from, because it has the login for your box.
4. If the maker doesn't send out updates, turn off Automatic in Settings › System › Updates. Otherwise the next Freetvbox release may replace the fork.
5. Follow the maker's steps.

A fork that keeps the folders of Freetvbox also keeps your recordings, channels and settings.

## Come back to Freetvbox

You don't need Service Mode for this.

1. If the fork can make a backup, make one now. Keep the one from before as well.
2. Wait until nothing is recording.
3. [Download the newest installer](/install#download-the-installer) from this site and open it on the same computer.
4. Click **Freetvbox is already on my box**.
5. Choose the first option. It says **Install Freetvbox**, **Update to** or **Repair**.
6. When it's done, check Settings › System › Updates on the TV, and turn Automatic back on.

If your settings don't look right afterwards, [restore the backup](/backup#restore-a-backup) from before you switched.

If the installer can't find the box, try the fork's own installer or ask its maker. You can also [uninstall on the TV](/uninstall#uninstall-on-the-tv), choose **Keep them**, then [install Freetvbox](/install) again. That needs Service Mode, and [some boxes can't get there](/service-mode#no-welcome-screen), so try it last.

### What may not come back

- Settings and features that only the fork has.
- A backup from the fork, if its maker changed the format.
- Recordings that the fork moved to a folder of its own. They're still on the hard drive, but Freetvbox doesn't show them.

### If the fork doesn't start

If nothing shows on the TV, you can often still get back:

1. Leave the box on, with its network cable in your router, and wait 5 minutes.
2. Open the newest Freetvbox installer on the computer you installed Freetvbox from, and install over the fork as above. It works without a picture on the TV.
3. If that computer can't get in, try the one the fork was installed from.
4. If the box has ever updated itself, switch it off at the wall and on again 3 times, with about 2 minutes between them. It may then start the version from before its last update.

[Service Mode](/service-mode) doesn't help here, because its keys work in the Fetch software, and that doesn't start while Freetvbox or a fork is on the box. If none of this works, ask in [Discussions](https://github.com/furey/freetvbox/discussions). I don't know of another way in, so keep both computers' `~/.config/freetvbox` folders while you try a fork.

## Who to ask

The maker of a fork knows it best, so take questions about it to them. I can't test or fix other people's versions, and I'm not responsible for what they do to your box or recordings. If you've come back to Freetvbox and something's wrong, ask in [Discussions](https://github.com/furey/freetvbox/discussions) and say which fork you had.

## Make your own

Please do! [Building and deploying](/building) has the steps to build it. These make it easy for people to try your fork and to come back:

- **Name:** give it its own name, so nobody mixes it up with this one.
- **Version:** if you don't publish updates, add a word to the version, such as `1.0.15-custom` (15 characters at most), so people can see that it's yours.
- **Updates:** from `1.0.15`, an installer that you build has no automatic updates, so my releases don't replace your work. To send out your own, use your own [release page and key](/building#your-own-releases).
- **Folders:** keep the folders and file formats of Freetvbox, so that recordings and settings work in both.
- **Code and licence:** share your code under the same [licence](/licences), GPL-3.0.

Then tell everyone about it in [Show and tell](https://github.com/furey/freetvbox/discussions/categories/show-and-tell). I don't take pull requests, but ideas are always welcome in [Ideas](https://github.com/furey/freetvbox/discussions/categories/ideas).
