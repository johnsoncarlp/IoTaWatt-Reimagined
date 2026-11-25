#!/usr/bin/env python3
"""Build an IoTaWatt release file for a local firmware update (Tools > Firmware Update).

Release format (as the official releases): "IotaWatt" + 8-character version; records of "FILE",
uint32 length (little endian), 24-byte null-terminated name, data padded to a multiple of 8; then a
64-byte trailer authenticating the SHA-256 of everything before it:

  --ed25519-key FILE   Ed25519 signature with your own key (a 64-hex-digit private seed). Accepted only
                       by firmware built with that key's public half in IOTAWATT_LOCAL_RELEASE_KEY
                       (print it with --show-public-key).
  --hmac-passphrase P  HMAC-SHA256 of the hash with SHA-256(P) as the key, then 32 zero bytes. Accepted
  (or --hmac-passphrase-file FILE)
                       when the device has the same update key set and "Allow updates not signed by
                       IoTaWatt" is on.

  make_release.py --gen-key FILE        create a private seed (mode 600) and print its public key
  make_release.py --version 02_09_d5 --firmware .pio/build/core3_local/firmware.bin \
                  --sd ../SD --out 02_09_d5.bin --hmac-passphrase-file ~/.iotawatt-update-key
"""
import argparse, hashlib, hmac, os, re, struct, sys

WEB_FILES = ["index.htm", "edit.htm", "graph2.htm", "graph2.js", "cnfstyle.css", "iotanav.js",
             "bootstrap.min.css", "bootstrap.min.js",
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
    ap.add_argument("--hmac-passphrase")
    ap.add_argument("--hmac-passphrase-file")
    ap.add_argument("--gen-key", metavar="FILE")
    ap.add_argument("--show-public-key", metavar="FILE")
    a = ap.parse_args()

    if a.gen_key:
        seed = os.urandom(32).hex()
        fd = os.open(a.gen_key, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        os.write(fd, (seed + "\n").encode()); os.close(fd)
        print("-D IOTAWATT_LOCAL_RELEASE_KEY='" + public_initializer(ed25519_from_seed(seed)) + "'")
        return
    if a.show_public_key:
        print("-D IOTAWATT_LOCAL_RELEASE_KEY='" + public_initializer(ed25519_from_seed(open(a.show_public_key).read())) + "'")
        return

    if not (a.version and a.firmware and a.out):
        ap.error("--version, --firmware and --out are required")
    if not re.fullmatch(r"\d\d_\d\d_[0-9a-z]{2}", a.version):
        ap.error("the version must look like 02_09_d5 (NN_NN_ then two digits or lowercase letters), "
                 "as IOTAWATT_VERSION; the device refuses anything else")
    modes = [m for m in (a.ed25519_key, a.hmac_passphrase, a.hmac_passphrase_file) if m]
    if len(modes) != 1:
        ap.error("give exactly one of --ed25519-key, --hmac-passphrase, --hmac-passphrase-file")

    body = b"IotaWatt" + a.version.encode()
    if a.sd:
        for name in WEB_FILES:
            path = os.path.join(a.sd, name)
            if os.path.exists(path):
                body += record(name.upper(), open(path, "rb").read())
    body += record("IOTAWATT.BIN", open(a.firmware, "rb").read())
    digest = hashlib.sha256(body).digest()

    if a.ed25519_key:
        trailer = ed25519_from_seed(open(a.ed25519_key).read()).sign(digest)
    else:
        passphrase = a.hmac_passphrase if a.hmac_passphrase else open(a.hmac_passphrase_file).read().strip()
        key = hashlib.sha256(passphrase.encode()).digest()
        trailer = hmac.new(key, digest, hashlib.sha256).digest() + b"\0" * 32
    with open(a.out, "wb") as f:
        f.write(body + trailer)
    print("%s: %d bytes, version %s, %s" % (a.out, len(body) + 64, a.version,
          "Ed25519 (local key)" if a.ed25519_key else "update-key HMAC"))


if __name__ == "__main__":
    main()
