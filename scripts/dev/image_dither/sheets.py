"""sheets.py <decoded folder> <out folder>: side-by-side sheets and numbers from compare.sh."""

import glob
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

IN, OUT = sys.argv[1:3]
TITLE = {"bayer": "Bayer, nearest (today)", "bayerarea": "Bayer, averaged", "fsnear": "diffusion, nearest", "fs": "diffusion, averaged",
         "serp": "same, serpentine", "fs75": "same, 75%", "png": "as PNG (straight tones)", "reader": "the reader", "source": "before dithering"}
CROP = {"gradient": (150, 470), "portrait": (180, 230), "landscape": (190, 260), "comic": (150, 90), "scan": (60, 110),
        "dark": (260, 170), "manga": (120, 100), "cover": (120, 60)}
label = ImageFont.truetype("DejaVuSans.ttf", 18)


def load(name):
    return np.asarray(Image.open(f"{IN}/{name}.pgm"), float)


def sheet(tiles, path, across=9):
    w, h = tiles[0][1].shape[::-1]
    rows = -(-len(tiles) // across)
    im = Image.new("L", (min(across, len(tiles)) * (w + 12) - 12, rows * (h + 30)), 255)
    d = ImageDraw.Draw(im)
    for i, (t, a) in enumerate(tiles):
        x, y = i % across * (w + 12), i // across * (h + 30)
        d.text((x + 4, y + 3), t, fill=0, font=label)
        im.paste(Image.fromarray(a.astype(np.uint8)), (x, y + 30))
    im.save(path)


def eye(a, sigma):
    f = [np.fft.fftfreq(n) for n in a.shape]
    g = np.exp(-2 * np.pi**2 * sigma**2 * (f[0][:, None] ** 2 + f[1][None, :] ** 2))
    return np.fft.ifft2(np.fft.fft2(a) * g).real


def target(mean, mode, v):
    """The averaged picture through the variant's own mean tones."""
    if v == "png":
        return mean
    if v.startswith("bayer"):
        if mode == "mono":
            return mean
        grid = mean[..., None] + np.linspace(-42, 37, 80)
        return np.minimum(np.floor(np.clip(grid, 0, 255) / 64), 3).mean(-1) * 85
    low, span = (8, 240) if mode == "mono" else (29, 203)
    return np.clip((mean - low) * 255 / span, 0, 255)


names = sorted({os.path.basename(p).split("_")[0] for p in glob.glob(f"{IN}/*_source_gray.pgm")})
print("rms error (0-255) against the averaged picture in the variant's own tones, after a blur of 1 / 1.5 / 2.5 px;")
print("flat: the same at 1.5 px inside the even patches of gradient; dots: % of pixels off white where the source is 236-252")
for mode in ("gray", "mono"):
    print(f"\n{mode:16}{'':10}{'1 px':>7}{'1.5 px':>8}{'2.5 px':>8}{'flat':>7}{'dots':>8}")
    for n in names:
        mean = load(f"{n}_source_gray")
        near_white = (mean >= 236) & (mean <= 252)
        x, y = CROP[n.split("-")[0]]
        big, plain = [("before dithering", np.kron(mean[y : y + 200, x : x + 200], np.ones((3, 3))))], [("before dithering", mean)]
        for v in ("bayer", "bayerarea", "fsnear", "fs", "serp", "fs75", "png"):
            out = load(f"{n}_{v}_{mode}")
            err = out - target(mean, mode, v)
            m = 12
            rms = [np.sqrt((eye(err, s)[m:-m, m:-m] ** 2).mean()) for s in (1, 1.5, 2.5)]
            line = f"{n:16}{v:10}" + "{:7.2f}{:8.2f}{:8.2f}".format(*rms)
            flat = ""
            if n.startswith("gradient"):
                e, (h, w) = eye(err, 1.5), err.shape
                flat = "%.2f" % np.sqrt(np.mean([(e[h * 3 // 4 : h - 20, w * i // 8 + 12 : w * (i + 1) // 8 - 12] ** 2).mean() for i in range(8)]))
            dots = "%.1f%%" % (100 * (out[near_white] < 255).mean()) if near_white.mean() > 0.01 else ""
            print(line + f"{flat:>7}{dots:>8}")
            big.append((TITLE[v], np.kron(out[y : y + 200, x : x + 200], np.ones((3, 3)))))
            plain.append((TITLE[v], out))
        sheet(big, f"{OUT}/{n}-{mode}-3x.png", 4)
        sheet([plain[i] for i in (1, 4, 7)], f"{OUT}/{n}-{mode}-100.png")
        if mode == "gray":  # the black and white frame before the gray pass: all but white is black
            sheet([(t, np.where(a == 255, 255, 0)) for t, a in (plain[1], plain[4], plain[7])], f"{OUT}/{n}-firstpass.png")
