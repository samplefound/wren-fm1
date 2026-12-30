#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
"""
The facts page/test/generate.py holds a page to, from the laptop's real firmware instead of the fixture's
stand-in, so the installer walk runs on the page that goes on the unit.

    python3 -I page/test/realfacts.py OUT
    python3 -I page/test/generate.py OUT build/page

It reads firmware/FM1-Official-Open-Source.html with page/firmware.py, the reader page/build.py uses, and
writes OUT/facts.json in fixture.py's shape. The walk then runs on build/page's Wren × FM-1.html, built
from that same firmware; a page carrying any other build fails it.
"""
import hashlib
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "page"))
import firmware  # noqa: E402

# The fixture's stand-in for another build already on the FM-1, so the update scenarios match fixture.py's.
OTHER = b"Frank x FM-1 other build"


def main(argv):
    if len(argv) != 2:
        sys.exit(__doc__)
    out = os.path.abspath(argv[1])
    os.makedirs(out, exist_ok=True)
    real = firmware.read(os.path.join(ROOT, "firmware", "FM1-Official-Open-Source.html"), ROOT)
    pkg = real["package"]
    product, flash, loader = firmware.inspect(firmware._bytes(pkg, "the firmware package"))
    with open(os.path.join(ROOT, "sdk", "firmware", "FM-1_015.fwsc"), "rb") as fh:
        stock = fh.read()
    _, stock_flash, stock_loader = firmware.inspect(stock)
    sha = lambda b: hashlib.sha256(b).hexdigest()
    facts = {
        "build_id": pkg["build_id"], "product": pkg.get("product", product), "release_version": pkg.get("release_version"),
        "package_sha256": pkg["sha256"], "flash_sha256": sha(flash), "flash_bytes": len(flash),
        "loader_sha256": sha(loader), "other_build_id": sha(OTHER),
        "stock_sha256": sha(stock), "stock_flash_sha256": sha(stock_flash), "stock_loader_sha256": sha(stock_loader),
        "source_url": real["source"],
    }
    with open(os.path.join(out, "facts.json"), "w") as fh:
        json.dump(facts, fh, indent=1)
    print("facts for build %s (package %s, %d-byte flash image), source %s"
          % (facts["build_id"][:16], facts["package_sha256"][:16], facts["flash_bytes"], facts["source_url"]))


if __name__ == "__main__":
    main(sys.argv)
