"""
The firmware Wren x FM-1's page installs: read from the laptop's packaged page and checked here.

The firmware only builds on a Windows PC. `build.bat --package` writes
build/official-web/FM1-Official-Open-Source.html, M-VAVE's workbench page with the firmware inside it
(sdk/Build.ps1 and tools/Build-Web.ps1): `const FM1_PACKAGE = {...};` holds the firmware package and the
stock V15 recovery package, the About dialog links the GPL source, and its notice block carries
LICENSE.md and THIRD_PARTY.md. page/build.py takes that file, by default from firmware/ (gitignored),
and read() returns what Wren x FM-1's page embeds, or raises Refused saying what is wrong.

NOTHING IS TRUSTED BECAUSE IT CAME FROM THE LAPTOP. read() checks the JSON's shape and sizes, the
package's SHA-256, then the package itself the way M-VAVE's own inspectPackage() (sdk/WebUpdate.js)
does: the product in its markers, the header and directory CRCs, the AC791N chip, each entry's CRC,
one flash image and one updater. The updater must be the repo's sdk/tools/pack/ota.bin, the product and
release must be app/version.h's, and the stock package must be sdk/firmware/FM-1_015.fwsc byte for byte,
each pinned in sdk/manifest.json. The page's own copy of M-VAVE's code checks all of it again in the
browser before it sends a byte (FM1Web.prepare). stale() says whether app/ here is the commit the
firmware's source link names, which page/build.py requires before it writes a page.

Standard-library python3 only.
"""
import base64
import binascii
import hashlib
import html
import json
import os
import re

STOCK_PRODUCT = "FM-1_015"
OPEN_IDENTITY = re.compile(r"^(FM1_OFFICIAL_OPEN|FM1_COMMUNITY_\d+|FM-1_8\d{6})$")     # sdk/WebUpdate.js openIdentity
HEX64 = re.compile(r"^[0-9a-f]{64}$")
GET = ("Wren × FM-1 needs the firmware the laptop builds. On the Windows laptop, run build.bat --package "
       "(with FM1_SOURCE_URL set to the source archive's https:// address); it writes "
       "build\\official-web\\FM1-Official-Open-Source.html. Copy that file into this repo as "
       "firmware/FM1-Official-Open-Source.html, or pass its path with --firmware, then build again.")


class Refused(Exception):
    pass


def _check(ok, msg):
    if not ok:
        raise Refused(msg)


def _crc_table():
    t = []
    for i in range(256):
        v = i << 8
        for _ in range(8):
            v = ((v << 1) ^ 0x1021) if v & 0x8000 else (v << 1)
        t.append(v & 0xFFFF)
    return t


_CRC = _crc_table()


def crc16(data):
    """CRC-16/XMODEM, sdk/WebUpdate.js crc16 and sdk/Package.cs Crc."""
    v = 0
    for b in data:
        v = ((v << 8) ^ _CRC[(v >> 8) ^ b]) & 0xFFFF
    return v


def _decode(data, key=0xFFFF):
    out = bytearray(data)
    for i in range(len(out)):
        out[i] ^= key & 255
        key = ((key << 1) ^ (0x1021 if key & 0x8000 else 0)) & 0xFFFF
    return out


def _le(p, at, n):
    return int.from_bytes(p[at:at + n], "little")


def _ascii(p):
    return bytes(p).split(b"\0", 1)[0].decode("latin-1")


def inspect(raw):
    """sdk/WebUpdate.js inspectPackage, for a firmware package (not the stock one): (product, flash, loader)."""
    _check(1024 <= len(raw) <= 2097152, "the package's length (%d bytes) is outside what M-VAVE's updater takes" % len(raw))
    image, product, ended = bytearray(len(raw) - 20), "", False
    for i in range(20):
        image[i * 47:i * 47 + 47] = raw[i * 48:i * 48 + 47]
        marker = raw[i * 48 + 47]
        if marker == 125:
            ended = True
        else:
            c = (marker - i - 1) & 255
            _check(not ended and 32 <= c <= 126, "the package's product markers are invalid")
            product += chr(c)
    image[940:] = raw[960:]
    head = _decode(image[0:64])
    count = _le(head, 8, 2)
    _check(_le(head, 0, 2) == crc16(head[2:]) and _le(head, 4, 4) == len(image), "the package header fails its CRC or length")
    _check(_ascii(head[16:32]) == "AC791N" and 0 < count <= 12, "the package isn't for the AC791N chip, or its directory is invalid")
    table = image[64:64 + count * 80]
    _check(crc16(table) == _le(head, 2, 2), "the package directory fails its CRC")
    entries = []
    for i in range(count):
        e = _decode(table[i * 80:i * 80 + 80])
        kind, offset, size, stored, encrypted = _le(e, 0, 2), _le(e, 8, 4), _le(e, 12, 4), _le(e, 16, 4), _le(e, 24, 4)
        name = _ascii(e[64:80])
        _check(offset >= 64 + count * 80 and offset <= len(image) and size <= len(image) - offset, "package entry %s lies outside the package" % name)
        _check(size <= stored <= len(image) - offset and (not encrypted or encrypted == stored), "package entry %s has an invalid stored length" % name)
        _check(not any(stored and q["stored"] and offset < q["offset"] + q["stored"] and q["offset"] < offset + stored for q in entries),
               "package entries overlap")
        data = bytes(image[offset:offset + size])
        _check(encrypted or crc16(data) == _le(e, 4, 2), "package entry %s fails its CRC: a firmware byte differs from what was packaged" % name)
        _check(not encrypted or kind not in (0, 100), "package entry %s is stored encrypted" % name)
        entries.append({"kind": kind, "offset": offset, "stored": stored, "size": size, "data": data})
    flash = [e for e in entries if e["kind"] == 0]
    loader = [e for e in entries if e["kind"] == 100]
    _check(len(flash) == 1 and 16384 <= flash[0]["size"] <= 1044480 and flash[0]["size"] % 4096 == 0, "the package has no valid flash image")
    _check(len(loader) == 1 and 0 < loader[0]["size"] < 32768, "the package has no valid updater")
    return product, flash[0]["data"], loader[0]["data"]


def _bytes(meta, what):
    _check(isinstance(meta.get("data"), str), "%s has no data" % what)
    try:
        raw = base64.b64decode(meta["data"], validate=True)
    except (binascii.Error, ValueError):
        raise Refused("%s's data isn't base64" % what)
    _check(isinstance(meta.get("bytes"), int) and len(raw) == meta["bytes"],
           "%s's data is %d bytes, and its JSON says %s bytes" % (what, len(raw), meta.get("bytes")))
    _check(hashlib.sha256(raw).hexdigest() == meta.get("sha256"), "%s's data doesn't match its SHA-256" % what)
    return raw


def read(path, root):
    """Everything Wren x FM-1's page embeds: {"package": the package JSON, "source": url, "notices": text, "facts": {...}}."""
    def repo(rel):
        with open(os.path.join(root, rel), "rb") as fh:
            return fh.read()
    _check(os.path.isfile(path), "no firmware at %s. %s" % (path, GET))
    with open(path, "rb") as fh:
        text = fh.read().decode("utf-8", "replace")
    pins = json.loads(repo("sdk/manifest.json"))["files"]
    found = [m.end() for m in re.finditer(r"const FM1_PACKAGE = ", text)]
    _check(len(found) == 1, "%s has no firmware package in it (one const FM1_PACKAGE, as build.bat --package writes). %s" % (path, GET))
    if text[found[0]:].startswith("null"):
        raise Refused("%s has no firmware package in it: it's a preview build, made without --package. %s" % (path, GET))
    try:
        pkg, end = json.JSONDecoder().raw_decode(text, found[0])
    except ValueError:
        raise Refused("the firmware package in %s isn't readable JSON" % path)
    _check(text[end:end + 1] == ";", "the firmware package in %s doesn't end where it should" % path)
    _check(isinstance(pkg, dict) and pkg.get("schema") == 1 and pkg.get("family") == 7, "the firmware package isn't schema 1 for update family 7")
    _check("kind" not in pkg, "the firmware package is marked kind %r, which M-VAVE's updater reserves for stock V15" % pkg.get("kind"))
    product, release = pkg.get("product"), pkg.get("release_version")
    _check(isinstance(product, str) and OPEN_IDENTITY.match(product), "the firmware package's product (%r) isn't an Open identity" % product)
    version = repo("app/version.h").decode("utf-8")
    want_release = re.search(r'(?m)^#define FM1_RELEASE_VERSION "([^"]+)"', version).group(1)
    want_product = re.search(r'(?m)^#define FM1_UPDATE_PRODUCT "([^"]+)"', version).group(1)
    _check(product == want_product and release == want_release,
           "the firmware is %s %s, and app/version.h here says %s %s: build the page from the same source as the firmware"
           % (product, release, want_product, want_release))
    _check(isinstance(pkg.get("build_id"), str) and HEX64.match(pkg["build_id"]), "the firmware package's build id isn't 64 hex digits")
    _check(isinstance(pkg.get("sha256"), str) and HEX64.match(pkg["sha256"]), "the firmware package's SHA-256 isn't 64 hex digits")
    raw = _bytes(pkg, "the firmware package")
    marked, flash, loader = inspect(raw)
    _check(marked == product, "the package's markers name %s, and its JSON says %s" % (marked, product))
    _check(hashlib.sha256(loader).hexdigest() == pkg.get("loader_sha256"), "the package's updater doesn't match its loader_sha256")
    _check(loader == repo("sdk/tools/pack/ota.bin") and hashlib.sha256(loader).hexdigest() == pins["sdk/tools/pack/ota.bin"],
           "the package's updater isn't M-VAVE's sdk/tools/pack/ota.bin as sdk/manifest.json pins it")
    stock = pkg.get("stock")
    _check(isinstance(stock, dict), "the firmware package has no stock V15 recovery package")
    stock_pin = pins["sdk/firmware/FM-1_015.fwsc"]
    _check(stock.get("schema") == 1 and stock.get("kind") == "stock" and stock.get("product") == STOCK_PRODUCT and stock.get("family") == 7
           and stock.get("sha256") == stock_pin and stock.get("build_id") == stock_pin,
           "the stock V15 package isn't the one sdk/manifest.json pins")
    stock_raw = _bytes(stock, "the stock V15 package")
    _check(stock_raw == repo("sdk/firmware/FM-1_015.fwsc"), "the stock V15 package isn't sdk/firmware/FM-1_015.fwsc")
    _, _, stock_loader = inspect(stock_raw)
    _check(stock.get("loader_sha256") == hashlib.sha256(stock_loader).hexdigest() == pins["sdk/tools/pack/ota.bin"],
           "the stock V15 package's loader_sha256 isn't its updater's, M-VAVE's ota.bin")
    # The GPL source: the About dialog's link, which tools/Build-Web.ps1 fills from FM1_SOURCE_URL.
    links = re.findall(r'<a href="([^"]*)" target="_blank" rel="noopener noreferrer">源码与 SDK</a>', text)
    _check(len(links) == 1, "the page has no source link")
    url = html.unescape(links[0])
    _check(re.match(r"^https://[^\s/@]+/[^\s]*$", url) is not None and "\n" not in url, "the source link (%s) isn't an https:// address without credentials" % url)
    blocks = re.findall(r"<details><summary>[^<]*</summary><pre>(.*?)</pre></details>", text, re.S)
    _check(len(blocks) == 1, "the page has no license notices")
    notices = html.unescape(blocks[0])
    _check("Source: " + url in notices, "the notices name a different source than the page's link")
    for name in ("THIRD_PARTY.md", "LICENSE.md"):
        _check("===== %s =====" % name in notices, "the notices don't carry %s" % name)
    facts = {"product": product, "release": release, "build": pkg["build_id"], "sha256": pkg["sha256"], "bytes": pkg["bytes"],
             "flash_sha256": hashlib.sha256(flash).hexdigest(), "source": url}
    return {"package": pkg, "source": url, "notices": notices, "facts": facts}


def script(fw):
    """The JSON the page's script holds, safe inside <script>."""
    text = json.dumps({"package": fw["package"], "source": fw["source"]}, ensure_ascii=True, separators=(",", ":"))
    return "const FM1_FIRMWARE = " + text.replace("<", "\\u003c").replace(">", "\\u003e") + ";"


def stale(fw, root, built_from=None):
    """Why app/ here can't be vouched for as the source of this firmware, or None when it can.

    The page describes the firmware from app/ as it is here (its release), so app/ must be the
    commit the firmware's source link names: no change to a tracked file and no file git doesn't
    know. A release's link names the public repo's tag instead (/archive/refs/tags/v1.0.zip), and the
    laptop builds before that tag exists, so built_from says which commit it built. Without one, a tag of
    that name here answers, as in the public repo. A link that names neither, or a commit this repo
    doesn't have, can't be checked, and counts as stale too."""
    import subprocess
    m = re.search(r"/archive/([0-9a-f]{7,40})\.zip$", fw["source"])
    tag = re.search(r"/archive/refs/tags/(v[0-9][0-9A-Za-z.]*)\.zip$", fw["source"])
    if not m and not tag:
        return "the firmware's source link (%s) names no commit, so app/ here can't be checked against it" % fw["source"]
    if m and built_from:
        return "the firmware's source link (%s) names its own commit, so --built-from doesn't apply" % fw["source"]
    if built_from and not re.fullmatch(r"[0-9a-f]{7,40}", built_from):
        return "--built-from takes the commit the laptop built, not %r" % built_from

    def git(*args):
        return subprocess.run(["git", "-C", root] + list(args), capture_output=True, text=True)
    try:
        commit = m.group(1) if m else built_from or git("rev-parse", "--verify", "--quiet", "refs/tags/%s^{commit}" % tag.group(1)).stdout.strip()
        if not commit:
            return "the firmware's source link names the tag %s, which this repo doesn't have, and no --built-from says which commit the laptop built" % tag.group(1)
        if git("cat-file", "-e", commit + "^{commit}").returncode:
            return "the firmware was built from commit %s, which this repo doesn't have, so app/ here can't be checked against it" % commit[:12]
        diff = git("diff", "--name-only", commit, "--", "app")
        extra = git("ls-files", "--others", "--exclude-standard", "--", "app")
    except OSError:
        return "git didn't run, so app/ here can't be checked against the firmware's commit %s" % commit[:12]
    if diff.returncode or extra.returncode:
        return "git couldn't compare app/ here with the firmware's commit %s" % commit[:12]
    files = diff.stdout.split() + extra.stdout.split()
    if files:
        return "the firmware was built from commit %s, and app/ here differs from it (%s)" % (
            commit[:12], ", ".join(files[:4]) + (" and %d more" % (len(files) - 4) if len(files) > 4 else ""))
    return None
