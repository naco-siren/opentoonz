#!/usr/bin/env python3
"""Writes the picture files that test_image_formats.cpp reads
(doc/nexttoonz_core_noqt.md, step 14a), into core/data/image_formats/.

They are made by Pillow (and the psd by hand, below), not by OpenToonz, so
that the readers are checked against files they did not write. The files
are committed; this script only documents how they were made and remakes
them if a case is added:

    <python with Pillow> gen_image_format_fixtures.py <output dir>

Pillow is needed only to remake the files: CI and the tests themselves
need neither Python nor Pillow.

Every picture is the same pattern (pattern() below), 37 x 23 pixels: odd
sizes, so that row padding and strides are exercised.
"""

import os
import struct
import sys

from PIL import Image

W, H = 37, 23


def pattern(x, y):
    r = (x * 13 + y * 7) & 255
    g = ((x * 5) ^ (y * 11)) & 255
    b = ((x + y * 3) * 2) & 255
    a = (x * 31 + y * 23) & 255
    if x < 4:  # a fully transparent and a fully opaque band
        a = 0
    elif x >= W - 4:
        a = 255
    return r, g, b, a


def rgba():
    img = Image.new("RGBA", (W, H))
    img.putdata([pattern(x, y) for y in range(H) for x in range(W)])
    return img


def write_all(out):
    os.makedirs(out, exist_ok=True)

    def path(name):
        return os.path.join(out, name)

    src = rgba()
    rgb = src.convert("RGB")
    grey = rgb.convert("L")

    # png
    src.save(path("png_rgba8.png"))
    rgb.save(path("png_rgb8.png"))
    grey.save(path("png_grey8.png"))
    src.convert("LA").save(path("png_greyalpha8.png"))
    rgb.quantize(colors=16, method=Image.Quantize.MEDIANCUT,
                 dither=Image.Dither.NONE).save(path("png_palette.png"))
    grey16 = Image.new("I;16", (W, H))
    grey16.putdata([(x * 1777 + y * 2311) & 0xFFFF
                    for y in range(H) for x in range(W)])
    grey16.save(path("png_grey16.png"))

    # tga
    rgb.save(path("tga_rgb.tga"))
    src.save(path("tga_rgba_rle.tga"), compression="tga_rle")
    grey.save(path("tga_grey.tga"))

    # sgi (read through both extensions OpenToonz registers)
    rgb.save(path("sgi_rgb.sgi"), format="SGI")
    src.save(path("sgi_rgba.rgb"), format="SGI")
    grey.save(path("sgi_grey.sgi"), format="SGI")

    # tif
    src.save(path("tif_rgba_lzw.tif"), compression="tiff_lzw")
    rgb.save(path("tif_rgb_none.tif"), compression=None)
    rgb.save(path("tif_rgb_packbits.tif"), compression="packbits")
    rgb.save(path("tif_rgb_deflate.tif"), compression="tiff_adobe_deflate")
    grey.save(path("tif_grey.tif"))
    grey.point(lambda v: 255 if v >= 128 else 0).convert("1").save(
        path("tif_bw.tif"))

    # bmp (tnzcore)
    rgb.save(path("bmp_rgb.bmp"))
    grey.save(path("bmp_grey.bmp"))

    # jpg (tnzcore): lossy, compared with a tolerance
    rgb.save(path("jpg_rgb.jpg"), quality=95, subsampling=0)
    grey.save(path("jpg_grey.jpg"), quality=95)

    with open(path("psd_layers.psd"), "wb") as f:
        f.write(psd())

    with open(path("svg_shapes.svg"), "w", newline="\n") as f:
        f.write(SVG)


# A psd with four layers, written by hand (Pillow does not write psd):
# 64 x 48, RGB, 8 bits, uncompressed, a ResolutionInfo of 72 dpi. The
# layer names are the legacy (Pascal, system encoding) ones only, no 'luni'
# block: "bg", a Japanese name in Shift-JIS (what TLevelReaderPsd looks a
# layer up by, decision Q14-C), "line", and one whose Shift-JIS bytes
# contain 0x5c (TRAIL_5C_NAME). The merged image is its own pattern, not
# the composite: the reader returns it as it is.
PW, PH = 64, 48
JAPANESE_NAME = "キャラ"  # katakana "kyara"
# kanji "hyou" and katakana "so": in Shift-JIS both end in the byte 0x5c,
# the ASCII backslash
TRAIL_5C_NAME = "表ソ"


def be16(v):
    return struct.pack(">h", v)


def be32(v):
    return struct.pack(">i", v)


def pascal4(name):
    """A Pascal string padded with zeros to a multiple of 4 bytes."""
    data = bytes([len(name)]) + name
    while len(data) % 4:
        data += b"\0"
    return data


def psd_layers():
    # (name, top, left, bottom, right, pixel function of (x, y) in the layer)
    return [
        (b"bg", 0, 0, PH, PW,
         lambda x, y: ((x * 4) & 255, (y * 5) & 255, 96, 255)),
        (JAPANESE_NAME.encode("shift_jis"), 8, 10, 40, 42,
         lambda x, y: (200, (x * 7) & 255, (y * 7) & 255,
                       (x * 8 + y * 3) & 255)),
        (b"line", 20, 4, 24, 60,
         lambda x, y: (10, 20, 30, 255 if x % 3 else 128)),
        (TRAIL_5C_NAME.encode("shift_jis"), 30, 30, 46, 62,
         lambda x, y: ((x * 9) & 255, 240, (y * 13) & 255, 200)),
    ]


def psd():
    out = bytearray()
    # header
    out += b"8BPS" + be16(1) + b"\0" * 6 + be16(3) + be32(PH) + be32(PW)
    out += be16(8) + be16(3)
    # color mode data
    out += be32(0)
    # image resources: ResolutionInfo (1005), 72 dpi
    res = be32(72 << 16) + be16(1) + be16(1) + be32(72 << 16) + be16(1) + be16(1)
    block = b"8BIM" + be16(1005) + b"\0\0" + be32(len(res)) + res
    out += be32(len(block)) + block

    # layer and mask information
    records = bytearray()
    channel_data = bytearray()
    layers = psd_layers()
    for name, top, left, bottom, right, fn in layers:
        w, h = right - left, bottom - top
        planes = {c: bytearray() for c in (-1, 0, 1, 2)}
        for y in range(h):
            for x in range(w):
                r, g, b, a = fn(x, y)
                planes[0].append(r)
                planes[1].append(g)
                planes[2].append(b)
                planes[-1].append(a)
        records += be32(top) + be32(left) + be32(bottom) + be32(right)
        records += be16(4)
        for c in (-1, 0, 1, 2):
            records += be16(c) + be32(2 + len(planes[c]))
        records += b"8BIMnorm" + bytes([255, 0, 0, 0])
        extra = be32(0) + be32(0) + pascal4(name)
        records += be32(len(extra)) + extra
        for c in (-1, 0, 1, 2):
            channel_data += be16(0) + planes[c]
    layer_info = be16(len(layers)) + records + channel_data
    if len(layer_info) % 2:
        layer_info += b"\0"
    lmi = be32(len(layer_info)) + layer_info + be32(0)
    out += be32(len(lmi)) + lmi

    # merged image: raw, planar R, G, B
    out += be16(0)
    for c in range(3):
        for y in range(PH):
            for x in range(PW):
                out.append(((x + 1) * (c + 3) + y * (c + 1) * 2) & 255)
    return bytes(out)


SVG = """<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" width="200" height="120" viewBox="0 0 200 120">
  <rect x="10" y="10" width="60" height="40" fill="#ff8000" stroke="#000000" stroke-width="2"/>
  <circle cx="120" cy="40" r="25" fill="#2060c0"/>
  <path d="M 20 100 C 60 60, 100 140, 180 90" fill="none" stroke="#108020" stroke-width="4"/>
  <polygon points="150,110 190,110 170,75" fill="#c02040" stroke="#400010" stroke-width="1.5"/>
</svg>
"""

if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    write_all(sys.argv[1])
