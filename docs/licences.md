---
title: Licences
description: The Freetvbox licence, the third-party notices, the licences folder on the box, and the source offer.
---

# Licences

Freetvbox is free software under the GNU General Public License version 3 (GPL-3.0). Other projects in Freetvbox keep their own licences.

## Contents

- [Freetvbox licence](#freetvbox-licence)
- [Third-party software](#third-party-software)
- [Licences folder on the box](#licences-folder-on-the-box)
- [Source offer](#source-offer)
- [Credits](#credits)

## Freetvbox licence

The [`LICENSE`](https://github.com/furey/freetvbox/blob/main/LICENSE) file is GPL-3.0 with an additional permission under section 7. The permission lets you link Freetvbox with the proprietary Broadcom NEXUS and Fetch libraries that ship on the Fetch Mighty (for example `libnexus.so`, `libb_os.so` and `libzebra.so`), and distribute Freetvbox together with them. Those libraries do not fall under the GPL because of that linking. The rest of the source stays under the GPL.

Freetvbox is not made by, affiliated with or endorsed by Fetch TV or Telstra.

## Third-party software

[`THIRD-PARTY-NOTICES.md`](https://github.com/furey/freetvbox/blob/main/THIRD-PARTY-NOTICES.md) lists each project that Freetvbox includes or ports, with its copyright holder, licence and licence text:

- The TV app and web app code: LVGL, cJSON, LodePNG, the QR code generator from Project Nayuki, and the Figtree font.
- The emulator cores for [Your games](/games#your-games): FCEUmm, Beetle Supafaust, SameBoy, mGBA, ClownMDEmu, Gearsystem, PCSX ReARMed and Stella 2014.
- Audio and video decoders from FFmpeg, and audio code from BlueZ SBC.
- The SSH client of the installer: ssh2 and the packages that it uses.
- The programs around the installers: Bun in the command-line installer, and Electron in the desktop installer.
- Tailscale and its Go modules, in the program for [Away from home](/away-from-home).
- The recorded notes in the music of the kids menu intros, from the libraries VSCO 2 Community Edition, VCSL and FreePats. They are in the public domain under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The music itself was written for Freetvbox, under GPL-3.0.
- The cover screens and edge backgrounds of the built-in games. They were generated with Google Gemini. Google claims no ownership of them, and they can carry an invisible SynthID watermark. They are licensed under GPL-3.0, the same as the code.
- The video stills that stand for the TV picture in the screenshots. The surfers, the dog and the guitar are from [Mixkit](https://mixkit.co/license/), under its Stock Video Free License. The still behind the subtitle list is from [Sintel](https://www.sintel.org), © copyright Blender Foundation, under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/), cropped and made darker. None of them are from the programmes named in the screenshots.
- The pictures on the cards of [Game sources](/games#game-sources), [Media sources](/your-media#media-sources) and [Stream sources](/your-streams#stream-sources). Most are drawings made for Freetvbox, under GPL-3.0. Five are photos and film stills by other people.

TVHeadend, the recorder, is a separate program under the GPL-3.0. Freetvbox comes with its own build of it, with later fixes from TVHeadend and a few of ours. The box also downloads the TVHeadend package of Alpine Linux during the install, as a spare.

The file also records how each licence combines with the GPL, for example the Mozilla Public License of mGBA and the Affero GPL of ClownMDEmu.

## Licences folder on the box

The box keeps a copy of the licence texts on its hard drive, in `/tmp/sda1/freetvbox/licences`. Freetvbox writes the folder at start-up and rewrites a file when it changes. The folder holds:

| File                                                                        | What it is                                     |
| --------------------------------------------------------------------------- | ---------------------------------------------- |
| `LICENSE`                                                                   | The Freetvbox licence                          |
| `THIRD-PARTY-NOTICES.md`                                                    | The notices of the projects above              |
| `VOICE-KIT-NOTICES.txt`                                                     | The notices of the speech kit for voice search |
| `SOURCE-OFFER.txt`                                                          | The [source offer](#source-offer)              |
| `GPL-3.0.txt`, `GPL-2.0.txt`, `LGPL-2.1.txt`, `AGPL-3.0.txt`, `MPL-2.0.txt` | Full texts of the GNU and Mozilla licences     |
| `Apache-2.0.txt`, `BSD-3-Clause.txt`                                        | Full texts of the Apache and BSD licences      |

To read the folder, turn on [SSH access](/developer-mode) and sign in over SSH. In the SSH shell, the box files sit under `/host`.

## Source offer

Each release of Freetvbox publishes its complete corresponding source with the release on GitHub, at `https://github.com/furey/freetvbox/releases/tag/v<version>`. The source bundle holds the Freetvbox source, the emulator cores at their pinned versions with the Freetvbox change to the Mega Drive core, FFmpeg, LVGL, apk-tools and ca-certificates. It also holds the libraries in `freetvbox-media`: exFAT for FUSE, libfuse, Mbed TLS, zlib and musl. The voice kit release holds the glibc and GCC sources.

For three years from a release, the same source is also available on request. Ask in [Discussions](https://github.com/furey/freetvbox/discussions). `SOURCE-OFFER.txt` in the licences folder holds this offer for the installed version.

## Credits

On the TV, Settings › System › About shows the version, the author, a QR code for Freetvbox on GitHub, and the credits with their licences. In the [web app](/using-web-app#pages), Settings › System › About shows the version, the author, the link to the source and the same credits. The music in the desktop installer is “Local Forecast – Elevator” by Kevin MacLeod (incompetech.com), licensed under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). "API reference on this box" opens the [HTTP API](/http-api) page on the box.
