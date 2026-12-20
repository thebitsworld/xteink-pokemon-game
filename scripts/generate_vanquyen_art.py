#!/usr/bin/env python3
"""Build the Vạn Quyển SD-card art from the game's art in the inkdex repo.

The art is drawn and converted in inkdex (tools/game_img.py writes .ixi files
per device: 2-bit for still screens, 1-bit for fast refresh). This script turns
those into the 2-bit BMPs the firmware draws, under <out>/vanquyen/:

  dong-phu-<width>.bmp   Động phủ: the top of the cave background with the
                         cultivator meditating on the platform, already
                         composited (the renderer leaves white pixels
                         transparent, so a sprite cannot cover the background
                         on the device)
  thien-kiep-<width>.bmp Động phủ while the thiên kiếp trial runs: the same
                         size, a window of the storm around the cultivator
  dot-pha-<width>.bmp    the breakthrough screen: the whole storm, its bottom
                         band left white for the text (gray planes must stay
                         white under it)
  ngu-<width>.bmp        the sleep screen: the cultivator meditating on a
                         cliff, a white band at the bottom for the realm

The female look (PLAN 199) adds the same files with "-nu" after the base name
(dong-phu-nu-<width>.bmp, dong-phu-nu-ngang-..., thien-kiep-nu-..., dot-pha-nu-...,
ngu-nu-...) for whatever inkdex has drawn of it (tusi-thien-nu, thien-kiep-nu,
ngu-nu), and the scenes / icons tusi-ra-chieu-nu, tam-ma-nu, ban-do-dao-huu-nu.

In landscape (the game's orientation setting) Động phủ shows the art on the
left and the figures on the right; the sleep screen stays portrait:

  dong-phu-ngang-<width>.bmp    the left part of the landscape cave, the
                                cultivator on the platform
  thien-kiep-ngang-<width>.bmp  the same size, from the landscape storm
  dot-pha-ngang-<width>.bmp     the landscape storm over the white band
                                at the bottom (its top trimmed)

Spirit beasts (phase 3), one species per element and three forms by level,
the parts outside the sprite's mask white:

  thu-<species>-<form>-<width>.bmp        2-bit 256 px: the hatching screen
  thu-<species>-<form>-1b-<width>.bmp     1-bit 256 px (inkdex's dithered
                                          1-bit art): a beast's menu, on
                                          the fast B/W pages
  thu-<species>-<form>-nho-<width>.bmp    2-bit 128 px: the hộ pháp on the
                                          sleep screen
  thu-<species>-<form>-nho1b-<width>.bmp  1-bit 128 px: the hộ pháp's card on
                                          the Linh thú page
  trung-<grade>-nho1b-<width>.bmp         1-bit 128 px eggs

  yeuvuong-<slug>-nho1b-<width>.bmp      1-bit 128 px: the yêu vương at the
                                          end of a bí cảnh
  yeuvuong-<slug>-1b-<width>.bmp         1-bit 256 px: the same fight on a
                                          screen with room (the Plus)

Items and scenes (inkdex docs/hinh-can-lam.md), each written once its art is
in the inkdex build:

  <item>-icon-<width>.bmp     1-bit 48 px beside a row's text: herbs
                              (thao-duoc-<element>), pills (dan-<pill>), pháp
                              bảo (phap-bao-<element>-<kind>), yeu-dan,
                              linh-thach, bua-ho-phap, lo-dan, phuong-thi,
                              he-<element>, trung-<grade>
  <item>-icon32-<width>.bmp   1-bit 32 px on the battle screen: the beast's
                              commands (lenh-<command>) and the moves'
                              element (he-<element>)
  <scene>-nho1b-<width>.bmp   1-bit 128 px: lo-dan over Luyện đan,
                              phuong-thi over the Phường thị, loi-kiep on
                              the lôi kiếp battle

<species> is every slug of lib/VanQuyen's species table (linh thú, thú quý,
yêu thú: wild ones show on the battle screen, captured ones everywhere a
beast does), <form> 1-3, <grade> pham, linh, yeu, thanh, than, <slug> the
bí cảnh's yêu vương. A species or yêu vương not drawn yet in inkdex is
skipped: the firmware then shows the text alone.

<width> is the portrait screen width: 480 (X4 Pro, X4), 528 (X3) and 684
(Metalio Plus), also for the landscape files. The firmware picks the file
matching its screen, and falls back to the text-only Động phủ when it is
missing.

The Metalio Plus shows images at 16 levels (src/platform/PlusGray16.h): its
backgrounds and the beasts' 2-bit files (thu-...-<form> and -nho) are 4-bit
BMPs there, the backgrounds from inkdex's 4-bit Metalio art and the beasts
from their 4-bit Metalio sprites, shrunk to 256 and 128 px. Its 1-bit files
and icons are the X4 Pro's: the firmware draws those at fixed pixel sizes.

Usage:
  python3 scripts/generate_vanquyen_art.py --build ../inkdex/assets/game/build --out vanquyen-art-output

Copy <out>/vanquyen/ to the root of the SD card (or fs_/ for the simulator).
"""

import argparse
import os
import struct
import sys
import zlib

# (folder prefix of the backgrounds in the inkdex build, portrait width, portrait
# height, the backgrounds' bit depth, folder prefix of the sprites and icons)
DEVICES = (
    ("x4pro", 480, 800, "2bit", "x4pro"),
    ("x3", 528, 792, "2bit", "x3"),
    ("metalio", 684, 1216, "4bit", "x4pro"),
)
# Share of the screen height the art takes on Động phủ (the rest is the panel).
ART_SHARE = 0.6
# Background rows skipped above the art (on an 800-row portrait screen): the
# cave mouth starts a little lower.
BG_TOP = 40
# The storm's window starts at this share of the height: the cultivator stands
# in the lower middle of the picture.
STORM_TOP = 0.29
# Share of the screen height kept white at the bottom of the breakthrough screen.
BAND_SHARE = 0.24
# The same on the sleep screen (two lines: the realm, linh khí and quyển).
SLEEP_BAND_SHARE = 0.14
# Landscape Động phủ: the art's share of the screen width (the figures take the
# rest), and the rows left for the header and the button hints.
LAND_ART_SHARE = 0.59
LAND_CHROME_ROWS = 82  # on a 480-row landscape screen
# Where the cultivator sits on the landscape cave's platform, and how far under
# it the art ends, as shares of the height.
LAND_SEAT = 0.733
LAND_BELOW_SEAT = 0.142


def read_ixi(path):
    """Returns (width, height, bpp, pixels as rows of 0..max, mask rows or None)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"IXI1":
        sys.exit(f"{path}: not an .ixi file")
    width, height, bpp, flags = struct.unpack_from("<HHBB", data, 4)
    (crc,) = struct.unpack_from("<I", data, 12)
    if zlib.crc32(data[16:]) & 0xFFFFFFFF != crc:
        sys.exit(f"{path}: CRC mismatch")
    row_bytes = (width * bpp + 7) // 8
    top = (1 << bpp) - 1
    pixels = []
    for y in range(height):
        row = data[16 + y * row_bytes:16 + (y + 1) * row_bytes]
        pixels.append([(row[(x * bpp) // 8] >> (8 - bpp - (x * bpp) % 8)) & top for x in range(width)])
    mask = None
    if flags & 1:
        mask_bytes = (width + 7) // 8
        base = 16 + row_bytes * height
        mask = []
        for y in range(height):
            row = data[base + y * mask_bytes:base + (y + 1) * mask_bytes]
            mask.append([(row[x // 8] >> (7 - x % 8)) & 1 for x in range(width)])
    return width, height, bpp, pixels, mask


def write_bmp2(path, rows):
    """2-bit BMP, palette black, dark gray, light gray, white (index 3 = white)."""
    height = len(rows)
    width = len(rows[0])
    stride = ((width * 2 + 31) // 32) * 4
    palette = b"".join(struct.pack("<BBBB", v, v, v, 0) for v in (0, 85, 170, 255))
    offset = 14 + 40 + len(palette)
    body = bytearray()
    for row in reversed(rows):  # bottom-up
        line = bytearray(stride)
        for x, v in enumerate(row):
            line[x // 4] |= (v & 3) << (6 - (x % 4) * 2)
        body += line
    header = struct.pack("<2sIHHI", b"BM", offset + len(body), 0, 0, offset)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 2, 0, len(body), 2835, 2835, 4, 4)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(header + info + palette + body)


def write_bmp4(path, rows):
    """4-bit BMP, 16 grays from black (index 0) to white (index 15)."""
    height = len(rows)
    width = len(rows[0])
    stride = ((width * 4 + 31) // 32) * 4
    palette = b"".join(struct.pack("<BBBB", v * 17, v * 17, v * 17, 0) for v in range(16))
    offset = 14 + 40 + len(palette)
    body = bytearray()
    for row in reversed(rows):  # bottom-up
        line = bytearray(stride)
        for x, v in enumerate(row):
            line[x // 2] |= (v & 0x0F) << (0 if x % 2 else 4)
        body += line
    header = struct.pack("<2sIHHI", b"BM", offset + len(body), 0, 0, offset)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 4, 0, len(body), 2835, 2835, 16, 16)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(header + info + palette + body)


def write_bmp1(path, rows):
    """1-bit BMP, palette black, white (index 1 = white); rows hold 0 (black) or 1."""
    height = len(rows)
    width = len(rows[0])
    stride = ((width + 31) // 32) * 4
    palette = struct.pack("<BBBB", 0, 0, 0, 0) + struct.pack("<BBBB", 255, 255, 255, 0)
    offset = 14 + 40 + len(palette)
    body = bytearray()
    for row in reversed(rows):  # bottom-up
        line = bytearray(stride)
        for x, v in enumerate(row):
            if v:
                line[x // 8] |= 0x80 >> (x % 8)
        body += line
    header = struct.pack("<2sIHHI", b"BM", offset + len(body), 0, 0, offset)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 1, 0, len(body), 2835, 2835, 2, 2)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(header + info + palette + body)


# lib/VanQuyen's species table in order: linh thú, thú quý, then four yêu thú
# per element (Kim, Mộc, Thủy, Hỏa, Thổ).
SPECIES = (
    "kim-thu", "phong-lang", "bang-giao", "xich-diem-dieu", "huyen-quy",
    "bach-ho", "thanh-long", "huyen-vu", "phuong-hoang", "ky-lan",
    "kim-dao-duong-lang", "thiet-boi-hung", "kim-si-ung", "ngan-giac-nguu",
    "thanh-mang", "dang-yeu-chu", "lam-tru", "doc-phong",
    "hac-thuy-ngac", "han-bang-thiem", "thuy-mau-yeu", "bang-te-nguu",
    "hoa-dien-hau", "liet-diem-su", "hoa-nha", "dung-nham-tich",
    "sa-trung", "tho-long", "ban-son-tuong", "dong-huyet-buc",
)
# The bí cảnh yêu vương, lib/VanQuyen/VanQuyenBiCanh.cpp's bossSlug by element.
YEU_VUONG = ("kim-giac-yeu-vuong", "thien-nien-thu-yeu", "cuu-dau-thuy-xa", "viem-ma-bang", "hoang-tuyen-cu-hat")
GRADES = ("pham", "linh", "yeu", "thanh", "than")


def masked(path, white):
    """A sprite with everything outside its mask set to `white`."""
    w, h, bpp, pixels, mask = read_ixi(path)
    if mask is None:
        sys.exit(f"{path}: expected a sprite with a mask")
    return [[pixels[y][x] if mask[y][x] else white for x in range(w)] for y in range(h)]


def half(rows2):
    """2-bit rows at half size: the mean of each 2x2 block, 0.0 (black) to 1.0 (white)."""
    h, w = len(rows2) // 2, len(rows2[0]) // 2
    return [[(rows2[2 * y][2 * x] + rows2[2 * y][2 * x + 1] + rows2[2 * y + 1][2 * x] +
              rows2[2 * y + 1][2 * x + 1]) / 12.0 for x in range(w)] for y in range(h)]


def atkinson(gray):
    """1-bit rows from 0..1 gray, Atkinson dither (as inkdex's tools/game_img.py)."""
    h, w = len(gray), len(gray[0])
    g = [list(row) for row in gray]
    out = [[0] * w for _ in range(h)]
    for y in range(h):
        for x in range(w):
            v = 1 if g[y][x] >= 0.5 else 0
            out[y][x] = v
            err = (g[y][x] - v) / 8.0
            for dx, dy in ((1, 0), (2, 0), (-1, 1), (0, 1), (1, 1), (0, 2)):
                if 0 <= x + dx < w and y + dy < h:
                    g[y + dy][x + dx] += err
    return out


def sprite4(build, folder, size):
    """A 4-bit sprite (the Metalio's), its outside white, shrunk into size x size: rows of 0..15, or None."""
    path = os.path.join(build, folder, "metalio-4bit.ixi")
    if not os.path.isfile(path):
        return None
    return [[round(v * 15) for v in row] for row in shrink(masked(path, 15), size, 15)]


def beasts(build, device, width, out, levels16=False):
    missing = []
    for species in SPECIES:
        if not all(os.path.isdir(os.path.join(build, f"{species}-{form}")) for form in (1, 2, 3)):
            missing.append(species)
            continue
        for form in (1, 2, 3):
            folder = os.path.join(build, f"{species}-{form}")
            rows2 = masked(os.path.join(folder, f"{device}-2bit.ixi"), 3)
            small = half(rows2)
            files = (
                (f"thu-{species}-{form}", write_bmp2, rows2),
                (f"thu-{species}-{form}-1b", write_bmp1, masked(os.path.join(folder, f"{device}-1bit.ixi"), 1)),
                (f"thu-{species}-{form}-nho", write_bmp2, [[round(v * 3) for v in row] for row in small]),
                (f"thu-{species}-{form}-nho1b", write_bmp1, atkinson(small)),
            )
            if levels16:
                # The 2-bit ones at 16 levels from the 4-bit sprite, where inkdex has it.
                big = sprite4(build, f"{species}-{form}", 256)
                if big is not None:
                    files = ((f"thu-{species}-{form}", write_bmp4, big), files[1],
                             (f"thu-{species}-{form}-nho", write_bmp4, sprite4(build, f"{species}-{form}", 128)),
                             files[3])
            for name, writer, rows in files:
                writer(os.path.join(out, "vanquyen", f"{name}-{width}.bmp"), rows)
    for grade in GRADES:
        rows2 = masked(os.path.join(build, f"trung-{grade}", f"{device}-2bit.ixi"), 3)
        write_bmp1(os.path.join(out, "vanquyen", f"trung-{grade}-nho1b-{width}.bmp"), atkinson(half(rows2)))
    for slug in YEU_VUONG:
        folder = os.path.join(build, f"yeuvuong-{slug}")
        if not os.path.isdir(folder):
            missing.append(f"yeuvuong-{slug}")
            continue
        rows2 = masked(os.path.join(folder, f"{device}-2bit.ixi"), 3)
        write_bmp1(os.path.join(out, "vanquyen", f"yeuvuong-{slug}-nho1b-{width}.bmp"), atkinson(half(rows2)))
        # The 256-px one for the Plus's fights (inkdex's 1-bit art, as the beasts' -1b).
        write_bmp1(os.path.join(out, "vanquyen", f"yeuvuong-{slug}-1b-{width}.bmp"),
                   masked(os.path.join(folder, f"{device}-1bit.ixi"), 1))
    print(f"wrote the beasts, eggs and yêu vương for {width}")
    if missing:
        print(f"  not drawn yet, skipped: {', '.join(missing)}")


ELEMENTS = ("kim", "moc", "thuy", "hoa", "tho")
PILLS = ("tu-khi", "linh-thu", "ho-mach", "boi-nguyen", "tay-tuy")
PHAP_BAO_KINDS = ("kiem", "an", "thuan", "giap", "ngoa", "chau")
ICONS = (tuple(f"thao-duoc-{e}" for e in ELEMENTS) + tuple(f"dan-{p}" for p in PILLS) +
         tuple(f"phap-bao-{e}-{k}" for e in ELEMENTS for k in PHAP_BAO_KINDS) +
         ("yeu-dan", "linh-thach", "bua-ho-phap", "lo-dan", "phuong-thi", "tong-mon", "tang-kinh-cac") +
         tuple(f"he-{e}" for e in ELEMENTS) + tuple(f"trung-{g}" for g in GRADES) +
         # Tông môn quest items (docs/development/vanquyen-art-todo.md, 7): drawn later, skipped while missing.
         tuple(f"{k}-{g}" for k in ("khoang-thach", "yeu-cot", "linh-moc") for g in (1, 2, 3)) +
         # Tàng Kinh Các (art todo, 6): one book per element, the element's icon while missing.
         tuple(f"bi-tich-{e}" for e in ELEMENTS) +
         # Trận pháp (art todo, 11): one array per formation, none while missing.
         ("tran-tu-linh", "tran-ho-son", "tran-thanh-tam") +
         # The three lò đan (art todo, 2) and the yêu vương heads for the Bí cảnh rows (art todo, 3).
         ("lo-dan-tho-thiet", "lo-dan-thanh-dong", "lo-dan-tu-kim") +
         # The disciple (art todo, 9) for the Tông môn row; its scene goes over the list.
         ("de-tu",) +
         # The Trấn Yêu Tháp row on Bí cảnh and the disciples' bế quan (art todo, 12).
         ("tran-yeu-thap-nho", "be-quan") +
         # The bí cảnh map (UI review C1): chest, spirit spring, beast claws, the cultivator.
         ("ban-do-ruong", "ban-do-linh-tuyen", "ban-do-yeu-thu", "ban-do-dao-huu") +
         tuple(f"yeuvuong-{slug}-dau" for slug in YEU_VUONG) +
         # The female look (PLAN 199, art todo 14): the cultivator on the bí cảnh map.
         ("ban-do-dao-huu-nu",))
ICONS_SMALL = (("lenh-ho-the", "lenh-tro-cong", "lenh-hop-kich", "lenh-thu-phuc") + tuple(f"he-{e}" for e in ELEMENTS) +
               # The bí cảnh map's tiles on the X3/X4 (UI review 8): herbs, the yêu vương's head, the map icons.
               tuple(f"thao-duoc-{e}" for e in ELEMENTS) + tuple(f"yeuvuong-{slug}-dau" for slug in YEU_VUONG) +
               ("ban-do-ruong", "ban-do-linh-tuyen", "ban-do-yeu-thu", "ban-do-dao-huu", "ban-do-dao-huu-nu"))
# Over a list (lò đan, Phường thị, the Tông môn page, the Tàng Kinh Các, the trận pháp, Trấn Yêu Tháp, đệ tử, linh
# điền) or a fight (lôi kiếp, tâm ma).
SCENES = ("lo-dan", "phuong-thi", "loi-kiep", "tong-mon", "tang-kinh-cac", "tran-phap", "tam-ma", "tran-yeu-thap",
          "de-tu", "linh-dien",
          # The cultivator on our side of a fight (UI review 7).
          "tusi-ra-chieu",
          # The female look (PLAN 199, art todo 14).
          "tusi-ra-chieu-nu", "tam-ma-nu")
# The scenes again at 256 px for the Plus's 684-px screen (UI review 14).
SPRITE_LARGE_SCENE = 256


def shrink(rows2, size, top=3):
    """2-bit rows (0..top) fitted into a size x size square of 0..1 gray (white
    around), each pixel the mean of the block of source pixels it covers."""
    h, w = len(rows2), len(rows2[0])
    scale = max(w, h) / size
    out_w, out_h = max(1, round(w / scale)), max(1, round(h / scale))
    left, top_row = (size - out_w) // 2, (size - out_h) // 2
    out = [[1.0] * size for _ in range(size)]
    for y in range(out_h):
        y0 = int(y * scale)
        y1 = min(h, max(y0 + 1, int((y + 1) * scale)))
        for x in range(out_w):
            x0 = int(x * scale)
            x1 = min(w, max(x0 + 1, int((x + 1) * scale)))
            total = sum(rows2[yy][xx] for yy in range(y0, y1) for xx in range(x0, x1))
            out[top_row + y][left + x] = total / (float(top) * (y1 - y0) * (x1 - x0))
    return out


def items(build, device, width, out):
    """Item icons and the scenes' small art, for what inkdex has drawn."""
    wrote = 0
    sets = [(ICONS, 48, "icon"), (ICONS_SMALL, 32, "icon32"), (SCENES, SPRITE_SMALL, "nho1b")]
    if width >= 684:
        sets.append((SCENES, SPRITE_LARGE_SCENE, "lon1b"))
    for names, size, kind in sets:
        for name in names:
            path = os.path.join(build, name, f"{device}-2bit.ixi")
            if not os.path.isfile(path):
                continue
            write_bmp1(os.path.join(out, "vanquyen", f"{name}-{kind}-{width}.bmp"), atkinson(shrink(masked(path, 3), size)))
            wrote += 1
    total = sum(len(names) for names, _, _ in sets)
    print(f"wrote {wrote} of {total} item icons and scenes for {width} (the rest not drawn yet)")


# The small sprites' size (SPRITE_SMALL in the firmware).
SPRITE_SMALL = 128


def to2(pixels, bpp):
    """Rows of 0..3 from rows of a 2- or 4-bit .ixi."""
    if bpp == 2:
        return pixels
    if bpp == 4:
        return [[v >> 2 for v in row] for row in pixels]
    sys.exit(f"expected 2- or 4-bit art, got {bpp}-bit")


def background(build, name, device, orientation, depth, width, height):
    """A background as rows of the depth's levels (2-bit 0..3, 4-bit 0..15), checked against the screen's size."""
    path = os.path.join(build, name, f"{device}-{orientation}-{depth}.ixi")
    bg_w, bg_h, bpp, bg, _ = read_ixi(path)
    if bg_w != width or bg_h != height:
        sys.exit(f"{path}: expected {width}x{height}, got {bg_w}x{bg_h}")
    return bg if depth == "4bit" and bpp == 4 else to2(bg, bpp)


def cultivator(build, device, depth, look=""):
    """The meditating cultivator drawn for this background set: (w, h, 2-bit rows, mask)."""
    sp_w, sp_h, sp_bpp, sprite, mask = read_ixi(os.path.join(build, f"tusi-thien{look}", f"{device}-{depth}.ixi"))
    if mask is None:
        sys.exit(f"tusi-thien{look} {device}: expected a sprite with a mask")
    return sp_w, sp_h, sprite if depth == "4bit" and sp_bpp == 4 else to2(sprite, sp_bpp), mask


def dong_phu(build, device, depth, width, height, look=""):
    bg = background(build, "dong-phu", device, "portrait", depth, width, height)
    sp_w, sp_h, sprite, mask = cultivator(build, device, depth, look)
    art_h = int(height * ART_SHARE)
    skip = BG_TOP * height // 800
    rows = [list(bg[skip + y]) for y in range(art_h)]
    # The cultivator sits on the platform, its base a little above the art's bottom.
    left = (width - sp_w) // 2
    top = art_h - sp_h - 12
    for y in range(sp_h):
        for x in range(sp_w):
            if mask[y][x] and 0 <= top + y < art_h:
                rows[top + y][left + x] = sprite[y][x]
    return rows


def storm(build, device, depth, width, height, orientation="portrait", look=""):
    return background(build, f"thien-kiep{look}", device, orientation, depth, width, height)


def land_window(bg, width, height, bottom):
    """The landscape art's window: LAND_ART_SHARE of the width in the middle,
    the rows over the chrome ending at `bottom`."""
    art_w = int(width * LAND_ART_SHARE)
    art_h = height - LAND_CHROME_ROWS * height // 480
    top = max(0, min(bottom, height) - art_h)
    left = (width - art_w) // 2
    return [list(bg[top + y][left:left + art_w]) for y in range(art_h)]


def dong_phu_land(build, device, depth, width, height, look=""):
    """Landscape Động phủ: width x height are the landscape screen's."""
    bg = background(build, "dong-phu", device, "landscape", depth, width, height)
    sp_w, sp_h, sprite, mask = cultivator(build, device, depth, look)
    rows = [list(r) for r in bg]
    seat = int(height * LAND_SEAT)
    left = (width - sp_w) // 2
    top = seat - sp_h
    for y in range(sp_h):
        for x in range(sp_w):
            if mask[y][x] and 0 <= top + y < height:
                rows[top + y][left + x] = sprite[y][x]
    return land_window(rows, width, height, seat + int(height * LAND_BELOW_SEAT))


def thien_kiep(bg, height):
    art_h = int(height * ART_SHARE)
    top = int(height * STORM_TOP)
    return [list(bg[top + y]) for y in range(art_h)]


def dot_pha(bg, width, height, share=BAND_SHARE, white=3):
    band = int(height * share)
    rows = [list(row) for row in bg[:height - band]]
    rows[-2:] = [[0] * width, [0] * width]  # a line over the band
    rows += [[white] * width for _ in range(band)]
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--build", required=True, help="inkdex assets/game/build folder")
    parser.add_argument("--out", required=True, help="output folder; vanquyen/ is created inside")
    args = parser.parse_args()
    for device, width, height, depth, sprites in DEVICES:
        write_bg = write_bmp4 if depth == "4bit" else write_bmp2
        white = 15 if depth == "4bit" else 3

        def write(name, rows):
            path = os.path.join(args.out, "vanquyen", f"{name}-{width}.bmp")
            write_bg(path, rows)
            print(f"wrote {path}")

        def drawn(folder):
            return os.path.isdir(os.path.join(args.build, folder))

        # The male art, then the female look's (PLAN 199: "-nu" names) for the parts inkdex has drawn; the firmware
        # falls back to the male file for any part missing.
        for look in ("", "-nu"):
            if not look or drawn(f"tusi-thien{look}"):
                write(f"dong-phu{look}", dong_phu(args.build, device, depth, width, height, look))
                # Landscape: the screen is height x width.
                write(f"dong-phu{look}-ngang", dong_phu_land(args.build, device, depth, height, width, look))
            if not look or drawn(f"thien-kiep{look}"):
                bg = storm(args.build, device, depth, width, height, look=look)
                write(f"thien-kiep{look}", thien_kiep(bg, height))
                write(f"dot-pha{look}", dot_pha(bg, width, height, white=white))
                bg = storm(args.build, device, depth, height, width, "landscape", look)
                write(f"thien-kiep{look}-ngang", land_window(bg, height, width, width))
                # The cultivator stands low in the landscape storm: the sky's top goes, so the band leaves its feet.
                write(f"dot-pha{look}-ngang", dot_pha(bg[int(width * BAND_SHARE):], height, width, white=white))
            if not look or drawn(f"ngu{look}"):
                sleep = background(args.build, f"ngu{look}", device, "portrait", depth, width, height)
                write(f"ngu{look}", dot_pha(sleep, width, height, SLEEP_BAND_SHARE, white))
        beasts(args.build, sprites, width, args.out, depth == "4bit")
        items(args.build, sprites, width, args.out)


if __name__ == "__main__":
    main()
