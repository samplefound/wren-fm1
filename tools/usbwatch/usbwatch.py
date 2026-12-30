#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
"""
usbwatch: log every change in the FM-1 devices the Mac sees on USB, with the time, while a firmware
goes on. Read-only: it only reads ioreg.

    python3 -I tools/usbwatch/usbwatch.py [SECONDS]

Each line is a time and what's there, so an update reads as a sequence of the FM-1's states:
  FM1 Community        3654:7756  M-VAVE's Open firmware and Frank x FM-1, the unit ID as serial
  FM-1                 4c4a:c755  stock firmware
  USB Composite Device 4d4a:4155  M-VAVE's updater, mid-update
  WL80UBOOT1.00        4c4a:8057  the chip's ROM download mode (M-Flasher, the RP2040 recovery)
  (no FM-1 on USB)                a restart, or a unit that never came back
It reads twice a second, for SECONDS (default an hour). Beta 1's hang was seen this way, by hand.
"""
import re
import subprocess
import sys
import time

VENDORS = {0x4c4a, 0x4d4a, 0x3654}


def seen():
    out = subprocess.run(["ioreg", "-p", "IOUSB", "-l", "-w0"], capture_output=True, text=True).stdout
    devs = []
    for block in re.split(r"\+-o ", out)[1:]:
        v = re.search(r'"idVendor" = (\d+)', block)
        p = re.search(r'"idProduct" = (\d+)', block)
        if not v or not p or int(v.group(1)) not in VENDORS:
            continue
        n = re.search(r'"USB Product Name" = "([^"]*)"', block)
        s = re.search(r'"USB Serial Number" = "([^"]*)"', block)
        devs.append("%s %04x:%04x%s" % (n.group(1) if n else "?", int(v.group(1)), int(p.group(1)), " serial " + s.group(1) if s else ""))
    return sorted(devs)


def main(argv):
    end = time.time() + (float(argv[1]) if len(argv) > 1 else 3600)
    last = None
    while time.time() < end:
        now = seen()
        if now != last:
            print(time.strftime("%H:%M:%S"), "|", "; ".join(now) if now else "(no FM-1 on USB)", flush=True)
            last = now
        time.sleep(0.5)
    print(time.strftime("%H:%M:%S"), "| watch ended", flush=True)


if __name__ == "__main__":
    main(sys.argv)
