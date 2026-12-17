#!/usr/bin/env python3
"""Sends a 64x64 WebP to the panel: send_test_image.py <host> <file.webp>"""
import json
import sys
import urllib.request

host, path = sys.argv[1], sys.argv[2]
boundary = "coverboundary"
with open(path, "rb") as handle:
    image = handle.read()
meta = json.dumps({"trackName": "Test", "artistName": "Test"}).encode()
body = b"".join([
    f"--{boundary}\r\nContent-Disposition: form-data; name=\"image\"; "
    "filename=\"cover.webp\"\r\nContent-Type: image/webp\r\n\r\n".encode(),
    image,
    f"\r\n--{boundary}\r\nContent-Disposition: form-data; name=\"metadata\""
    "\r\nContent-Type: application/json\r\n\r\n".encode(),
    meta,
    f"\r\n--{boundary}--\r\n".encode(),
])
request = urllib.request.Request(
    f"http://{host}/image", data=body, method="POST",
    headers={"Content-Type": f"multipart/form-data; boundary={boundary}"},
)
with urllib.request.urlopen(request, timeout=15) as response:
    print(response.status, response.read().decode())
