# MightyBox HTTP APIs

**MightyBox RC5 is a [source preview](../preview.md).** Review the OpenAPI 3.1 files locally. The examples below describe the inherited protocol. They can change a running box, even though the preview installer CLI refuses device commands. No pairing or network access is needed to review the files.

| File                                                 | Server          | Port   | Reach                                                      |
| ---------------------------------------------------- | --------------- | ------ | ---------------------------------------------------------- |
| [`web-app.openapi.yaml`](web-app.openapi.yaml)       | `freetvbox-web` | `80`   | Pairing token for most calls. Some sharing routes allow guests. |
| [`freetvboxd.openapi.yaml`](freetvboxd.openapi.yaml) | `freetvboxd`    | `9990` | Access depends on the route and the requesting device.          |

## Contents

- [Choose an API](#choose-an-api)
- [Pairing](#pairing)
- [SSH access](#ssh-access)
- [Examples](#examples)
- [Known issues](#known-issues)
- [Linting](#linting)

## Choose an API

The [MightyBox HTTP API guide](../http-api.md) covers pairing, remote control, the guide, recordings and settings. A running box serves its own reference at `http://<box-ip>/api`. The API uses plain HTTP. Keep it on a trusted network and keep tokens out of reports and source control.

The daemon adds video screenshots, tuner lock tests, timeshift and overlay controls. Routes including `/key/`, `/screenshot-video.bmp` and `/developer` accept only requests from the box itself. `/status`, `/signal`, `/network`, `/wifi/scan` and `/lock/` answer on the LAN without a token.

For compatibility, MightyBox retains the `X-Freetvbox` header, the `freetvboxd` product identifier, the `Freetvbox` TVHeadend network and the `freetvbox` menu title setting. The default display name is MightyBox. The [relay](../relay.md) can advertise 16 streams while `share_tuner_count` remains 1–4. The [update guard](../updates.md) keeps automatic software updates off regardless of the saved `auto_update` preference. Rollback can still change the device.

## Pairing

Pair once, then reuse the token.

1. Send `POST /api/v1/pair/start` with the header `X-Freetvbox: 1`. The TV shows a six-digit code for two minutes.
2. Read the code from the TV.
3. Send `POST /api/v1/pair` with the code and the header `X-Freetvbox: 1`. The reply holds the token.
4. Send the token on every later call as `Authorization: Bearer <token>`.

A code works once. After five wrong codes in five minutes, pairing stops for every device until the five minutes end. To remove a token, send `POST /api/v1/forget` with it.

## SSH access

The SSH server runs at startup. **Developer keys are off by default.** The TV setting controls those keys. Existing installer maintenance keys remain active when developer keys are off. Either kind of authorised SSH key gives root access. See the [security notes](../../SECURITY.md).

The inherited developer workflow enables keys at Settings › System › Developer › SSH access on the TV, then registers a public key through `POST /api/v1/developer/keys`. A direct LAN request to a box-only route gets `403` with `Only from the box itself`.

## Examples

These examples use placeholder values. Keep real credentials out of shell history. Requests that schedule or delete recordings change the device.

```sh
BOX=http://<box-ip>
TOKEN=<token from pairing>
```

Read the box status (version, tuners, network, disk).

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/status
```

Press the TV Guide key.

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/keys/guide
```

Take a screenshot of the UI layer.

```sh
curl -H "Authorization: Bearer $TOKEN" -o screen.bmp $BOX/api/v1/screen.bmp
```

List finished recordings. Each entry has a `uuid`.

```sh
curl -H "Authorization: Bearer $TOKEN" $BOX/api/v1/recordings
```

Find a programme in the guide. Each event has an `id`. The `from` and `to` values are Unix timestamps up to 26 hours apart.

```sh
curl -H "Authorization: Bearer $TOKEN" "$BOX/api/v1/guide?from=$(date +%s)&to=$(( $(date +%s) + 7200 ))"
```

Schedule a recording from the guide. Replace `1611` with an event `id`. The reply is `{"result":"Recording scheduled"}`. Use `/record-series` for a series, and `GET /api/v1/scheduled` to list what is set.

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" $BOX/api/v1/guide/events/1611/record
```

Take a screenshot of the video picture. This is a box-only route, so run it on the box through SSH, then copy the file off.

```sh
ssh root@<box-ip> 'curl -s http://127.0.0.1:9990/screenshot-video.bmp' > video.bmp
```

To delete a finished recording, send `DELETE /api/v1/recordings/<uuid>`. To cancel an upcoming one, send `POST /api/v1/scheduled/<uuid>/cancel`.

## Known issues

A later release can change these, so do not rely on them.

| Area                  | Behaviour today                                                                                                                                                                   |
| --------------------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Wrong method          | freetvboxd answers `404` with `GET only` for a wrong method on a known route, where `405` fits.                                                                                   |
| Query strings         | freetvboxd matches the request line with fixed patterns. An extra or reordered parameter returns `404`.                                                                           |
| Side effects on `GET` | `GET` on `/key/`, `/audio/<index>`, `/overlay/`, `/pair/show`, `/pair/hide`, and `/refresh/schedule` changes state.                                                               |
| Clock setting         | `settings.clock` is a string (`"12"` or `"24"`) in freetvboxd `/status`, and a number in the web app guide.                                                                       |
| Signal scale          | `/signal` returns raw `strength` and `quality` (about ten times the percent). `/status` `sensors.signal_percent` and `sensors.quality_percent` return percent.                    |
| Flag types            | Flags are `0` or `1` integers (`standby`, `sensors.tv.connected`, `sensors.disk.passed`) in most places and booleans in `developer`. `sensors.disk.checked` is `-1`, `0`, or `1`. |

## Linting

Run `npx @redocly/cli lint docs/api/web-app.openapi.yaml docs/api/freetvboxd.openapi.yaml` from the repository root. The file `redocly.yaml` in this folder switches off the rule that every operation needs a `4XX` response.
