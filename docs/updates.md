---
title: Updates
description: MightyBox preview update guards, inherited rollback behaviour and the historical Freetvbox update screen.
---

# Updates

> **MightyBox RC3 is for [source review](preview.md) only.** There is no supported installer, over-the-air update or verified recovery procedure. Do not flash this checkout, replace boot files or use an upstream installer on a MightyBox device.

The daemon recognises preview builds by `-mighty` in the running version. For `1.0.15-mighty`, it skips automatic software checks and ignores previously staged releases. **Check now** returns `no-key` before contacting a release server, even if an old signing key is present. **Install now** cannot start a stock update.

The preview also skips the delayed boot script refresh and automatic repair of the media helper. Other functions can still use the network, including optional kit downloads. The SSH server can still accept an existing installer's maintenance key. Keep that key private.

## Update it yourself

For source review, compare Git commits. RC3 keeps the device version `1.0.15-mighty`, so the version alone cannot identify the checkout. The preview [command line](/command-line) refuses installation and repair.

**Historical Freetvbox reference only.** The original release checked twice daily and scheduled installation for standby or the overnight window. Its Settings › System › Updates screen offered manual checks and installation.

![Original Freetvbox Updates page with Automatic on, Check now, and version 1.0.0 up to date.](/screens/updates.png)

## If an update goes wrong {#checks-and-rollback}

**Rollback can still change the device.** The software update guard leaves the inherited rollback path active. If a previous version is recorded, a restore request from the TV or [web app](/using-web-app) can still invoke the installed rollback script and reboot the box. The boot scripts may also attempt recovery after a failed trial or repeated short boots.

Recovery depends on the boot scripts and previous files already on that device. **Restore previous version** cannot guarantee a compatible build or preservation of your data. Do not trigger it to test RC3. Keep independent backups of recordings, settings and [network game saves](network-saves.md) outside the checkout.
