"""pictures.py <out folder> <width> <height>: the test pictures of compare.sh, twice the panel's size as a book's are.

Everything is drawn here, except the portrait (Grace Hopper, U.S. Navy, public domain) and the hills of the landscape
(elevations of the U.S. Geological Survey, public domain), which come with matplotlib when it is installed.
"""

import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT, W, H = sys.argv[1], int(sys.argv[2]) * 2, int(sys.argv[3]) * 2
rng = np.random.RandomState(251)
yy, xx = np.mgrid[0:H, 0:W].astype(float)
SAMPLES = os.environ.get("MPL_SAMPLES", "")


def fractal(w, h, first, octaves=7, gain=0.5):
    total = np.zeros((h, w))
    for o in range(octaves):
        n = first * 2**o
        small = Image.fromarray(rng.rand(n * h // w + 2, n + 2).astype(np.float32))
        total += gain**o * np.asarray(small.resize((w, h), Image.BICUBIC))
    total -= total.min()
    return total / total.max()


def font(size, bold=False):
    return ImageFont.truetype(f"DejaVuSerif{'-Bold' if bold else ''}.ttf", size)


def save(name, a, others=(1.5,), progressive=False):
    im = a if isinstance(a, Image.Image) else Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    im = im.convert("L")
    im.convert("RGB").save(f"{OUT}/{name}.jpg", quality=88, subsampling=2)
    if progressive:
        im.convert("RGB").save(f"{OUT}/{name}-prog.jpg", quality=88, subsampling=2, progressive=True)
    for times in others:  # a source this many times the size it is drawn at
        small = im.resize((round(W / 2 * times), round(H / 2 * times)), Image.LANCZOS)
        small.convert("RGB").save(f"{OUT}/{name}-x{int(times * 100)}.jpg", quality=80, subsampling=2)


def gradient():
    a = np.empty((H, W))
    top, mid = H // 3, 2 * H // 3
    a[:top] = 255 * xx[:top] / (W - 1)
    r = np.hypot(xx - W / 2, yy - H / 2) / (H / 6 * 1.4)
    a[top:mid] = 255 * (1 - r[top:mid])
    steps = np.linspace(16, 240, 8)
    a[mid:] = steps[np.minimum((xx[mid:] * 8 / W).astype(int), 7)]
    return a


def landscape():
    horizon = int(H * 0.45)
    sky = 150 + 80 * yy / horizon + 50 * (fractal(W, H, 3) - 0.5)
    a = sky.copy()
    try:
        z = np.load(f"{SAMPLES}/jacksboro_fault_dem.npz")["elevation"].astype(float)
        z = np.asarray(Image.fromarray(z.astype(np.float32)).resize((W, H - horizon), Image.BICUBIC), float)
    except OSError:
        z = 600 * fractal(W, H - horizon, 4)
    gy, gx = np.gradient(z)
    shade = (1 + 0.5 * gx / gx.std() * 0.7 + 0.35 * gy / gy.std()) * 0.5
    a[horizon:] = 30 + 170 * np.clip(shade, 0, 1) * (0.55 + 0.45 * np.linspace(0, 1, H - horizon)[:, None])
    for depth, tone in ((0.02, 165), (0.0, 120), (-0.03, 85)):
        ridge = horizon - H * (0.05 + depth) - H * 0.10 * np.asarray(fractal(W, 64, 3)[32])
        a = np.where((yy > ridge) & (yy < horizon + 4), tone + 14 * (fractal(W, H, 12) - 0.5), a)
    return a


def dark():
    a = 16 + 34 * fractal(W, H, 3) + 38 * np.exp(-(((xx - W * 0.66) / (W * 0.22)) ** 2 + ((yy - H * 0.3) / (H * 0.16)) ** 2))
    for i in range(9):  # trunks in front of the light
        x0, wide = W * (0.04 + i * 0.115), W * (0.012 + 0.012 * (i % 3))
        a = np.where(np.abs(xx - x0 - 0.02 * W * np.sin(yy / H * 4 + i)) < wide, a * 0.6, a)
    return a


def comic():
    im = Image.new("L", (W, H), 255)
    d = ImageDraw.Draw(im)
    m, g = W // 26, W // 40
    rows = [0, 0.36, 0.68, 1.0]
    cells = []
    for r in range(3):
        y0, y1 = m + (H - 2 * m) * rows[r], m + (H - 2 * m) * rows[r + 1] - g
        cut = [0.58, 0.42, 1.0][r]
        cells.append((m, y0, m + (W - 2 * m) * cut - (g if cut < 1 else 0), y1))
        if cut < 1:
            cells.append((m + (W - 2 * m) * cut, y0, W - m, y1))
    for i, (x0, y0, x1, y1) in enumerate(cells):
        w, h = x1 - x0, y1 - y0
        panel = Image.new("L", (int(w), int(h)), [215, 170, 235, 110, 200][i])
        p = ImageDraw.Draw(panel)
        p.rectangle((0, h * 0.72, w, h), fill=[150, 90, 185, 60, 130][i])
        for k in range(14):  # speed lines, hatching
            p.line((0, h * k / 14, w * 0.3, h * (0.2 + k / 24)), fill=0, width=2)
            p.line((w - 6 * k, h, w, h - 6 * k), fill=0, width=2)
        cx, cy, r = w * 0.55, h * 0.5, h * 0.2
        p.ellipse((cx - r * 1.3, cy + r * 0.8, cx + r * 1.3, cy + r * 3.4), fill=95, outline=0, width=6)
        p.ellipse((cx - r, cy - r, cx + r, cy + r), fill=228, outline=0, width=6)
        p.chord((cx - r, cy - r, cx + r, cy + r), 180, 360, fill=40, outline=0, width=6)
        for s in (-1, 1):
            p.ellipse((cx + s * r * 0.4 - r * 0.13, cy + r * 0.1, cx + s * r * 0.4 + r * 0.13, cy + r * 0.4), fill=0)
        p.arc((cx - r * 0.45, cy + r * 0.2, cx + r * 0.45, cy + r * 0.75), 20, 160, fill=0, width=5)
        p.ellipse((w * 0.03, h * 0.03, w * 0.72, h * 0.27), fill=255, outline=0, width=5)
        p.text((w * 0.375, h * 0.15), ["Wait! The grid is gone?", "Look closer.", "Hm.", "Now it is noise.", "Which one\nreads better on paper?"][i],
               fill=0, font=font(int(min(w / 17, h / 12))), anchor="mm", align="center")
        im.paste(panel, (int(x0), int(y0)))
        d.rectangle((x0, y0, x1, y1), outline=0, width=7)
    return im


def scan():
    words = ("The keeper wound the lamp at dusk and wrote the weather in a narrow book. Rain from the west, a slow swell, "
             "one sail far out that did not answer. He had learned to set down only what he saw, for the men who read "
             "these pages later would not care what he had feared. ").split()
    im = Image.new("L", (W, H), 0)
    d = ImageDraw.Draw(im)
    f, x, y, i, left = font(W // 34), W * 0.11, H * 0.12, 0, W * 0.11
    d.text((W / 2, H * 0.07), "CHAPTER THE THIRD", fill=255, font=font(W // 26, True), anchor="mm")
    while y < H * 0.92:
        word = words[i % len(words)] + " "
        if x + d.textlength(word, font=f) > W * 0.9:
            x, y = left, y + W // 22
        d.text((x, y), word, fill=255, font=f)
        x, i = x + d.textlength(word, font=f), i + 1
    ink = np.asarray(im.rotate(0.6, Image.BICUBIC).filter(ImageFilter.GaussianBlur(1.1)), float) / 255
    paper = 222 - 46 * (xx / W) ** 3 - 22 * (yy / H) ** 2 + 12 * (fractal(W, H, 5) - 0.5) + rng.normal(0, 3, (H, W))
    return paper * (1 - ink * 0.80)


def manga():
    """Flat grays beside dot screens of the same tone, black shapes and thin lines on white."""
    a = np.full((H, W), 255.0)
    for i, tone in enumerate((225, 190, 150, 110)):
        top, bottom = int(H * (0.04 + 0.16 * i)), int(H * (0.18 + 0.16 * i))
        a[top:bottom, int(W * 0.04) : int(W * 0.34)] = tone
        for k, pitch in enumerate((8.5, 12.0)):  # lines at 45 degrees, as printed screens
            x0, x1 = int(W * (0.36 + 0.31 * k)), int(W * (0.65 + 0.31 * k))
            u, v = (xx + yy) / pitch * np.pi * 2**0.5, (xx - yy) / pitch * np.pi * 2**0.5
            dots = 0.5 + 0.25 * (np.cos(u) + np.cos(v))
            cut = np.quantile(dots[top:bottom, x0:x1], tone / 255)
            a[top:bottom, x0:x1] = np.where(dots[top:bottom, x0:x1] > cut, 0, 255)
    im = Image.fromarray(a.astype(np.uint8))
    d = ImageDraw.Draw(im)
    for i in range(40):
        d.line((W * 0.04, H * 0.97, W * (0.04 + 0.023 * i), H * 0.70), fill=0, width=1 + i % 4)
    d.ellipse((W * 0.5, H * 0.72, W * 0.9, H * 0.9), fill=255, outline=0, width=6)
    d.text((W * 0.7, H * 0.81), "Where did\nthe sky go?", fill=0, font=font(W // 28), anchor="mm", align="center")
    return im.filter(ImageFilter.GaussianBlur(0.6))


def cover():
    a = landscape() * 0.75 + 20
    a[: int(H * 0.42)] = np.maximum(a[: int(H * 0.42)] - 70 * (1 - yy[: int(H * 0.42)] / (H * 0.42)), 0)
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    d.text((W / 2, H * 0.16), "THE LONG\nWINTER ROAD", fill=250, font=font(W // 10, True), anchor="mm", align="center")
    d.text((W / 2, H * 0.29), "a novel in four seasons", fill=225, font=font(W // 26), anchor="mm")
    d.rectangle((0, H * 0.88, W, H), fill=24)
    d.text((W / 2, H * 0.94), "E. M. HARTLAND", fill=205, font=font(W // 18), anchor="mm")
    return im


save("gradient", gradient())
save("landscape", landscape(), progressive=True)
save("dark", dark())
save("comic", comic())
save("manga", manga())
save("cover", cover())
save("scan", scan())
try:
    face = Image.open(f"{SAMPLES}/grace_hopper.jpg").convert("L")
    w, h = face.size
    cut = min(w, h * W // H)
    save("portrait", face.crop(((w - cut) // 2, 0, (w - cut) // 2 + cut, cut * H // W)).resize((W, H), Image.LANCZOS), (1.5, 0.8))
except OSError as e:
    print("no portrait:", e)
