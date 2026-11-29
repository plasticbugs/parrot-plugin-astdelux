#!/usr/bin/env python3
"""piccmp.py -- the plugin's vector pictures against MAME's (adcompare.sh).

    piccmp.py SNAPDIR MODEL.pix [--out DIR] [--show N]

SNAPDIR has MAME's snapshots, mameNNNNN.png (snap.lua: MAME draws the
vectors at 640 x 480, antialiased, through the cyan overlay). MODEL.pix has
the plugin's pictures of the same frames (adhost -pix: 256 x 192, the
vectors in the middle 240 x 181, as src/adcv.h places them).

MAME's lines are wider and soft, and the plugin's are one console pixel,
so the pictures are compared on the console's grid: a console pixel is lit
in MAME's picture when any of the MAME pixels it covers is lit (16 of 255
or more: MAME draws the game's dimmest lines, z 7, at about 54). For each
frame:

  on MAME's   the plugin's lit pixels with one of MAME's within a pixel
  of MAME's   MAME's lit pixels with one of the plugin's within a pixel

and the same over every frame. --out writes the first N frames (--show,
default 4) as PNGs: MAME's on the console's grid, the plugin's, and where
they differ. Python's standard library only (the kit's tools/png256.py).
"""
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import png256  # noqa: E402

X0, Y0, W, H = 8, 6, 240, 181          # src/adcv.h's ADCV_X0, ADCV_Y0, ADCV_W, ADCV_H


def mame_grid(path):
    w, h, rows = png256.read(path)
    grid = [[False] * 256 for _ in range(192)]
    for my in range(h):
        py = Y0 + my * H // h
        r = rows[my]
        g = grid[py]
        for mx in range(w):
            if max(r[mx]) >= 16:
                g[X0 + mx * W // w] = True
    return grid


def near(grid, x, y):
    for dy in (-1, 0, 1):
        yy = y + dy
        if 0 <= yy < 192:
            row = grid[yy]
            for dx in (-1, 0, 1):
                xx = x + dx
                if 0 <= xx < 256 and row[xx]:
                    return True
    return False


def main():
    args = sys.argv[1:]
    out, show = None, 4
    if "--out" in args:
        i = args.index("--out")
        out = args[i + 1]
        del args[i:i + 2]
    if "--show" in args:
        i = args.index("--show")
        show = int(args[i + 1])
        del args[i:i + 2]
    if len(args) != 2:
        sys.exit(__doc__)
    snapdir, pix = args
    model = {n: png256.pix_rows(w, h, px) for n, w, h, px in png256.pix_frames(pix)}
    snaps = sorted(f for f in os.listdir(snapdir) if re.fullmatch(r"mame\d+\.png", f))
    tot = [0, 0, 0, 0]
    shown = 0
    if out:
        os.makedirs(out, exist_ok=True)
    for f in snaps:
        n = int(f[4:-4])
        if n not in model:
            continue
        mg = mame_grid(os.path.join(snapdir, f))
        rows = model[n]
        pg = [[max(rows[y][x]) > 32 for x in range(256)] for y in range(192)]
        on = [0, 0]
        of = [0, 0]
        for y in range(192):
            for x in range(256):
                if pg[y][x]:
                    on[1] += 1
                    on[0] += near(mg, x, y)
                if mg[y][x]:
                    of[1] += 1
                    of[0] += near(pg, x, y)
        tot[0] += on[0]
        tot[1] += on[1]
        tot[2] += of[0]
        tot[3] += of[1]
        print(f"frame {n:5d}: {on[0]:5d} of the plugin's {on[1]:5d} lit pixels on MAME's lines"
              f" ({100 * on[0] / max(on[1], 1):5.1f}%), {of[0]:5d} of MAME's {of[1]:5d}"
              f" ({100 * of[0] / max(of[1], 1):5.1f}%)")
        if out and shown < show:
            shown += 1
            cyan = (66, 235, 245)
            mrows = [[cyan if mg[y][x] else (0, 0, 0) for x in range(256)] for y in range(192)]
            png256.write(os.path.join(out, f"mame{n:05d}.png"), mrows)
            png256.write(os.path.join(out, f"plugin{n:05d}.png"), rows)
    if tot[1] or tot[3]:
        print(f"all frames: {100 * tot[0] / max(tot[1], 1):.2f}% of the plugin's lit pixels on MAME's lines,"
              f" {100 * tot[2] / max(tot[3], 1):.2f}% of MAME's lit pixels by the plugin's")


if __name__ == "__main__":
    main()
