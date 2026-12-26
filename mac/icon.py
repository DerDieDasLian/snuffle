#!/usr/bin/env python3
"""Builds mac/snuffle.icns from mac/icon.svg and data/snuffle.svg. Needs rsvg-convert; run it after changing the icon."""
import os, re, struct, subprocess
here = os.path.dirname(os.path.abspath(__file__))
critter = re.sub(r"^<svg[^>]*>|</svg>\s*$", "", open(here + "/../data/snuffle.svg").read().strip())
svg = open(here + "/icon.svg").read().replace("@CRITTER@", critter).encode()
out = b""
for kind, size in (("icp4", 16), ("ic11", 32), ("icp5", 32), ("ic12", 64), ("ic07", 128), ("ic13", 256), ("ic08", 256), ("ic14", 512), ("ic09", 512), ("ic10", 1024)):
    png = subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size)], input=svg, capture_output=True, check=True).stdout
    out += kind.encode() + struct.pack(">I", len(png) + 8) + png
open(here + "/snuffle.icns", "wb").write(b"icns" + struct.pack(">I", len(out) + 8) + out)
