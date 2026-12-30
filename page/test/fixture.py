#!/usr/bin/env python3
"""
A stand-in for the laptop's firmware build, from known bytes, for page/build.py and Wren x FM-1's page tests.

    python3 -I page/test/fixture.py OUT

The firmware itself only builds on the Windows laptop, whose `build.bat --package` writes
build/official-web/FM1-Official-Open-Source.html: M-VAVE's workbench page with the firmware package JSON
(`const FM1_PACKAGE = {...};`, the stock V15 recovery package inside it) and the GPL source link. This
writes a page of the same shape, the way tools/Build-Web.ps1 and sdk/Build.ps1 fill sdk/Update.html.in,
around a firmware package wrapped the way sdk/Package.cs Wrap() wraps one:

  OUT/firmware/FM1-Official-Open-Source.html   the good page
  OUT/facts.json                               what the tests hold the page and the fake FM-1 to
  OUT/bad/<case>.html                          one page per thing page/build.py must refuse

The flash image is 16 KiB of bytes made from a fixed seed, so no firmware binary goes into git; the
updater inside it is M-VAVE's own sdk/tools/pack/ota.bin and the stock package is sdk/firmware's V15,
both already in the repo. Standard-library python3 only. Nothing is written outside OUT.
"""
import base64
import hashlib
import html
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.realpath(__file__))))
STOCK_SHA = "db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a"
VENDOR_LOADER_SHA = "ef1f2db89b011fa53e71df363f0122de0ea896618c53fb53e8da676322004541"
SOURCE_URL = "https://github.com/samplefound/wren-fm1/archive/0123456789abcdef0123456789abcdef01234567.zip"


def read(rel):
    with open(os.path.join(ROOT, rel), "rb") as fh:
        return fh.read()


def sha(b):
    return hashlib.sha256(b).hexdigest()


def crc16_table():
    t = []
    for i in range(256):
        v = i << 8
        for _ in range(8):
            v = ((v << 1) ^ 0x1021) if v & 0x8000 else (v << 1)
        t.append(v & 0xFFFF)
    return t


CRC = crc16_table()


def crc16(data):
    v = 0
    for b in data:
        v = ((v << 8) ^ CRC[(v >> 8) ^ b]) & 0xFFFF
    return v


def cipher(buf, start, length, state=0xFFFF):
    for i in range(start, start + length):
        buf[i] ^= state & 255
        state = ((state << 1) ^ (0x1021 if state & 0x8000 else 0)) & 0xFFFF


def put(buf, at, value, width):
    for n in range(width):
        buf[at + n] = (value >> (8 * n)) & 255


def round_up(n, a):
    return (n + a - 1) & -a


def wrap(flash, loader, product):
    """sdk/Package.cs Wrap(): a two-entry package, flash.bin then ota.bin, with the product in the markers."""
    loader_at = 1024 + round_up(len(flash), 32)
    total = loader_at + round_up(len(loader), 32)
    ufw = bytearray(b"\xff" * total)
    ufw[0:224] = bytes(224)
    for i, (data, name) in enumerate(((flash, "flash.bin"), (loader, "ota.bin"))):
        rec = 64 + i * 80
        put(ufw, rec, 0 if i == 0 else 100, 2)
        put(ufw, rec + 2, i, 2)
        put(ufw, rec + 4, crc16(data), 2)
        put(ufw, rec + 8, 1024 if i == 0 else loader_at, 4)
        put(ufw, rec + 12, len(data), 4)
        put(ufw, rec + 16, round_up(len(data), 32), 4)
        ufw[rec + 64:rec + 64 + len(name)] = name.encode("ascii")
        cipher(ufw, rec, 80)
    put(ufw, 4, total, 4)
    put(ufw, 8, 2, 2)
    put(ufw, 10, 4, 2)
    put(ufw, 12, 512, 4)
    ufw[16:22] = b"AC791N"
    put(ufw, 2, crc16(ufw[64:224]), 2)
    put(ufw, 0, crc16(ufw[2:64]), 2)
    cipher(ufw, 0, 64)
    ufw[1024:1024 + len(flash)] = flash
    ufw[loader_at:loader_at + len(loader)] = loader
    out = bytearray()
    for source in range(total):
        out.append(ufw[source])
        if source < 940 and (source + 1) % 47 == 0:
            index = source // 47
            out.append((ord(product[index]) + index + 1) & 255 if index < len(product) else 125)
    return bytes(out)


def version():
    text = read("app/version.h").decode("utf-8")
    release = re.search(r'(?m)^#define FM1_RELEASE_VERSION "([^"]+)"', text).group(1)
    product = re.search(r'(?m)^#define FM1_UPDATE_PRODUCT "([^"]+)"', text).group(1)
    return release, product


def seeded(n, seed):
    out, counter = bytearray(), 0
    while len(out) < n:
        out += hashlib.sha256(b"%s %d" % (seed, counter)).digest()
        counter += 1
    return bytes(out[:n])


def package_json(flash, build_id, product=None, release=None, loader=None):
    rel, prod = version()
    product, release = product or prod, release or rel
    loader = loader or read("sdk/tools/pack/ota.bin")
    pkg = wrap(flash, loader, product)
    stock = read("sdk/firmware/FM-1_015.fwsc")
    return {
        "schema": 1, "product": product, "profile": "dx7", "family": 7, "release_version": release,
        "build_id": build_id, "sha256": sha(pkg), "bytes": len(pkg), "loader_sha256": sha(loader),
        "hardware_validated": False, "data": base64.b64encode(pkg).decode("ascii"),
        "stock": {"schema": 1, "kind": "stock", "product": "FM-1_015", "profile": "M-VAVE Original V15", "family": 7,
                  "release_version": "V15", "build_id": STOCK_SHA, "sha256": STOCK_SHA, "bytes": len(stock),
                  "loader_sha256": VENDOR_LOADER_SHA, "data": base64.b64encode(stock).decode("ascii")},
    }


def notices(url):
    """tools/Build-Web.ps1's notice block, before it is HTML-encoded."""
    parts = ["APP: GPLv3 with the FM1 SDK linking exception; no warranty. SDK and firmware resources have separate "
             "redistribution terms in THIRD_PARTY.md. Source: " + url,
             "FM-1 V15 recovery firmware: https://www.m-vave.com/download (PC Firmware / FM-1 V15). Distributed by "
             "M-VAVE under Apache-2.0. Retain applicable licenses and notices; components with separate licenses "
             "retain their terms. See THIRD_PARTY.md."]
    for name in ("THIRD_PARTY.md", "LICENSE.md"):
        parts.append("\n===== %s =====\n" % name + read(name).decode("utf-8"))
    return "\n".join(parts)


def page(pkg, url=SOURCE_URL, notice_text=None, payload=None):
    """tools/Build-Web.ps1's replacements on sdk/Update.html.in, with a stub where the simulator goes."""
    web = read("sdk/Update.html.in").decode("utf-8")
    release, _ = version()
    simulator = {"schema": 1, "release_version": release, "sha256": "0" * 64, "source_sha256": "0" * 64,
                 "sample_bank": "synthesized-demo", "data": ""}
    swaps = {
        "/*FM1_SOURCE_URL*/": html.escape(url, quote=True),
        "/*FM1_PAYLOAD*/": payload if payload is not None else "const FM1_PACKAGE = " + json.dumps(pkg, separators=(",", ":")) + ";",
        "/*FM1_SIMULATOR*/": "const FM1_SIMULATOR = " + json.dumps(simulator, separators=(",", ":")) + ";",
        "/*FM1_I18N*/": read("sdk/I18n.js").decode("utf-8"),
        "/*FM1_SCRIPT*/": read("sdk/WebUpdate.js").decode("utf-8"),
        "/*FM1_SIM_SCRIPT*/": read("sdk/Simulator.js").decode("utf-8"),
        "/*FM1_SAMPLE_SCRIPT*/": read("sdk/Samples.js").decode("utf-8"),
        "/*FM1_NOTICES*/": html.escape(notice_text if notice_text is not None else notices(url), quote=True),
    }
    for key, value in swaps.items():
        web = web.replace(key, value)
    assert not re.search(r"/\*FM1_[A-Z_]+\*/", web)
    return web


def flip(b64, at):
    raw = bytearray(base64.b64decode(b64))
    raw[at] ^= 1
    return bytes(raw)


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__)
    out = os.path.abspath(argv[1])
    os.makedirs(os.path.join(out, "firmware"), exist_ok=True)
    os.makedirs(os.path.join(out, "bad"), exist_ok=True)
    flash = seeded(16384, b"Wren x FM-1 test flash")
    build_id = sha(b"Wren x FM-1 test build")
    good = package_json(flash, build_id)
    with open(os.path.join(out, "firmware", "FM1-Official-Open-Source.html"), "w", encoding="utf-8") as fh:
        fh.write(page(good))

    # The stock package's flash image, read the way M-VAVE's updater reads it (page/firmware.py's port),
    # so the fake FM-1 knows V15 when it is written. other_build_id stands for Frank x FM-1, M-VAVE's
    # Open firmware or an older Wren already on the FM-1.
    sys.path.insert(0, os.path.join(ROOT, "page"))
    import firmware
    stock = read("sdk/firmware/FM-1_015.fwsc")
    _, stock_flash, stock_loader = firmware.inspect(stock)
    facts = {
        "build_id": build_id, "product": good["product"], "release_version": good["release_version"],
        "package_sha256": good["sha256"], "flash_sha256": sha(flash), "flash_bytes": len(flash),
        "loader_sha256": VENDOR_LOADER_SHA, "other_build_id": sha(b"Frank x FM-1 other build"),
        "stock_sha256": sha(stock), "stock_flash_sha256": sha(stock_flash), "stock_loader_sha256": sha(stock_loader),
        "source_url": SOURCE_URL,
    }
    with open(os.path.join(out, "facts.json"), "w") as fh:
        json.dump(facts, fh, indent=1)

    # What page/build.py must refuse, each with the words its refusal has to contain.
    bad = {}

    def case(name, text, expect):
        with open(os.path.join(out, "bad", name + ".html"), "w", encoding="utf-8") as fh:
            fh.write(text)
        bad[name] = expect

    case("no-payload", page(good, payload="const FM1_PACKAGE = null;"), "no firmware package")
    case("not-json", page(good, payload="const FM1_PACKAGE = {schema:1};"), "isn't readable JSON")
    p = json.loads(json.dumps(good))
    p["data"] = base64.b64encode(flip(p["data"], 3000)).decode("ascii")          # a firmware byte, hash left as it was
    case("data-hash", page(p), "SHA-256")
    p = json.loads(json.dumps(good))
    raw = flip(p["data"], 3000)
    p["data"], p["sha256"] = base64.b64encode(raw).decode("ascii"), sha(raw)     # a firmware byte, hash made to match
    case("flash-byte", page(p), "CRC")
    p = json.loads(json.dumps(good))
    p["bytes"] += 1
    case("size", page(p), "bytes")
    p = json.loads(json.dumps(good))
    p["stock"]["data"] = base64.b64encode(flip(p["stock"]["data"], 5000)).decode("ascii")
    case("stock-byte", page(p), "stock")
    p = json.loads(json.dumps(good))
    p["build_id"] = "xyz"
    case("build-id", page(p), "build id")
    case("product", page(package_json(flash, build_id, product="FM-1_8000099")), "app/version.h")
    other = bytearray(read("sdk/tools/pack/ota.bin"))
    other[4000] ^= 1                                                              # an updater that isn't M-VAVE's
    case("loader-swapped", page(package_json(flash, build_id, loader=bytes(other))), "ota.bin")
    p = json.loads(json.dumps(good))
    p["loader_sha256"] = sha(b"something else")
    case("loader-sha", page(p), "loader_sha256")
    p = json.loads(json.dumps(good))
    p["stock"]["loader_sha256"] = sha(b"something else")
    case("stock-loader-sha", page(p), "stock V15 package's loader_sha256")
    p = json.loads(json.dumps(good))
    p["family"] = 6
    case("family", page(p), "family 7")
    p = json.loads(json.dumps(good))
    p["kind"] = "stock"
    case("kind-stock", page(p), "kind")
    twice = "const FM1_PACKAGE = " + json.dumps(good, separators=(",", ":")) + ";"
    case("two-payloads", page(good, payload=twice + "\n" + twice), "no firmware package")
    p = json.loads(json.dumps(good))
    del p["stock"]
    case("no-stock", page(p), "stock")
    case("http-source", page(good, url="http://example.com/source.zip"), "https")
    case("source-mismatch", page(good, notice_text=notices("https://example.com/other.zip")), "source")
    case("no-notices", page(good, notice_text="APP: GPLv3. Source: " + SOURCE_URL), "THIRD_PARTY.md")
    case("not-a-page", "hello", "no firmware package")
    with open(os.path.join(out, "bad", "cases.json"), "w") as fh:
        json.dump(bad, fh, indent=1)
    print("fixture: %s (package %d bytes, flash %d bytes, build %s), %d pages build.py must refuse"
          % (os.path.join(out, "firmware"), good["bytes"], len(flash), build_id[:16], len(bad)))


if __name__ == "__main__":
    main(sys.argv)
