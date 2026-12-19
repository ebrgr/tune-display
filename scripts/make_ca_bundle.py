#!/usr/bin/env python3
"""Build data/cert/x509_crt_bundle.bin, the root certificates the panel trusts.

Format read by the ESP32 Arduino core: u16 count, then for each certificate
u16 name length, u16 key length, the DER subject and the DER public key, sorted
by subject. Source: the system's PEM bundle (no download).

    make_ca_bundle.py [roots.pem]
"""
import base64
import pathlib
import re
import struct
import sys


def tlv(data, at):
    """One DER element: (tag, start of content, end of element)."""
    tag, length = data[at], data[at + 1]
    at += 2
    if length & 0x80:
        count = length & 0x7F
        length = int.from_bytes(data[at:at + count], "big")
        at += count
    return tag, at, at + length


def subject_and_key(der):
    _, certificate, _ = tlv(der, 0)
    _, at, _ = tlv(der, certificate)  # tbsCertificate
    if der[at] == 0xA0:  # optional version
        at = tlv(der, at)[2]
    for _ in range(4):  # serial, signature, issuer, validity
        at = tlv(der, at)[2]
    subject_end = tlv(der, at)[2]
    key_end = tlv(der, subject_end)[2]
    return der[at:subject_end], der[subject_end:key_end]


def main():
    source = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "/etc/ssl/cert.pem")
    blocks = re.findall(r"-----BEGIN CERTIFICATE-----(.*?)-----END CERTIFICATE-----",
                        source.read_text(errors="replace"), re.S)
    entries = sorted({subject_and_key(base64.b64decode(block)) for block in blocks})
    if not entries:
        sys.exit(f"no certificates in {source}")
    out = bytearray(struct.pack(">H", len(entries)))
    for subject, key in entries:
        out += struct.pack(">HH", len(subject), len(key)) + subject + key
    target = pathlib.Path(__file__).resolve().parent.parent / "data/cert/x509_crt_bundle.bin"
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(out)
    print(f"{len(entries)} certificates, {len(out)} bytes")


if __name__ == "__main__":
    main()
