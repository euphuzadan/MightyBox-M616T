# Optional tuner relay

> **MightyBox RC3 is a [source preview](preview.md).** This page describes the routing code and checks for a test environment. Sixteen simultaneous streams have not been verified on this revision. Keep guest sharing on a trusted home network. Allowed clients can use it without a password.

Tuner sharing starts off. When enabled without `/tmp/sda1/freetvbox/relay-routes.conf`, it routes streams locally and uses the selected count of 1–4. Only guest tuner requests use the routes file. The relay does not install a second TVHeadend instance or add physical tuners.

## Migrating a routes file

Existing valid mappings keep working. Earlier builds promoted counts of 2–4 to 16 whenever a file was readable. This build keeps the selected count unless you put `slots=16` before all routes, include at least one secondary route and select 2–4 in sharing settings. A setting of 1 allows at most one stream. Local and secondary streams share the limit with live playback in the web app, which takes priority and can displace the newest guest.

Configure a secondary TVHeadend on loopback port 19981 before using remote routes. Replace the example labels below with exact multiplex labels from each server.

```text
slots=16
Primary multiplex A|Secondary multiplex A
Primary multiplex B|local
```

Use one route per primary multiplex. The reserved target `local` keeps that multiplex on the primary server. Blank lines and lines starting with `#` are ignored. Spaces are significant. Use at most 64 routes and 127 bytes per label, with no embedded pipe characters. Save a complete file beside the destination and rename it into place. Remove the header to keep routing at the selected count. Move the file aside to restore local routing for new requests.

## Checking playback

With sharing enabled, check `/discover.json` from an allowed client and play a channel from each multiplex. The advertised count is a configured limit. Discovery does not check secondary availability or actual tuner capacity.

For allowed clients, an empty, unreadable or malformed file, duplicate source labels or an expansion request with only local routes produces HTTP 503. The route is chosen once when playback starts. During playback, the relay rechecks guest access and the current stream limit about every 10 seconds. Disabling sharing, lowering the count or introducing an invalid file can stop existing streams.

With routes configured, the relay requests up to 1,000 services from each server it needs and rejects incomplete results. A channel must match exactly one primary service, and that service must belong to the `Freetvbox` network. A secondary route must identify one service by target multiplex and matching service ID, with a 32-character lowercase hexadecimal UUID. Missing or ambiguous matches and secondary failures block the affected stream without silently consuming a local tuner.
