#!/usr/bin/env python3
"""make_icons.py - the app's icon and the project's logo from the wizard (docs/images/logo.png, 1024 x 1024). Needs Pillow and numpy.

Run again only if the picture changes: what it makes is in the repository (platform/android/res), so that building the APK needs no Python.
An adaptive icon is 108 dp wide; a phone shows the middle 72, cut to a circle, a rounded square... The picture is placed so that the circle that holds
all of the wizard, the ball and RCPL (CENTRE, RADIUS) is just inside the smallest of these. Past the picture's edges its field of dots goes on."""
import os
import numpy as np
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CENTRE, RADIUS, INSIDE = (508, 556), 447, 35.0          # in the picture's pixels; the radius in dp
DOTS_X, DOTS_Y = 90, 513                                # 7 dots across, 40 down: whole numbers of them in whole pixels


def smaller(a, size):
    """In linear light: the glow of small dots between black ones stays as bright as it looks"""
    lin = (a.astype(np.float32) / 255) ** 2.2
    planes = [Image.fromarray(lin[..., c]).resize((size, size), Image.LANCZOS) for c in range(3)]
    return Image.fromarray((np.clip(np.stack([np.asarray(p) for p in planes], -1), 0, 1) ** (1 / 2.2) * 255 + 0.5).astype(np.uint8))


def around(pic, x0, y0, size):
    """A square of the picture that may go past its edges: there, the columns at its left, that hold dots alone, in step with their pitch"""
    ys, xs = np.arange(y0, y0 + size), np.arange(x0, x0 + size)
    past = ((ys < 0) | (ys >= 1024))[:, None] | ((xs < 0) | (xs >= 1024))[None]
    fy = np.where((ys < 0) | (ys >= 1024), ys % DOTS_Y, ys)
    dots = pic[np.ix_(fy, xs % DOTS_X)]
    return np.where(past[..., None], dots, pic[np.ix_(np.clip(ys, 0, 1023), np.clip(xs, 0, 1023))])


def save(im, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path, optimize=True)         # all its colours: with 256 the small ones turned pink


def main():
    pic = np.asarray(Image.open(os.path.join(ROOT, "docs/images/logo.png")).convert("RGB"))
    res = os.path.join(ROOT, "platform/android/res")
    side = round(108 * RADIUS / INSIDE)
    layer = around(pic, CENTRE[0] - side // 2, CENTRE[1] - side // 2, side)
    dots = around(pic, -40 * DOTS_X, -10 * DOTS_Y, side)
    flat = around(pic, CENTRE[0] - 480, CENTRE[1] - 480, 960)
    for name, dp in (("mdpi", 1), ("hdpi", 1.5), ("xhdpi", 2), ("xxhdpi", 3), ("xxxhdpi", 4)):
        d = os.path.join(res, "mipmap-" + name)
        save(smaller(layer, int(108 * dp)), os.path.join(d, "ic_launcher_foreground.png"))
        save(smaller(dots, int(108 * dp)), os.path.join(d, "ic_launcher_background.png"))
        n = int(48 * dp)
        old, mask = smaller(flat, n).convert("RGBA"), Image.new("L", (n * 4, n * 4))
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, n * 4 - 1, n * 4 - 1), n * 4 * 0.2, 255)
        old.putalpha(mask.resize((n, n), Image.LANCZOS))
        save(old, os.path.join(d, "ic_launcher.png"))
    save(smaller(flat, 480), os.path.join(ROOT, "platform/portmaster/port/pinball-lounge/cover.png"))     # a handheld's list of ports


main()
