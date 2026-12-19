# tune-display — notes for Claude

Firmware for a 64x64 HUB75 LED panel on an Adafruit Matrix Portal S3. It shows
album covers received over a Tuneshine-compatible local API and a clock when
idle. Read `README.md` (use and API) and `study.md` (research and decisions).

## Working rules

- Answer the user in Brazilian Portuguese. Code comments, commits and docs are
  in English.
- Never push or publish without explicit permission. The repository is public on
  GitHub: no passwords, keys, network addresses or personal data in it.
- Never read or commit `include/secrets.h`.
- The user runs builds and uploads (`! <command>` in the prompt). The panel can
  be tested over HTTP once the user says it is powered.
- Do not call `DELETE /state` or `DELETE /wifi` on a real Tuneshine: they erase it.

## State (firmware 0.3.0)

0.3.0 adds cloud mode (`src/cloud.cpp`), a page password and a new settings
page. On hardware (18 December 2026) the password page, the refusal without it and
cloud mode over `http://` work, with about 105 KB of internal RAM free. HTTPS is
still untested. Verified on hardware with 0.2.1:

Working on hardware: boot icon, NTP clock, static and animated WebP, `imageUrl`
(WebP, PNG, baseline and progressive JPEG), duration auto clear, idle
brightness, settings page, firmware update over HTTP. The Navidrome plugin
`daviidpaark/tuneshine-navidrome` (Direct to Device) works with it.

Not done:
- Test cloud mode over HTTPS.
- Wi-Fi setup mode (`tunedisplay-setup`) is untested.
- No license chosen.

## Build and flash

```sh
./scripts/fetch_libwebp.sh      # once, and after the script changes
./scripts/make_ca_bundle.py     # once: root certificates for HTTPS
pio run                          # build
pio run -t upload                # USB (external panel supply disconnected)
curl --digest -u admin -F firmware=@.pio/build/matrixportal_s3/firmware.bin http://tunedisplay.local/update
```

If USB upload fails: hold BOOT, tap RESET, release BOOT, then
`pio run -e matrixportal_s3_rom -t upload`.

## Layout

`src/api.cpp` HTTP API and image state; `src/media.cpp` WebP and scaling,
`png_image.cpp` / `jpeg_image.cpp`; `src/fetch.cpp` URL downloads; `src/panel.cpp`
DMA driver and rotation; `src/screen.cpp` splash, clock, setup screen;
`src/web.cpp` settings page and OTA; `src/settings.cpp` NVS; `include/config.h`
defaults; `scripts/` test sender, `.lkd` converter, UF2.

## Lessons learned

- Use ESP32-HUB75-MatrixPanel-DMA; Protomatter flickered or lost dark tones.
- `PANEL_CLOCK_PHASE false` and `PANEL_LATCH_BLANKING 2` fixed a broken first row.
- The address E jumper did not need soldering on this panel.
- Keep `WiFi.setSleep(false)`: modem sleep caused very high latency.
- ESP32 `WebServer`: a route with an upload callback receives JSON as raw data
  and leaves `arg("plain")` empty. `ImagePostHandler` avoids that; keep it.
- PNGdec and JPEGDEC must stay in separate translation units.
- Camera photos show bands and flicker that the eye does not see.
- On macOS a `.local` request costs about 5 s; clients should use the IP address.
