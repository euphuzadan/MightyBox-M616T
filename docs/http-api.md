---
title: MightyBox HTTP API
description: Review the MightyBox web app and daemon APIs, pairing, common calls and errors.
---

# MightyBox HTTP API

> **MightyBox RC3 is a [source preview](preview.md).** Review the examples offline. They illustrate the inherited API and can pair devices, schedule recordings or change settings on a running box. The installer CLI guard does not disable API calls.

The MightyBox [web app](/using-web-app) uses the HTTP API to read the guide, schedule recordings and control the TV. Most calls require a pairing token. Existing clients keep the `X-Freetvbox` header, the `/api/v1` paths and the original settings names.

This checkout includes the OpenAPI 3.1 references in `docs/api/web-app.openapi.yaml` and `docs/api/freetvboxd.openapi.yaml`. A running box serves its own version at `http://<box-ip>/api`. The TV shows that address under Settings › System › Developer › HTTP API.

![The HTTP API page on the TV, with the address of the reference.](/screens/settings-http-api.png)

> [!WARNING]<br>
> The API uses plain HTTP. Anyone who can read traffic on your network can read a token. Keep the box on a trusted network, never forward its ports and keep tokens out of source files, reports and shared logs.

## First script

This finds the next showing of a title and offers to record it. It needs Python 3 and nothing else.

1. Save it as `record_next.py`, with the address of your box in the `BOX` line.
2. Run `python3 record_next.py grand designs`.
3. The first time, a six-digit code shows on the TV. Type it in the terminal. If you use the [Settings lock](/parental-controls#settings-lock), type your PIN on the TV first.

```python
import json
import pathlib
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

BOX = "http://YOUR_BOX_ADDRESS"
TOKEN_FILE = pathlib.Path.home() / ".freetvbox-token"

def main():
    title = " ".join(sys.argv[1:]) or "news"
    token = read_token()
    guide = call("GET", "/guide/search?q=" + urllib.parse.quote(title), token)
    names = {channel["uuid"]: channel["name"] for channel in guide["channels"]}
    showings = [event for event in guide["events"] if event["start"] > time.time()]
    if not showings:
        sys.exit(f"No showing of {title!r} in the guide.")
    first = showings[0]
    starts = time.strftime("%a %d %b, %H:%M", time.localtime(first["start"]))
    print(f"{first['title']} on {names.get(first['channel'], '?')}, {starts}")
    if input("Record it? (y/n) ").strip().lower() == "y":
        print(call("POST", f"/guide/events/{first['id']}/record", token)["result"])

def read_token():
    if TOKEN_FILE.exists():
        return TOKEN_FILE.read_text().strip()
    call("POST", "/pair/start")
    pin = input("Type the code on the TV: ").strip()
    token = call("POST", "/pair", body={"pin": pin, "name": "record_next.py"})["token"]
    TOKEN_FILE.touch(mode=0o600)
    TOKEN_FILE.write_text(token)
    return token

def call(method, path, token=None, body=None):
    headers = {"Content-Type": "application/json"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    else:
        headers["X-Freetvbox"] = "1"
    data = json.dumps(body).encode() if body is not None else None
    request = urllib.request.Request(BOX + "/api/v1" + path, data, headers, method=method)
    try:
        with urllib.request.urlopen(request, timeout=20) as reply:
            return json.load(reply)
    except urllib.error.HTTPError as error:
        sys.exit(f"{error.code}: {json.load(error)['error']}")

main()
```

You'll see something like this:

```text
Grand Designs on ABC TV, Thu 24 Dec, 20:30
Record it? (y/n) y
Recording scheduled
```

The script saves a plaintext token in `.freetvbox-token` in your home folder. Keep this file private. The example assumes one box per file.

## Get a token

To pair without that script, ask for a code, read it on the TV, and swap it for a token. The code works once and lasts two minutes.

```sh
BOX=http://<box-ip>
curl -X POST -H "X-Freetvbox: 1" $BOX/api/v1/pair/start
curl -X POST -H "X-Freetvbox: 1" -H "Content-Type: application/json" \
  -d '{"pin":"123456","name":"my script"}' $BOX/api/v1/pair
```

The inherited [SSH access](/developer-mode) example creates a token directly on the box. This requires root access and changes the stored token list.

```sh
host-shell -c '/tmp/sda1/freetvbox/freetvbox-web --new-token my-script'
```

A script can give up its own token with `POST /api/v1/forget`. If you've lost the token, delete its line from `/host/tmp/sda1/freetvbox/web/tokens.txt` over SSH.

## Common calls

Send the token with every call, and send any body as JSON. These examples use two variables:

```sh
BOX=http://<box-ip>
TOKEN=<token>
```

See what the box is doing:

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/status
```

Search the guide, then record a showing by its `id`:

```sh
curl -H "Authorization: Bearer $TOKEN" "$BOX/api/v1/guide/search?q=news"
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/guide/events/<id>/record
```

List the recordings:

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/recordings
```

Put on channel 2. If the box is in standby, it wakes up first:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"channel":2}' $BOX/api/v1/watch
```

Press a key on the remote:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/keys/guide
```

Set the sleep timer to `30`, `60`, `90` or `120` minutes:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"minutes":60}' $BOX/api/v1/sleep-timer
```

## Power

For scripts, `/power` takes the state you want and does nothing if the box is already there. The Power key toggles between on and standby, so a second press undoes the first.

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"state":"standby"}' $BOX/api/v1/power
```

The TV turns on or off with the box if [TV power](/tv-power) is set up that way. Add `"tv":false` to leave the TV alone.

## Settings

`GET /api/v1/settings` lists the settings by name. Send back only the ones you want to change:

```sh
curl -X PATCH -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"subtitles":true}' $BOX/api/v1/settings
```

If any value is wrong, nothing changes, and the error tells you which values it takes.

MightyBox keeps the saved `auto_update` preference. The [preview update guard](/updates) forces the effective `update.automatic` state to `false`. A manual check reports `no-key` and a stock install request cannot start an update. A [rollback request](/updates#checks-and-rollback) can still replace files and restart the box.

The saved `share_tuner_count` is always 1–4. With [optional relay routes](/relay), `/discover.json` can advertise a limit of 16. That count includes web app playback and does not measure available tuners.

Some settings only change at the TV, and a script gets a `403` for them. For SSH access, that stops a stolen token from opening up the whole box. With Wi-Fi, the resolution, and the remote and Bluetooth set-up, a mistake could leave you with no network, no picture or no remote.

With the [Settings lock](/parental-controls#settings-lock) on, send the PIN before you change a setting, restart the box, pair another device or delete a recording for good:

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"pin":"4821"}' $BOX/api/v1/settings-lock/unlock
```

That lasts until 10 minutes after the last call that needed it. To end it sooner, use `POST /api/v1/settings-lock/relock`. You don't need the PIN for keys, power, the guide, `watch` or setting a recording.

[Parental controls](/parental-controls) have their own route, which takes the PIN with the change:

```sh
curl -X PATCH -H "Authorization: Bearer $TOKEN" -H "Content-Type: application/json" \
  -d '{"pin":"4821","rating_limit":"pg"}' $BOX/api/v1/parental
```

## Errors

An error is JSON with a plain message, such as `{"error":"That programme is already scheduled"}`.

| Status       | What it usually means                                                                               |
| ------------ | --------------------------------------------------------------------------------------------------- |
| `400`        | Something in the call is wrong                                                                      |
| `401`        | No token, or it was removed. Pair again                                                             |
| `403`        | A wrong PIN, locked Settings, a missing `X-Freetvbox` header, or a setting that only the TV changes |
| `404`        | No such call, or the programme or recording is gone                                                 |
| `409`        | Not possible right now, such as a restart during a recording                                        |
| `429`        | Too many wrong codes or PINs. Wait a few minutes                                                    |
| `502`, `503` | Part of the box isn't answering yet. Try again in a few seconds                                     |

## Away from home

The inherited [Away from home](/away-from-home) guide describes access through Tailscale. Remote access has not been verified on this revision. A browser's pairing cookie is tied to the host where it was issued. Keep bearer tokens private wherever you use them.

## Channel list for other apps

An app that takes a playlist and a TV guide by address can use these. They need no token, and work only at home:

| Item           | Address                                  |
| -------------- | ---------------------------------------- |
| Playlist (M3U) | `http://<box-ip>:9981/playlist/channels` |
| Guide (XMLTV)  | `http://<box-ip>:9981/xmltv/channels`    |

IPTV apps are currently untested. To watch in VLC, see [Other screens](/other-screens).

## Port 9990

The MightyBox daemon, `freetvboxd`, has an API on port `9990`. Most routes answer only on the box itself. The following routes also answer on your home network. Some `GET` requests, including tuner tests, change device state.

| Route                | What you get                                                                                                                                                                     |
| -------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `GET /status`        | The version, the tuners, the player and the network                                                                                                                              |
| `GET /signal`        | The strength and quality on each tuner                                                                                                                                           |
| `GET /signal/groups` | The signal and recent errors for each broadcast frequency, with its channels                                                                                                     |
| `GET /lock/<hz>`     | Tunes a free tuner to a frequency, such as `/lock/177500000`, and tells you if it found a signal                                                                                 |
| `GET /apps/tuners`   | What each tuner is doing, for apps such as [Freetvarr](/freetvarr). It needs the login from Settings › Recordings › Share recordings and live TV › Let other apps use recordings |

The full list is on the second tab of `http://<box-ip>/api`.
