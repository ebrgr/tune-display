# tune-display

Album covers on a 64x64 HUB75 LED panel driven by an Adafruit Matrix Portal S3.
The HTTP API follows a subset of the Tuneshine local API, so clients written for
it can send covers here. This project is not affiliated with Tuneshine.

**Status:** firmware 0.2.1 runs on a Matrix Portal S3 with a 64x64 panel. The
Wi-Fi setup mode is not tested yet. See `study.md` for research and decisions.

On macOS, resolving the `.local` name can add about 5 s to each request. Use the
IP address in clients.

## Hardware

- Adafruit Matrix Portal S3 and a 64x64 HUB75 panel.
- Some 64-row panels need the **address E jumper** on the board soldered
  (Adafruit's guide). The panel used here worked without it.
- Power: USB may not be enough for the panel. Use a 2 A or better supply, or a
  separate 5 V supply for the matrix. Keep the brightness low.

## Build and upload

```sh
brew install platformio
./scripts/fetch_libwebp.sh
pio run                                          # build
pio run -t upload                                # upload over USB-C
pio device monitor                               # serial console
```

If the upload does not start, hold BOOT, press and release RESET, then release
BOOT, and run `pio run -e matrixportal_s3_rom -t upload` (no automatic reset,
no esptool stub), then tap RESET. The serial console prints the panel address.

### Upload through the USB drive

Double-tap RESET while the NeoPixel is purple; the `MATRXS3BOOT` drive appears.

```sh
pio run
./scripts/make_uf2.py .pio/build/matrixportal_s3/firmware.bin firmware.uf2
cp firmware.uf2 /Volumes/MATRXS3BOOT/
```

## Idle screen

At boot the panel shows the TuneTrail icon, then a 24-hour clock (HH:MM) from
network time, updated every minute. A received image replaces the clock, and the
clock returns when the image is cleared. Time zone and colour are in
the settings page.

## Configuration

Open `http://tunedisplay.local/` (or the panel's IP address) for Wi-Fi, host
name, static address, brightness, rotation, clock colour, time zone and boot
icon time. Values are kept in flash and survive updates.

**First setup:** without a reachable network the panel creates the open network
`tunedisplay-setup`; join it and open `http://192.168.4.1/`. Holding BOOT for
three seconds while running starts this mode on purpose.

**Update without USB:** build with `pio run`, then send
`.pio/build/matrixportal_s3/firmware.bin` on the same page, or:

```sh
curl --digest -u admin -F firmware=@.pio/build/matrixportal_s3/firmware.bin http://<ip>/update
```

The page and firmware updates are protected by a password (see [Password](#password)).

## Tuneshine compatibility

Served: `/health`, `/openapi.json`, `/state`, `POST`/`DELETE /image` (WebP
upload, static or animated, up to 256 KB; `imageUrl` over http:// for WebP,
PNG or JPEG up to 1000 px), `/brightness` (`active`, `idle`; capped at 50) and
`GET`/`HEAD /artwork`; mDNS `_tuneshine._tcp`.

Differences: metadata may carry `duration` (seconds); images without it expire
after a configurable time; browser requests from other origins are refused; no
transitions, effects or cloud source yet.

After updating, run `./scripts/fetch_libwebp.sh` once more (animation support).

## Pioneer .lkd animations

`scripts/lkd_to_webp.py clip.lkd -o out` turns a car-stereo animation into a
64x64 animated WebP (centre square, needs ImageMagick). The clips are not part
of this repository.

## API

| Method and path | Behaviour |
| --- | --- |
| `GET /health` | `{"status":"alive"}` |
| `GET /state` | device state and current metadata |
| `POST /image` | multipart `image` (64x64 WebP, up to 256 KB) and `metadata`, or JSON with `imageUrl` |
| `DELETE /image` | clears the panel |
| `POST /brightness` | JSON `active` and/or `idle` (1..100), capped by `MAX_BRIGHTNESS` |
| `GET /artwork` | the current WebP, or 404 |

### Metadata and auto clear

```json
{"trackName": "Track", "artistName": "Artist", "albumName": "Album", "duration": 215}
```

`duration` is the track length in **seconds**. It is an extension of this
project: the panel is cleared `duration` + `CLEAR_GRACE_SECONDS` after the image
arrives. Without it the image stays until `DELETE /image`. Each new image
restarts or cancels the timer. Pause and seek are not known to the panel.

There is no authentication. Use it only on a trusted local network.

```sh
./scripts/send_test_image.py tunedisplay.local cover.webp 30   # clears after about 35 s
```

## Password

The settings page and firmware updates ask for a password (user `admin`),
chosen the first time the page is opened: do that right after installing. The
image API has no password. To recover a forgotten one, hold BOOT for 3 seconds,
join `tunedisplay-setup` and set a new one. Browsers use Digest authentication;
from a shell, add `--digest -u admin` to the update command (without `--digest`
the password travels in clear text).

## Cloud mode (TuneTrail)

On the settings page enter the server, the profile and, for a private profile,
an API key. **Create a key just for the panel:** a TuneTrail key can also submit
and delete listens, and the panel stores it unencrypted. Needs TuneTrail 0.0.233
or newer; Server-Sent Events need 0.0.234, otherwise the panel
polls. A local image wins over the cloud cover, which wins over idle images.
For HTTPS, run `scripts/make_ca_bundle.py` before building.


## License

MIT, see `LICENSE`. The libraries it builds with keep their own licenses.
