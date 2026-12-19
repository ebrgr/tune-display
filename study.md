# Study: 64x64 LED cover display fed by TuneTrail

Research done on 17–18 December 2026, translated and condensed from the TuneTrail
study notes. Where a later finding replaced an earlier one, only the later is kept.

## 1. Idea

When a track starts, TuneTrail shows its cover on a LED panel. The firmware lives
in this repository; TuneTrail is the music history server
(<https://github.com/ebrgr/TuneTrail>).

## 2. The Tuneshine ecosystem

Sources: tuneshine.rocks, links.tuneshine.rocks/help, the device's `openapi.json`
1.0.1 and 1.0.4 (pasted in `FoxxMD/multi-scrobbler` issue 505), a real `/state`
from firmware 2.7.4, `daviidpaark/tuneshine-navidrome`, `tuneshine-hub`,
`tuneshine-windows`, `actoraine/TuneshineWeb`, and an interview with the creator
(<https://turbek.com/blog/2026/05/20/tobias-butler-tuneshine/>).

### Local API

- Plain HTTP on port 80, no authentication declared, mDNS `_tuneshine._tcp`,
  2.4 GHz Wi-Fi.
- `GET /health`, `GET /openapi.json`, `GET /state`, `POST`/`DELETE /image`,
  `POST /brightness` (`active`, `idle`, 1–100), `GET`/`HEAD /artwork`.
- `POST /image` multipart: `image` (64x64 WebP up to 768 kB, animation allowed)
  and `metadata` (JSON).
- `POST /image` JSON: `imageUrl` (the spec says `http://` only; PNG, JPEG or
  WebP), `timeoutMs`, `animation`, `contentType` and the metadata fields.
- Metadata: `trackName`, `artistName`, `albumName`, `serviceName`,
  `subServiceName`, `itemId`, `serviceIconUrl`, `zoneName`, `accountName`,
  `accountId`, `idle`, `overridable`.
- 1.0.4 adds `mode`, `createdAt`, `roon`, `wiim`, `wifi` to the state, and routes
  for name, diagnostics, effects, preserving artwork, and the destructive
  `DELETE /wifi` and `DELETE /state`.
- There is no proprietary image format: clients send ordinary WebP bytes.

### Cloud mode

- The device connects out to the Tuneshine server; in the spec, `imageSource:
  remote` is the image received over a **WebSocket**. No port forwarding.
- The firmware only displays images; "what is playing" lives on the server, so
  features ship without firmware updates.
- A real device showed `mode: cloud` with `imageSource: local`: both work at
  once. An active image beats an idle one, whatever its source.
- `mode` and `imageSource` are different fields.
- That device reported an `https://` `imageUrl` in local metadata. A client may
  send the URL only as metadata next to an uploaded file (multi-scrobbler does).

### Clients

- Navidrome plugin, Direct to Device: asks for a 64 px cover, centre-crops,
  sends lossless WebP, sends `DELETE` 5 s after pause or stop. It sends no
  duration. Needs Navidrome 0.62 or newer.
- multi-scrobbler: uploads near-lossless WebP with metadata.
- Tuneshine Hub: a relay on the home network that pushes to the device; not
  needed here.
- TuneshineWeb builds its UI from the device's `/openapi.json`.

## 3. What this firmware implements

The local API above, with these differences: 256 KB limit (upload and download),
`imageUrl` over `http://` only and up to 1000 px, no transitions or effects,
brightness capped at 50, requests from other web origins refused. Extension:
metadata may carry `duration` in seconds, and the image is removed `duration` +
5 s after it arrives. Images without a duration expire after 15 minutes
(configurable, 0 = never). The image API has no password; the settings
page and firmware updates have one since 0.3.0.

### Animation size

256 KB holds roughly 120 to 450 frames of 64x64, depending on how much changes
between frames (measured: 0.6 to 2.0 KB per frame at quality 80). A static
lossy cover averaged 1.8 KB.

### Pioneer `.lkd` animations

Source of the format: `youxufkhan/carozerra` (MIT code; the clips look like
Pioneer artwork, so none are stored here). Gzip + tar + one BMP of stacked
frames: 256x64 (60 frames), 192x48 colour (150) or 128x33 (149), about 60 ms per
frame. `scripts/lkd_to_webp.py` keeps the centre square.

## 4. Hardware results

- Matrix Portal S3: 8 MB flash (2 MB per app partition), 2 MB PSRAM.
- Firmware 0.2.1 uses 55 % of the app partition and 34 % of static RAM.
- Verified: colour depth and no visible flicker with the DMA driver, image by
  HTTP, animations, URL downloads, size limits, idle brightness, OTA update.
- Wi-Fi was slow once (1–2 s ping, packet loss) and recovered; cause unknown.
  Showing signal strength in `/state` would help diagnose it.

## 5. TuneTrail side

- TuneTrail already handles `playing_now`: it resolves the track, keeps it in
  memory per profile for the track's duration (10 min if unknown), and pushes
  web updates. Navidrome sends it (confirmed with 0.65.0).
- Sources that scrobble straight to ListenBrainz (e.g. Spotify) never reach
  TuneTrail, so neither mode can show them.
- TuneTrail cannot know about pause or stop from `playing_now`; duration is the
  only signal.
- `/images` accepts a public profile or a session cookie, not an API key.

### Two modes

- **Local (push):** whoever has the cover sends `POST /image`. Same network only.
  Works today with the Navidrome plugin.
- **Cloud (pull):** the panel asks TuneTrail. Works from anywhere, outbound only.

Both fit in one firmware: the local API stays on; the cloud poller is enabled by
a server address. Local images take priority, then the cloud image, then the clock.

### Owner's decisions

- Public profile: no key. Private profile: the profile's existing API key. No new
  access setting in TuneTrail's `conf.toml`. Note that such a key can also submit
  and delete listens, and the panel stores it unencrypted: use a dedicated key.
- No database schema change without explicit approval.
- Panel settings for cloud mode: server, profile, token, interval.

### Pull contract (ISSUE-389, TuneTrail 0.0.233)

- `GET /apis/tunetrail/v1/display?user=<profile>&since=<token>`: `204` when the
  token is current, otherwise `token`, `playing`, `trackName`, `artistName`,
  `albumName`, `duration` (seconds), `startedAt` (Unix), `imageUrl`. Empty fields
  are omitted.
- `imageUrl` is a relative path to the 64x64 WebP and names the image. `404` when
  there is no cover (never an SVG placeholder).
- Public profile: no key. Private: `Authorization: Token <key>`; every refusal is
  the same `404`.
- Both routes share 30 requests per 10 s per IP. Poll every 5 s.
- Every new `playing_now`, even for the same track, changes the token: compare
  `imageUrl` to avoid downloading the cover again.
- A cover added in the middle of a track appears only at the next token change.
- Server-Sent Events: `/display/events`, same access and JSON, `event: track`, a
  ping every 25 s, closed every 5 minutes; 4 streams per IP, 16 in total.

### TuneTrail issues

- ISSUE-389 (GitHub #36): the pull route. Published in 0.0.233.
- ISSUE-392 (GitHub #39): Server-Sent Events (`/display/events`). Published in 0.0.234.
- ISSUE-390 (GitHub #37): TuneTrail pushes the cover to a local display,
  configured per profile (preferably in `conf.toml`). Not started. Do not enable
  it together with the Navidrome plugin.

## 6. Open points

- Cloud mode (firmware 0.3.0) works on the panel over `http://` with test
  tracks. Navidrome playback through TuneTrail is not yet verified (the Navidrome
  plugin, local, was what showed its covers). TuneTrail ends `playing_now` after the track
  duration from its catalog. HTTPS is untested and
  needs internal RAM alongside the DMA buffers; measure it (`/state`, `memory`).
- The owner later asked for a password on the settings page and firmware update.
- Test the Wi-Fi setup mode.
- Idle images (`idle`, `overridable`) and transitions are only partly covered.
