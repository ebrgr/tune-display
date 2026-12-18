# tune-display

Album covers on a 64x64 HUB75 LED panel driven by an Adafruit Matrix Portal S3.
The HTTP API follows a subset of the Tuneshine local API, so clients written for
it can send covers here. This project is not affiliated with Tuneshine.

**Status:** runs on a Matrix Portal S3 (Wi-Fi, mDNS and the HTTP API tested);
not yet tested with a panel attached.

On macOS, resolving the `.local` name can add about 5 s to each request. Use the
IP address in clients.

## Hardware

- Adafruit Matrix Portal S3 and a 64x64 HUB75 panel.
- A 64-row panel needs the **address E jumper** on the board soldered
  (Adafruit's guide: pin 8 for Adafruit 64x64 panels; some panels use pin 16).
  Check your panel's datasheet.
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
`include/config.h`.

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
curl -F firmware=@.pio/build/matrixportal_s3/firmware.bin http://<ip>/update
```

There is no password: anyone on the network can change the settings or install
firmware. Requests made by other web sites are refused.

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
| `POST /image` | multipart: `image` (static 64x64 WebP, up to 64 KB) and optional `metadata` (JSON) |
| `DELETE /image` | clears the panel |
| `POST /brightness` | JSON `{"active": 1..100}`, capped by `MAX_BRIGHTNESS` |
| `GET /artwork` | the current WebP, or 404 |

### Metadata and auto clear

```json
{"trackName": "Track", "artistName": "Artist", "albumName": "Album", "duration": 215}
```

`duration` is the track length in **seconds**. It is an extension of this
project: the panel is cleared `duration` + `CLEAR_GRACE_SECONDS` after the image
arrives. Without it the image stays until `DELETE /image`. Each new image
restarts or cancels the timer. Pause and seek are not known to the panel.

Not supported: animated WebP, `imageUrl` requests, idle images, authentication.
Use it only on a trusted local network.

```sh
./scripts/send_test_image.py tunedisplay.local cover.webp 30   # clears after about 35 s
```

## Milestones

1. Test pattern: four quadrants, red, green, blue and white.
2. Wi-Fi and mDNS.
3. `/health` and `/state`.
4. `POST` and `DELETE /image`.
5. Brightness.
