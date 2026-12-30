---
title: Radio and streams
description: Listen to the radio on your TV, and add internet radio stations and TV streams of your own.
---

# Radio and streams

Listen to the radio on your TV, and add internet radio stations and free TV streams from anywhere in the world.

## Radio

The stations from your aerial are under Radio in the menu. Choose one and press OK. The Guide tab beside it shows what's on.

![The Live radio list with a station on now and next.](/screens/radio-list.png)

After a couple of minutes the screen dims, and later it goes black. That's on purpose, because a still picture can mark some screens, and the sound carries on. Press any button to see what's playing. To change when that happens, or stop it, go to Settings › Channels › Radio › Radio screen.

You can't pause or record the radio.

Internet stations can come from any country, so you can listen to New Zealand, Norway or New York as easily as your local station. There are [some to start with](#stream-sources) further down. If the box can play the stream as MP3, AAC or `.m3u8`, it goes under Radio with the rest.

## TV streams

TV streams you add show up in Live TV after your regular channels, with a globe beside the name. Change to them like any other channel. They can come from anywhere in the world too, but a lot of them only play in their own country. If one is blocked here, the TV says "The site refused access. The stream may play only in its own country".

The box plays addresses that end in `.m3u8`, and addresses that lead on to one. The picture can be up to Full HD (1080p).

These don't play:

- Streams that are copy protected, as many commercial channels are.
- Addresses that end in `.mpd`.
- The page you watch on, such as a YouTube link or the channel's website.

Two more things to know before you add one:

- **PIN:** while [parental controls](/parental-controls) are on, every TV stream needs the PIN, because it has no rating.
- **Data:** TV uses about 1 to 4&nbsp;GB of your internet data an hour.

There are no TV channels on the list below, because very few of them publish an address for other players. If you have a favourite, look on its website for "ways to watch", "VLC" or "m3u8". Stay away from TV playlists on websites you don't know. They often include channels that the owner hasn't agreed to share.

## Add a stream

You add radio stations and TV streams from your phone or computer.

> [!IMPORTANT]<br>
> Add only streams that their owner offers free to the public. None come with Freetvbox.

1. In the [web app](/using-web-app), open Settings › Channels › Your streams and choose Add a stream.
2. Paste the address of the stream and choose Check.
3. Change the name if you like, or add a logo.
4. Choose Add to Radio or Add to Live TV.

If it doesn't work, the web app tells you why. See [what each message means](#messages).

Some sites give the real stream a new address every few minutes and keep one address that leads to it. Add the address that stays the same.

### Add from a playlist

A playlist file (`.m3u` or `.pls`) can hold a lot of streams. Choose Add a stream, then Choose a playlist file. If the playlist is online, paste its address and choose Check. Once the box has checked them, tick the ones you want.

## Change or delete a stream

In the web app, choose a stream from the list to change its name, logo or address, or to delete it. Drag the streams to put them in the order you want.

## Messages {#messages}

If a stream won't play, the web app shows one of these when you check it, and the TV shows it when you open the channel. The TV tries again every minute, so a stream that's only off for a while comes back by itself.

| Message                                                              | What it means and what to do                                                                                                                                    |
| -------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| There is no response from this address                               | Check the address for a typing mistake, and check that your internet works. The site may also be down.                                                          |
| The site took too long to answer                                     | The site is slow or very far away. Try again later.                                                                                                             |
| The stream stopped                                                   | It played, then the site cut it off a few times in a row. Try again later.                                                                                      |
| The site has a fault                                                 | Something is broken on their side. Try again later.                                                                                                             |
| There is no stream at this address                                   | The address is wrong or old, or the channel is only on at certain times. Look for a new one on its website.                                                     |
| The site refused access. The stream may play only in its own country | The usual reason is that it's blocked outside its own country, and you can't change that. An old address can cause it too, so look for a new one.               |
| This address has expired                                             | Some addresses only work for a few minutes or hours. Look for one that stays the same.                                                                          |
| This address redirects too many times                                | The address sends the box around in circles. Look for another one.                                                                                              |
| The security certificate of the site isn't valid                     | The box can't confirm that it's the right site. Only the site's owner can fix that.                                                                             |
| This address is too long                                             | Look for a shorter one on the website.                                                                                                                          |
| DASH streams (`.mpd`) can't play                                     | Look for an address that ends in `.m3u8`.                                                                                                                       |
| The key to this stream is missing or wrong                           | The address may be old, or the stream only plays in the channel's own app. Look for another address on its website.                                             |
| This stream is copy protected, so it can't play                      | It only plays in the channel's own app or website.                                                                                                              |
| This address opens a web page, not a stream                          | You've copied the website instead of the stream. Look there for "other players" or "ways to listen", and for an address that ends in `.mp3`, `.aac` or `.m3u8`. |
| This address leads to a device at home                               | Streams have to come from the internet. For videos and music at home, see [Your media](/your-media).                                                            |
| The box can't make a secure connection yet                           | The box has only just started. Try again in a minute.                                                                                                           |
| The box can't play what is at this address                           | It isn't a stream, or it's a kind that the box can't play. Look for another address on the website.                                                             |
| This stream has no picture or sound                                  | The channel may be off air. Try again later.                                                                                                                    |
| The picture of this stream is larger than Full HD, so it can't play  | Look for a smaller version of the same channel.                                                                                                                 |
| The box can't play this kind of video                                | The channel may have another address that works.                                                                                                                |
| The box can't play this kind of sound                                | The station may have another address that works, such as MP3 or AAC.                                                                                            |

## Stream sources

Here are some stations to start with. Copy the address from a card and add it as above. If you get a list for one station, tick only one, because they're usually all the same.

They all played in Australia when we tested them in December 2026. For others, search the web for the name of the station and "stream address". To find a community station near you, try [Find a Station](https://www.cbaa.org.au/community-broadcasting/find-station) from the Community Broadcasting Association of Australia.

### Australia and New Zealand

<!-- source cards -->

#### triple j

![Drawing of a crowd with raised arms in front of an outdoor stage.](./sources/triplej.svg)

New music and Australian artists. This is the NSW stream.

- From: ABC, Sydney
- Format: AAC, in a `.pls` playlist
- Cost: Free
- Address: <https://www.abc.net.au/res/streaming/audio/mp3/triplej.pls>
- Page: <https://www.abc.net.au/listen/radio>

#### ABC local radio

![Drawing of a kitchen radio and a cup of tea on a table.](./sources/abc-local.svg)

News, talk and sport for your city.

- From: ABC, eight capital cities
- Format: AAC, in a `.pls` playlist
- Cost: Free
- Address by city:
  - Adelaide: <https://www.abc.net.au/res/streaming/audio/mp3/local_adelaide.pls>
  - Brisbane: <https://www.abc.net.au/res/streaming/audio/mp3/local_brisbane.pls>
  - Canberra: <https://www.abc.net.au/res/streaming/audio/mp3/local_canberra.pls>
  - Darwin: <https://www.abc.net.au/res/streaming/audio/mp3/local_darwin.pls>
  - Hobart: <https://www.abc.net.au/res/streaming/audio/mp3/local_hobart.pls>
  - Melbourne: <https://www.abc.net.au/res/streaming/audio/mp3/local_melbourne.pls>
  - Perth: <https://www.abc.net.au/res/streaming/audio/mp3/local_perth.pls>
  - Sydney: <https://www.abc.net.au/res/streaming/audio/mp3/local_sydney.pls>
- Page: <https://www.abc.net.au/listen/radio>

#### Triple R

![Drawing of a turntable that plays a record.](./sources/triple-r.svg)

Community radio with music and talk.

- From: Melbourne
- Format: AAC, 128 kbps, in an `.m3u` playlist
- Cost: Free
- Address: <https://ondemand.rrr.org.au/stream/ws-hq.m3u>
- Page: <https://www.rrr.org.au/streaming-apps>

#### PBS 106.7FM

![Drawing of shelves full of records, with one record half out of its sleeve.](./sources/pbs.svg)

Community radio with music of many styles.

- From: Melbourne
- Format: AAC, in an `.m3u8` playlist
- Cost: Free
- Address: <https://playerservices.streamtheworld.com/api/livestream-redirect/3PBS_FMAACMAX.m3u8>
- Page: <https://www.pbsfm.org.au/news/how-listen-pbs>

#### 3CR

![Drawing of a studio microphone with speech bubbles in three colours.](./sources/3cr.svg)

Community radio with talk, music and programmes in 13 languages.

- From: Melbourne
- Format: MP3, 96 kbps
- Cost: Free
- Address: <https://playerservices.streamtheworld.com/api/livestream-redirect/3CR.mp3>
- Page: <https://www.3cr.org.au/streaming>

#### RNZ

![Drawing of a radio on a hill with a long cloud above it.](./sources/rnz.svg)

News and talk on RNZ National, and classical music on RNZ Concert.

- From: Radio New Zealand, Wellington
- Format: MP3, 64 kbps
- Cost: Free
- Address by station:
  - National: <http://radionz-ice.streamguys.com/national.mp3>
  - Concert: <http://radionz-ice.streamguys.com/concert.mp3>
- Page: <https://www.rnz.co.nz/listen/amfm>

<!-- end of source cards -->

### Europe

<!-- source cards -->

#### NRK

![Drawing of a red cabin beside a fjord, under green northern lights.](./sources/nrk.svg)

The Norwegian public broadcaster, with talk in Norwegian. Klassisk and Jazz are mostly music.

- From: NRK, Oslo
- Format: MP3, 192 kbps
- Cost: Free, for personal use only
- Address by station:
  - P1: <https://lyd.nrk.no/icecast/mp3/high/s0w7hwn47m/p1>
  - Klassisk: <https://lyd.nrk.no/icecast/mp3/high/s0w7hwn47m/klassisk>
  - Jazz: <https://lyd.nrk.no/icecast/mp3/high/s0w7hwn47m/jazz>
- Page: <https://lyd.nrk.no/>

#### VRT

![Drawing of a row of tall narrow houses with a musical note above the roofs.](./sources/vrt.svg)

The Flemish public broadcaster, in Dutch: news and talk on Radio 1, classical music on Klara, and new music on Studio Brussel.

- From: VRT, Brussels
- Format: MP3
- Cost: Free, for personal use only
- Address by station:
  - Radio 1: <http://icecast.vrtcdn.be/radio1-high.mp3>
  - Klara: <http://icecast.vrtcdn.be/klara-high.mp3>
  - Studio Brussel: <http://icecast.vrtcdn.be/stubru-high.mp3>
- Page: <https://www.vrt.be/nl/ons-aanbod/streamingslinks-radio>

#### Radio Swiss

![Drawing of a saxophone in front of a snowy mountain.](./sources/radio-swiss.svg)

Jazz or classical music all day, with hardly any talk.

- From: SRG SSR, Switzerland
- Format: MP3, 128 kbps
- Cost: Free
- Address by station:
  - Jazz: <https://stream.srg-ssr.ch/srgssr/rsj/mp3/128>
  - Classic: <https://stream.srg-ssr.ch/srgssr/rsc_de/mp3/128>
- Page: <https://www.radioswissjazz.ch/de/empfang/internet>

<!-- end of source cards -->

### United States

<!-- source cards -->

#### SomaFM

![Drawing of a long bridge over a bay, where the cables are bars of sound.](./sources/somafm.svg)

More than 30 music channels with no ads. The page lists them all.

- From: San Francisco
- Format: AAC, 128 kbps, in a `.pls` playlist
- Cost: Free, for personal use only
- Address by channel:
  - Groove Salad: <https://somafm.com/groovesalad130.pls>
  - Drone Zone: <https://somafm.com/dronezone130.pls>
  - Indie Pop Rocks: <https://somafm.com/indiepop130.pls>
  - Secret Agent: <https://somafm.com/secretagent130.pls>
- Page: <https://somafm.com/listen/>

#### KEXP

![Drawing of a radio mast that wears headphones, in the rain in front of a snowy mountain.](./sources/kexp.svg)

Music radio with live sessions.

- From: Seattle
- Format: AAC, 160 kbps
- Cost: Free
- Address: <https://kexp.streamguys1.com/kexp160.aac>
- Page: <https://kexp.org/streaming-urls/>

#### WFMU

![Drawing of a record on top of two cassettes.](./sources/wfmu.svg)

Community radio where the presenters play whatever they like.

- From: Jersey City
- Format: MP3, 128 kbps
- Cost: Free
- Address: <http://stream0.wfmu.org/freeform-128k>
- Page: <https://www.wfmu.org/ssaudionet.shtml>

#### WBGO

![Drawing of a trumpet with a musical note above it.](./sources/wbgo.svg)

Public radio with jazz day and night.

- From: Newark, near New York
- Format: MP3, 128 kbps
- Cost: Free
- Address: <https://ais-sa8.cdnstream1.com/3629_128.mp3>
- Page: <https://www.wbgo.org/how-to-listen-online>

<!-- end of source cards -->

## Limits

- You can't record, pause or rewind a stream, and it has no programmes in the guide.
- You can add up to 100 streams.
- Radio streams don't need the PIN, unless you block the station.
- A stream has to come from the internet, not from a device on your home network. For those, see [Your media](/your-media).
- [Reset settings](/reset-settings) deletes your streams. A [backup](/backup) keeps them, but not their logos.
