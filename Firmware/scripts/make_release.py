#!/usr/bin/env python3
"""Build an IoTaWatt Reimagined release file (Tools > Firmware Update).

Release format (as IoTaWatt's): "IotaWatt" + 8-character version; records of "FILE", uint32 length
(little endian), 24-byte null-terminated name, data padded to a multiple of 8; then a 64-byte trailer
authenticating the SHA-256 of everything before it:

  --ed25519-key FILE      Ed25519 signature with a release key (FILE: its 64-hex-digit private seed).
                          Accepted by firmware built with that key's public half as IOTAWATT_RELEASE_KEY
                          (Firmware/IotaWatt/releaseKey.h; print it with --show-public-key). IoTaWatt
                          Reimagined's releases use the maintainer's key; a fork makes its own (--gen-key).
  --update-key-file FILE  HMAC-SHA256 of the hash with the device's update key (FILE: the 64 hex digits
                          set on the Firmware Update page), then 32 zero bytes. Accepted when "Allow
                          updates not signed with the release key" is on. For your own builds.

  make_release.py --gen-key FILE        create a private seed (mode 600) and print its public key
  make_release.py --version 01_00_01 --firmware .pio/build/core3/firmware.bin \
                  --sd ../SD --out 01_00_01.bin --update-key-file ~/.iotawatt-update-key
"""
import argparse, hashlib, hmac, os, re, struct, sys

WEB_FILES = ["index.htm", "edit.htm", "graph2.htm", "graph2.js", "cnfstyle.css", "iotanav.js",
             "bootstrap.min.css", "bootstrap.min.js", "uplot.min.css", "uplot.min.js",
             "prism.min.js", "codearea.js",
             "favicon.ico", "tables.txt"]


def record(name, data):
    if len(name) >= 24:
        sys.exit("name too long: " + name)
    pad = (8 - len(data) % 8) % 8
    return b"FILE" + struct.pack("<I", len(data)) + name.encode().ljust(24, b"\0") + data + b"\0" * pad


def ed25519_from_seed(seed_hex):
    from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey
    return Ed25519PrivateKey.from_private_bytes(bytes.fromhex(seed_hex.strip()))


def public_initializer(key):
    from cryptography.hazmat.primitives import serialization
    pub = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    return ",".join("0x%02x" % b for b in pub)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version")
    ap.add_argument("--firmware")
    ap.add_argument("--sd", help="directory with the web UI files and tables.txt (Firmware/../SD)")
    ap.add_argument("--out")
    ap.add_argument("--ed25519-key")
    ap.add_argument("--update-key-file")
    ap.add_argument("--gen-key", metavar="FILE")
    ap.add_argument("--show-public-key", metavar="FILE")
    a = ap.parse_args()

    if a.gen_key:
        seed = os.urandom(32).hex()
        fd = os.open(a.gen_key, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        os.write(fd, (seed + "\n").encode()); os.close(fd)
        print("-D IOTAWATT_RELEASE_KEY='" + public_initializer(ed25519_from_seed(seed)) + "'")
        return
    if a.show_public_key:
        print("-D IOTAWATT_RELEASE_KEY='" + public_initializer(ed25519_from_seed(open(a.show_public_key).read())) + "'")
        return

    if not (a.version and a.firmware and a.out):
        ap.error("--version, --firmware and --out are required")
    if not re.fullmatch(r"\d\d_\d\d_[0-9a-z]{2}", a.version):
        ap.error("the version must look like 02_09_d5 (NN_NN_ then two digits or lowercase letters), "
                 "as IOTAWATT_VERSION; the device refuses anything else")
    if bool(a.ed25519_key) == bool(a.update_key_file):
        ap.error("give exactly one of --ed25519-key, --update-key-file")

    body = b"IotaWatt" + a.version.encode()
    firmware = open(a.firmware, "rb").read()
    if a.version.encode() not in firmware:            # the device installs the web files only for its own version
        sys.exit("%s doesn't contain the version %s: build it with IOTAWATT_VERSION %s" % (a.firmware, a.version, a.version))
    if a.sd:
        for name in WEB_FILES:
            path = os.path.join(a.sd, name)
            if os.path.exists(path):
                body += record(name.upper(), open(path, "rb").read())
            elif name != "favicon.ico":
                sys.exit("missing web file %s: a release without it would break the web interface" % path)
    body += record("IOTAWATT.BIN", firmware)
    digest = hashlib.sha256(body).digest()

    if a.ed25519_key:
        trailer = ed25519_from_seed(open(a.ed25519_key).read()).sign(digest)
    else:
        key_hex = open(a.update_key_file).read().strip().lower()
        if not re.fullmatch(r"[0-9a-f]{64}", key_hex):
            sys.exit("the update key file must hold the 64 hex digits set on the device")
        key = bytes.fromhex(key_hex)
        trailer = hmac.new(key, digest, hashlib.sha256).digest() + b"\0" * 32
    with open(a.out, "wb") as f:
        f.write(body + trailer)
    print("%s: %d bytes, version %s, %s" % (a.out, len(body) + 64, a.version,
          "Ed25519 (release key)" if a.ed25519_key else "update-key HMAC"))


if __name__ == "__main__":
    main()
