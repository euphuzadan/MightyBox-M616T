---
title: Licences
description: The MightyBox RC3 source preview, the Freetvbox licence, third-party notices and the licences folder on the box.
---

# Licences

**MightyBox RC3 is a [source-only preview](preview.md).** @euphuzadan modified James Furey’s Freetvbox v1.0.15 on 31 December 2026. Both projects are free software under the GNU General Public License version 3 (GPL-3.0). Other projects keep their own licences.

## Contents

- [Freetvbox licence](#freetvbox-licence)
- [Third-party software](#third-party-software)
- [Licences folder on the box](#licences-folder-on-the-box)
- [Source offer](#source-offer)
- [Credits](#credits)

## Freetvbox licence

The `LICENSE` file in the MightyBox repository root contains GPL-3.0 and an additional permission under section 7. The permission lets you link Freetvbox with the proprietary Broadcom NEXUS and Fetch libraries that ship on the Fetch Mighty (for example `libnexus.so`, `libb_os.so` and `libzebra.so`), and distribute Freetvbox together with them. Those libraries do not fall under the GPL because of that linking. The rest of the source stays under the GPL.

Freetvbox is not made by, affiliated with or endorsed by Fetch TV or Telstra.

## Third-party software

See `THIRD-PARTY-NOTICES.md` in the MightyBox repository root for copyright and licence details. The following list covers components in the source tree and dependencies fetched separately during builds or installation.

- The TV app and web app code: LVGL, cJSON, LodePNG, the QR code generator from Project Nayuki, and the Figtree font.
- The emulator cores for [Your games](games.md#your-games): FCEUmm, Beetle Supafaust, SameBoy, mGBA, ClownMDEmu, Gearsystem, PCSX ReARMed and Stella 2014.
- Audio and video decoders from FFmpeg, and audio code from BlueZ SBC.
- The SSH client of the installer: ssh2 and the packages that it uses.
- The programs around the installers: Bun in the command-line installer, and Electron in the desktop installer.
- Tailscale and its Go modules, in the program for [Away from home](away-from-home.md).
- The recorded notes in the music of the kids menu intros, from the libraries VSCO 2 Community Edition, VCSL and FreePats. They are in the public domain under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The music itself was written for Freetvbox, under GPL-3.0.
- The cover screens and edge backgrounds of the built-in games. They were generated with Google Gemini. Google claims no ownership of them, and they can carry an invisible SynthID watermark. They are licensed under GPL-3.0, the same as the code.
- The video stills that stand for the TV picture in the screenshots. The surfers, the dog and the guitar are from [Mixkit](https://mixkit.co/license/), under its Stock Video Free License. The still behind the subtitle list is from [Sintel](https://www.sintel.org), © copyright Blender Foundation, under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), cropped and made darker. None of them are from the programmes named in the screenshots.
- The pictures on the cards of [Game sources](games.md#game-sources), [Media sources](your-media.md#media-sources) and [Stream sources](your-streams.md#stream-sources). Most are drawings made for Freetvbox, under GPL-3.0. Five are photos and film stills by other people.

TVHeadend, the recorder, is a separate program under GPL-3.0. The `recorder/` directory holds build instructions and patches. The optional SMB helper uses Samba’s `libsmbclient`, which its installer downloads separately from Alpine.

`THIRD-PARTY-NOTICES.md` also explains how the Mozilla Public License of mGBA and the Affero GPL of ClownMDEmu combine with the GPL.

## Licences folder on the box

For a local development build, `tools/licences.sh` collects the notices that the daemon embeds. At start-up the daemon writes them to `/tmp/sda1/freetvbox/licences` on the box and replaces any files that have changed.

| File                                                                        | What it is                                     |
| --------------------------------------------------------------------------- | ---------------------------------------------- |
| `LICENSE`                                                                   | The Freetvbox licence                          |
| `THIRD-PARTY-NOTICES.md`                                                    | The notices of the projects above              |
| `VOICE-KIT-NOTICES.txt`                                                     | The notices of the speech kit for voice search |
| `SOURCE-OFFER.txt`                                                          | The [source offer](#source-offer)              |
| `GPL-3.0.txt`, `GPL-2.0.txt`, `LGPL-2.1.txt`, `AGPL-3.0.txt`, `MPL-2.0.txt` | Full texts of the GNU and Mozilla licences     |
| `Apache-2.0.txt`, `BSD-3-Clause.txt`                                        | Full texts of the Apache and BSD licences      |
| `Vue-MIT.txt` | Vue web runtime licence |
| `Figtree-Web-OFL.txt`, `Figtree-UI-OFL.txt` | Figtree font licences for the web and TV interfaces |

Use a fresh build directory when changing revisions. The generator refuses output directories containing unrelated or modified files. You can review these files locally in `build/licences/` after building the daemon. On an existing development box with [SSH access](developer-mode.md), the same folder is under `/host/tmp/sda1/freetvbox/licences`.

## Source offer

RC3 has no supported binary release. The generated `SOURCE-OFFER.txt` identifies this preview and describes its source archive. The original Freetvbox release does not contain MightyBox changes.

To export the committed fork source for review, run this command at the root of a clean Git checkout. Choose a new output directory.

```sh
sh tools/source-bundle.sh 1.0.15-mighty ./mighty-source freetvbox
```

The directory contains `freetvbox-1.0.15-mighty.tar.gz` and `freetvbox-1.0.15-mighty.ref.txt`. Compare the commit in the second file with `git rev-parse HEAD`. The device version alone cannot identify a revision.

The review archive omits separately downloaded dependencies. Before distributing any binaries, supply the matching source, dependency sources and notices alongside them. Include the matching voice kit sources if distributing that kit.

## Credits

On the TV and in the [web app](using-web-app.md#pages), Settings › System › About shows the version, fork and upstream credits, and third-party licences. The TV’s QR code and the web app’s Freetvbox link point to James Furey’s original project. “API reference on this box” opens the [HTTP API](http-api.md) page on the box.

The music in the desktop installer is “Local Forecast – Elevator” by Kevin MacLeod (incompetech.com), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
