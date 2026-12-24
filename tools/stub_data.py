#!/usr/bin/env python3
"""
Placeholder data, so CI can compile every port without a copy of the game: an empty pack
and blank icons. A program built with it stops at once ("pack.bin is missing"); use
tools/convert_assets.py for a playable one. Files that already exist are left alone.
"""
import os
import struct

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def put(path, save):
    path = os.path.join(ROOT, path)
    if not os.path.exists(path):
        os.makedirs(os.path.dirname(path), exist_ok=True)
        save(path)


def raw(data):
    def save(path):
        with open(path, "wb") as f:
            f.write(data)
    return save


def picture(w, h, colours=None):
    img = Image.new("RGB", (w, h))
    return lambda path: (img.quantize(colours) if colours else img).save(path)


big_endian = struct.pack(">4sIII", b"PXPK", 0, 0, 0)
little_endian = struct.pack("<4sIII", b"PXPK", 0, 0, 0)

put("data/pack.bin", raw(big_endian))                       # Wii, linked into the program
for folder in ("ports/data", "ports/data/nds/files", "mac/data"):
    put(folder + "/pack.bin", raw(little_endian))
for name, size in (("icon.png", (128, 48)), ("icon.jpg", (256, 256)), ("icon-wiiu.png", (128, 128)),
                   ("icon-3ds.png", (48, 48))):
    put("ports/data/" + name, picture(*size))
for name, size in (("tv-splash.png", (1280, 720)), ("drc-splash.png", (854, 480))):
    put("ports/data-wiiu/" + name, picture(*size))
put("ports/data/nds/icon.bmp", picture(32, 32, 16))

# the Mac build copies these into the application
for name in ("pacman.icns", "ptm.icns"):
    put("mac/data/" + name, raw(b"icns" + struct.pack(">I", 8)))
for name in ("player1icon.png", "player2icon.png"):
    put("mac/data/" + name, picture(32, 32))
os.makedirs(os.path.join(ROOT, "mac/data/music"), exist_ok=True)
