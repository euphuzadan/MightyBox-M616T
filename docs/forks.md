---
title: About the MightyBox fork
description: How MightyBox relates to Freetvbox and what the RC5 source preview covers.
---

# About the MightyBox fork

MightyBox is an independent adaptation of James Furey’s Freetvbox v1.0.17 for the
Fetch Mighty M616T. Direct questions about this fork to **@euphuzadan**, the
MightyBox maintainer. Keep private configuration and credentials out of reports.

## Before you try one

**RC5 is for source review only.** The device version remains `1.0.17-mighty`.
Include the Git commit in test reports so readers can identify the exact revision.
The [preview checklist](preview.md) distinguishes the private device trial from
checks still needed on a clean build of this source.

## Switch to a fork

Keep your current software in place. RC5 has no supported installer or online
update channel. The preview CLI only shows help and version information, and the
desktop app is limited to simulation. The [upstream installation guide](install.md)
describes Freetvbox. Do not use its tools on a MightyBox installation or mix
boot files, the daemon, the media helper and the games runner from different builds.

## Come back to Freetvbox

Returning to Freetvbox still needs hardware verification. If a previous version
is recorded, **Restore previous version** can run the [local rollback script](updates.md#checks-and-rollback)
and reboot the box. That version may itself be a fork. Do not trigger a restore
as part of source review.

Keep independent backups of recordings, settings, login keys and
[network game saves](network-saves.md) outside the checkout. Preserve the original
files until you have verified a restore.

## Make your own

If you adapt the [source](building.md), give your project its own name and document
the changes and dates. Keep the `-mighty` suffix for preview builds so the daemon
retains its update safeguards. The full identifier must fit within 15 characters.
Retain the [licence and notices](licences.md) and preserve compatible file formats
where possible. Any future update service needs its own release destination and
signing key.
