> [!WARNING]
> This archive describes James Furey’s Freetvbox v1.0.15. Its downloads and instructions are for the original software. See the [MightyBox preview](README.md) for this fork.

<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://furey.github.io/freetvbox/media/freetvbox-logo-dark.gif"/>
    <img src="https://furey.github.io/freetvbox/media/freetvbox-logo-light.gif" alt="Freetvbox" width="400"/>
  </picture>
</p>

<p align="center">
  <strong>Free-to-air TV on your old Fetch box, rebuilt to be quick, simple and free.</strong><br/>
  Freetvbox replaces the software on a Fetch Mighty set-top box. Watch live TV, browse the guide, set up recordings and skip the ad breaks. There's a companion web app with mobile remote, built-in games, parental controls and so much more. No Fetch&nbsp;account required.
</p>

<p align="center">
  <img alt="Licence: GPL-3.0" src="https://img.shields.io/badge/licence-GPL--3.0-f28c28.svg?style=flat-square"/>
  <img alt="Box: Fetch Mighty M616T" src="https://img.shields.io/badge/box-Fetch%20Mighty%20M616T-3ba4ff.svg?style=flat-square"/>
  <a href="https://furey.github.io/freetvbox/"><img alt="Documentation" src="https://img.shields.io/badge/docs-vitepress-3ba4ff.svg?style=flat-square"/></a>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/media/hero.webp" alt="Freetvbox on a TV: Live TV, the TV guide, a recording set, Recordings, Games and voice search" width="800"/>
</p>

<p align="center">
  <a href="https://furey.github.io/freetvbox/"><strong>Read the documentation →</strong></a>
</p>

> [!IMPORTANT]<br>
> Freetvbox only works on the Fetch Mighty (model `M616T`). It's tested on factory version `1.0.1832`, which Service Mode shows as 厂测版本. If yours has another version, the installer checks the box and tries Freetvbox once. If the box can't start it and record TV, it goes back to the Fetch software. On any other box, the installer stops before it changes anything.

## Contents

- [Overview](#overview)
- [Demo](#demo)
- [Screenshots](#screenshots)
- [Prerequisites](#prerequisites)
- [Quick start](#quick-start)
- [Features](#features)
- [Freetvarr](#freetvarr)
- [Uninstall](#uninstall)
- [Developer tools](#developer-tools)
- [Troubleshooting](#troubleshooting)
- [Disclaimer](#disclaimer)
- [Support](#support)
- [Licence](#licence)

## Overview

Freetvbox is free software that turns a Fetch Mighty into a free-to-air TV box and recorder. It replaces the Fetch software, so you don't need a Fetch account or a subscription, and it works with the Fetch remote you already have. It's built for speed, with none of the old clutter.

You can change your mind, too. Your Fetch recordings and the Fetch software both stay on the box, so you can [go back to Fetch](#uninstall).

> [!TIP]<br>
> Not sure if the box is yours to change? Read [Is my box mine to change?](https://furey.github.io/freetvbox/faq#is-my-box-mine-to-change) before you install.

## Demo

Watch [what it does in three minutes](https://furey.github.io/freetvbox/overview), or the [full walkthrough](https://furey.github.io/freetvbox/using).

Prefer to read? The [guide](https://furey.github.io/freetvbox/overview) is on the website, and there's a [PDF](https://furey.github.io/freetvbox/freetvbox-guide.pdf) to print or keep.

## Screenshots

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/home.png" alt="The Freetvbox menu with Live TV, Guide, Recordings, Radio, Games, Kids and Settings" width="100%"/>
  <br/><em>Menu</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/live-tv.png" alt="The Live TV channel list with the programme on now and next" width="100%"/>
  <br/><em>Live TV</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/guide.png" alt="The TV guide grid with channels down the side and times across the top" width="100%"/>
  <br/><em>TV guide</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/guide-details.png" alt="The details of a programme with Record, Record series and Remind me" width="100%"/>
  <br/><em>Programme details</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/recordings.png" alt="The Recordings tab with a recording in progress and series folders" width="100%"/>
  <br/><em>Recordings</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/radio-list.png" alt="The Live radio list with a station on now and next" width="100%"/>
  <br/><em>Radio</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/voice-results.png" alt="Voice search results for a programme in the guide and in recordings" width="100%"/>
  <br/><em>Voice search</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/game-strip.webp" alt="The built-in games in play: Snake, Tennis, Bricks, Runner, Mini golf and Racer" width="100%"/>
  <br/><em>Built-in games</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/settings.png" alt="The Settings groups" width="100%"/>
  <br/><em>Settings</em>
</p>

<p align="center">
  <img src="https://furey.github.io/freetvbox/screens/web-remote.png" alt="The Remote page of the web app on a phone" width="32%"/>
  <img src="https://furey.github.io/freetvbox/screens/web-guide.png" alt="The Guide page of the web app on a phone" width="32%"/>
  <img src="https://furey.github.io/freetvbox/screens/web-status.png" alt="The Status page of the web app settings on a phone" width="32%"/>
  <br/><em>Web app on a phone: Remote, Guide and Status</em>
</p>

## Prerequisites

- A Fetch Mighty (`M616T`) that [belongs to you](https://furey.github.io/freetvbox/faq#is-my-box-mine-to-change), with its hard drive inside and at least 4&nbsp;GB free.
- A closed Fetch account. Paused or suspended [isn't enough](https://furey.github.io/freetvbox/faq#does-my-fetch-account-have-to-be-closed).
- The Fetch remote.
- A TV with HDMI, and the aerial cable that the Fetch box used. You can also [install without an aerial](https://furey.github.io/freetvbox/install#no-aerial).
- A network cable from the box to your router. If the box was on Wi-Fi, you only need the cable during the install.
- A Mac, Windows PC or Linux PC on the same network, with an internet connection for about 160&nbsp;MB of downloads as well as the installer.

## Quick start

Installer links and setup steps are omitted from this archive. See the [original documentation](https://github.com/furey/freetvbox/blob/v1.0.15/README.md) for Freetvbox.

## Features

Freetvbox does the free-to-air jobs of the old Fetch software, and a fair bit more. There are no streaming apps, movie store or multiroom.

On the TV:

- Watch [live TV](https://furey.github.io/freetvbox/live-tv) with pause and rewind, and keep an eye on a second channel in the corner of the screen.
- See what's on this week in the [TV guide](https://furey.github.io/freetvbox/tv-guide), or go back to see what you missed. It comes in through the aerial, so it doesn't need the internet.
- [Record](https://furey.github.io/freetvbox/recordings) one show or the whole series on up to four tuners, and let the box detect the ad breaks.
- Add [internet radio and TV streams](https://furey.github.io/freetvbox/your-streams) next to the regular channels.
- Play [videos, music and photos](https://furey.github.io/freetvbox/your-media) from a USB stick or a computer at home (DLNA).
- Say what you want to watch with the [Fetch Bluetooth remote](https://furey.github.io/freetvbox/search-and-voice).
- Play the [built-in games](https://furey.github.io/freetvbox/games), or add your own console games.
- Set up a [kids menu](https://furey.github.io/freetvbox/kids) with only what you pick, and [parental controls](https://furey.github.io/freetvbox/parental-controls) with a PIN.

On your phone and other screens:

- Use the [web app](https://furey.github.io/freetvbox/using-web-app) as a remote, to set recordings and to change settings.
- Take it with you with [Away from home](https://furey.github.io/freetvbox/away-from-home), which connects through [Tailscale](https://tailscale.com).
- Watch recordings and live TV on [another TV, phone or computer](https://furey.github.io/freetvbox/other-screens).

The box [updates itself](https://furey.github.io/freetvbox/updates) while nobody's using it, and goes back to the previous version if the new one doesn't start.

If you like to tinker, there are [developer tools](https://furey.github.io/freetvbox/developer-tools) as well: an [MCP server](https://furey.github.io/freetvbox/mcp-server) for AI apps such as Claude, an [HTTP API](https://furey.github.io/freetvbox/http-api) and [SSH access](https://furey.github.io/freetvbox/developer-mode). The box has the full API reference at `http://<box-address>/api`, and the OpenAPI files are in [`docs/api`](docs/api/README.md).

## Freetvarr

[Freetvarr](https://github.com/furey/freetvarr) is my other TV project. It runs on a home server and records free-to-air TV into a media library for Plex, Jellyfin or Kodi. It can use a Freetvbox as its tuner and recorder, with or without a TV attached. See [Use with Freetvarr](https://furey.github.io/freetvbox/freetvarr).

## Uninstall

There is no supported MightyBox uninstaller in this preview.

## Developer tools

An AI app, a script or a terminal can use the box too, with the [MCP server](https://furey.github.io/freetvbox/mcp-server), the [HTTP API](https://furey.github.io/freetvbox/http-api) and [SSH access](https://furey.github.io/freetvbox/developer-mode). To build Freetvbox yourself, see [Building and deploying](https://furey.github.io/freetvbox/building).

## Troubleshooting

For MightyBox, refer to the [fork](README.md).

## Disclaimer

Freetvbox:

- Is licensed under [GPL-3.0](./LICENSE), with a permission to link with the vendor libraries on the box.
- Is not affiliated with or endorsed by Fetch TV, Telstra, Freeview or any broadcaster.
- Receives only unencrypted free-to-air broadcasts from the aerial. It can't open pay TV or copy protected streams.
- Comes with no console games. Add only games you have the right to play.
- Changes the software on your box, which may breach the terms of a Fetch or Telstra service. You install it by your own choice.
- Shows sample programme titles in its screenshots for demonstration only.
- Is written with the help of AI and has no warranty. Use it at your own risk.

Fetch and Telstra are trade marks of their owners.

## Support

Direct MightyBox questions to the [MightyBox project](README.md).

## Licence

GPL-3.0, with an additional permission to link the program with the proprietary Broadcom NEXUS and Fetch libraries that ship on the set-top box. See [LICENSE](LICENSE).
