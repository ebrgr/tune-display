#!/usr/bin/env python3
"""Packs the built app into a .uf2 for the board's USB drive bootloader."""
import struct
import sys

# TinyUF2 writes to the application partition, so addresses start at zero.
ESP32S3_FAMILY = 0xC47E5767
CHUNK = 256

source, target = sys.argv[1], sys.argv[2]
with open(source, "rb") as handle:
    data = handle.read()
if data[:1] != b"\xe9":
    sys.exit("not an ESP32 application image")

total = (len(data) + CHUNK - 1) // CHUNK
with open(target, "wb") as handle:
    for number in range(total):
        payload = data[number * CHUNK:(number + 1) * CHUNK].ljust(CHUNK, b"\0")
        header = struct.pack("<8I", 0x0A324655, 0x9E5D5157, 0x2000,
                             number * CHUNK, CHUNK, number, total, ESP32S3_FAMILY)
        handle.write(header + payload.ljust(476, b"\0") + struct.pack("<I", 0x0AB16F30))
print(f"{target}: {total} blocks")
