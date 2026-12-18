#!/usr/bin/env python3
"""Convert Pioneer .lkd animations into 64x64 animated WebP files.

The centre square of each frame is kept (the full height) and scaled to 64x64.
Seen sizes: 256x64 (60 frames), 192x48 colour (150) and 128x33 (149).

Format: "zLKD", a 20-byte header with the frame count at 0x10, then a gzip
stream holding a tar with one 24-bit bottom-up BMP of stacked frames.
Needs ImageMagick ("magick"). Usage:

    lkd_to_webp.py clip.lkd [more.lkd ...] [-o DIR] [--x LEFT] [--delay 60]
"""
import argparse
import io
import pathlib
import struct
import subprocess
import tarfile
import tempfile
import zlib

PANEL = 64
LIMIT = 256 * 1024  # MAX_IMAGE_BYTES of the firmware
MAX_UNPACKED = 32 * 1024 * 1024


def frames_of(data):
    if len(data) < 20 or data[:4] != b"zLKD":
        raise ValueError("not a .lkd file")
    count = struct.unpack_from("<I", data, 0x10)[0]
    unpacker = zlib.decompressobj(wbits=31)  # gzip
    tar_bytes = unpacker.decompress(data[20:], MAX_UNPACKED)
    if unpacker.unconsumed_tail:
        raise ValueError("unpacked data is too large")
    with tarfile.open(fileobj=io.BytesIO(tar_bytes)) as tar:
        member = tar.next()
        if member is None or not member.isfile():
            raise ValueError("no image inside")
        bmp = tar.extractfile(member).read()
    if bmp[:2] != b"BM":
        raise ValueError("image is not a BMP")
    offset = struct.unpack_from("<I", bmp, 0x0A)[0]
    width, height = struct.unpack_from("<ii", bmp, 0x12)
    bits = struct.unpack_from("<H", bmp, 0x1C)[0]
    if bits != 24 or width <= 0 or height <= 0 or count <= 0 or height % count:
        raise ValueError(f"unexpected image {width}x{height}, {bits} bits")
    stride = (width * 3 + 3) & ~3
    if offset + stride * height > len(bmp):
        raise ValueError("truncated image")
    return bmp, offset, width, height, stride, count


def crop(bmp, offset, height, stride, rows, side, index, left):
    """One side x side frame as PPM; BMP rows are bottom-up and BGR."""
    pixels = bytearray()
    top = index * rows + (rows - side) // 2
    for y in range(side):
        start = offset + (height - 1 - (top + y)) * stride + left * 3
        row = bytearray(bmp[start:start + side * 3])
        row[0::3], row[2::3] = row[2::3], row[0::3]
        pixels += row
    return f"P6 {side} {side} 255\n".encode() + bytes(pixels)


def convert(source, target, left, delay_ms):
    bmp, offset, width, height, stride, count = frames_of(source.read_bytes())
    rows = height // count
    side = min(width, rows)
    left = (width - side) // 2 if left is None else left
    if not 0 <= left <= width - side:
        raise ValueError(f"--x must be between 0 and {width - side}")
    # Pixel art: no smoothing when scaling.
    scale = [] if side == PANEL else ["-scale", f"{PANEL}x{PANEL}!"]
    with tempfile.TemporaryDirectory() as work:
        names = []
        for index in range(count):
            name = pathlib.Path(work, f"{index:04}.ppm")
            name.write_bytes(crop(bmp, offset, height, stride, rows, side, index, left))
            names.append(str(name))
        # Lossless keeps the dithering; fall back to lossy to fit the panel.
        for options in (["-define", "webp:lossless=true"],
                        ["-quality", "85"], ["-quality", "60"]):
            subprocess.run(["magick", "-delay", f"{delay_ms}x1000", *names,
                            *scale, "-loop", "0", *options,
                            str(target)], check=True)
            if target.stat().st_size <= LIMIT:
                break
    return count, options[-1], f"{side}x{side}"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("files", nargs="+", type=pathlib.Path)
    parser.add_argument("-o", "--out", type=pathlib.Path, default=pathlib.Path("."))
    parser.add_argument("--x", type=int, help="left edge of the 64 px window (default: centre)")
    parser.add_argument("--delay", type=int, default=60, help="milliseconds per frame")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    for source in args.files:
        target = args.out / (source.stem + ".webp")
        count, mode, cut = convert(source, target, args.x, args.delay)
        note = "lossless" if "lossless" in mode else f"quality {mode}"
        size = target.stat().st_size
        over = "  TOO LARGE for the panel" if size > LIMIT else ""
        print(f"{target}: {count} frames cut {cut}, {size} bytes, {note}{over}")


if __name__ == "__main__":
    main()
