#!/usr/bin/env python3
"""Build the script fonts the language packs carry (PLAN 200).

The built-in faces hold Latin and Vietnamese only. A UI language written in another script (Cyrillic, Hebrew,
Arabic) brings its letters in a .cplf file: the built-in Noto Sans sizes rendered by fontconvert.py exactly like the
built-in faces (same sizes, styles, bit depth, anti-aliasing), uncompressed, so the reader can map the file from its
asset cache and draw from it as from a built-in face (src/LanguageFontStore.cpp).

Two sets per script:
  <script>-2bit.cplf  X3 / X4 / X4 Pro / X4 Classic: notosans 8 R, 10-16 R/B, 2-bit, --darken-aa
  <script>-1bit.cplf  Metalio Plus: notoui 10-16 R/B, 18 B, 1-bit

File layout (little endian; LanguageFontFormat.h reads the same):
  header 48 B: "CPLFONT1", u32 file size, u32 CRC-32 of the file with this field zero, u16 version 1,
               u16 face count, u8 bits, 3 pad, char[16] script, u32 0, u32 0
  faces 32 B each: u8 point size, u8 bold, u8 advanceY, u8 0, i16 ascender, i16 descender, u32 interval count,
               u32 glyph count, u32 intervals offset, u32 glyphs offset, u32 bitmap offset, u32 bitmap size
  then, 4-byte aligned: EpdUnicodeInterval[] (3 x u32), EpdGlyph[] (16 B: u8 w, u8 h, u16 advanceX, i16 left,
  i16 top, u16 dataLength, u16 0, u32 dataOffset), bitmap bytes.

Usage: python scripts/build_language_fonts.py [--output-dir DIR] [--only cyrillic,...]
Needs freetype-py (lib/EpdFont/scripts/requirements.txt); output is deterministic for one FreeType version.
"""
from __future__ import annotations

import argparse
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPTS = ROOT / "lib/EpdFont/scripts"
SOURCE = ROOT / "lib/EpdFont/builtinFonts/source"
DEFAULT_OUTPUT = ROOT / "assets/language-fonts"

MAGIC = b"CPLFONT1"
VERSION = 1
HEADER_SIZE = 48
FACE_SIZE = 32

# UI language code -> script font. Keep in step with kLanguageScripts in src/LanguageFontStore.cpp.
LANGUAGE_SCRIPTS = {
    "RU": "cyrillic", "UK": "cyrillic", "BE": "cyrillic", "BG": "cyrillic", "KK": "cyrillic",
    "HE": "hebrew",
    "AR": "arabic", "FA": "arabic",
}

# The Arabic glyphs UI text needs: what MiniBidi's do_shape() outputs (presentation forms), the few letters shaping
# leaves at their base code point, punctuation, both digit sets and the Persian marks (the set the built-in faces
# carried before PLAN 200).
ARABIC_INTERVALS = [
    (0x060C, 0x060C), (0x061B, 0x061B), (0x061F, 0x061F), (0x0621, 0x0621), (0x0640, 0x0640), (0x064B, 0x064B),
    (0x0650, 0x0650), (0x0654, 0x0654), (0x0660, 0x066A), (0x06BA, 0x06BA), (0x06D4, 0x06D4), (0x06F0, 0x06F9),
    (0xFB56, 0xFB59), (0xFB66, 0xFB69), (0xFB7A, 0xFB7D), (0xFB88, 0xFB95), (0xFB9E, 0xFB9F), (0xFBA6, 0xFBB1),
    (0xFBFC, 0xFBFF), (0xFE80, 0xFEFC),
]

SCRIPT_FONTS = {
    # script: (font file stem per style, code point intervals)
    "cyrillic": ("NotoSans/NotoSans-{style}.ttf", [(0x0400, 0x04FF)]),
    "hebrew": ("NotoSansHebrew/NotoSansHebrew-{style}.ttf", [(0x0591, 0x05F4)]),
    "arabic": ("NotoSansArabic/NotoSansArabic-{style}.ttf", ARABIC_INTERVALS),
}

# (point size, bold) per set, with fontconvert's render arguments: the same as the built-in faces they extend
# (convert-builtin-fonts.sh), uncompressed.
SETS = {
    "2bit": ([(8, 0), (10, 0), (10, 1), (12, 0), (12, 1), (14, 0), (14, 1), (16, 0), (16, 1)],
             ["--2bit", "--pnum", "--darken-aa"]),
    "1bit": ([(10, 0), (10, 1), (12, 0), (12, 1), (14, 0), (14, 1), (16, 0), (16, 1), (18, 1)], ["--pnum"]),
}


def run_fontconvert(name: str, size: int, font: Path, intervals, render_args) -> str:
    args = [sys.executable, str(SCRIPTS / "fontconvert.py"), name, str(size), str(font), "--no-default-intervals"]
    for first, last in intervals:
        args += ["--additional-intervals", f"0x{first:04X},0x{last:04X}"]
    args += render_args
    return subprocess.run(args, check=True, capture_output=True, text=True, encoding="utf-8").stdout


def parse_array(header: str, name: str) -> str:
    match = re.search(r"\b" + re.escape(name) + r"\[[^\]]*\]\s*=\s*\{(.*?)\n\};", header, re.S)
    if not match:
        raise ValueError(f"{name} not found")
    return match.group(1)


def parse_face(header: str, name: str):
    bitmap = bytes(int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", parse_array(header, name + "Bitmaps")))
    glyphs = [tuple(int(v, 0) for v in g.split(","))
              for g in re.findall(r"\{\s*([-0-9, ]+?)\s*\}", parse_array(header, name + "Glyphs"))]
    intervals = [tuple(int(v, 0) for v in i.split(","))
                 for i in re.findall(r"\{\s*(0x[0-9A-Fa-f]+,\s*0x[0-9A-Fa-f]+,\s*0x[0-9A-Fa-f]+)\s*\}",
                                     parse_array(header, name + "Intervals"))]
    data = re.search(r"EpdFontData\s+" + re.escape(name) + r"\s*=\s*\{(.*?)\};", header, re.S).group(1)
    fields = [f.strip() for f in data.split(",") if f.strip()]
    advance_y, ascender, descender = int(fields[4]), int(fields[5]), int(fields[6])
    for g in glyphs:
        if len(g) != 7:
            raise ValueError(f"{name}: unexpected glyph record {g}")
    return {"bitmap": bitmap, "glyphs": glyphs, "intervals": intervals,
            "advanceY": advance_y, "ascender": ascender, "descender": descender}


def align4(data: bytearray) -> None:
    data.extend(b"\0" * (-len(data) % 4))


def build(script: str, set_name: str) -> bytes:
    stem, intervals = SCRIPT_FONTS[script]
    faces, render_args = SETS[set_name]
    rendered = []
    for size, bold in faces:
        style = "Bold" if bold else "Regular"
        name = f"lf_{script}_{size}_{style.lower()}"
        header = run_fontconvert(name, size, SOURCE / stem.format(style=style), intervals, render_args)
        rendered.append((size, bold, parse_face(header, name)))

    body = bytearray()
    entries = []
    base = HEADER_SIZE + FACE_SIZE * len(rendered)
    for size, bold, face in rendered:
        align4(body)
        intervals_offset = base + len(body)
        for first, last, offset in face["intervals"]:
            body += struct.pack("<III", first, last, offset)
        glyphs_offset = base + len(body)
        for w, h, adv, left, top, length, offset in face["glyphs"]:
            body += struct.pack("<BBHhhHxxI", w, h, adv, left, top, length, offset)
        bitmap_offset = base + len(body)
        body += face["bitmap"]
        entries.append(struct.pack("<BBBxhhIIIIII", size, bold, face["advanceY"], face["ascender"],
                                   face["descender"], len(face["intervals"]), len(face["glyphs"]), intervals_offset,
                                   glyphs_offset, bitmap_offset, len(face["bitmap"])))
    align4(body)
    total = base + len(body)
    bits = 2 if set_name == "2bit" else 1
    header = struct.pack("<8sIIHHB3x16sII", MAGIC, total, 0, VERSION, len(rendered), bits,
                         script.encode("ascii"), 0, 0)
    data = bytearray(header + b"".join(entries) + body)
    struct.pack_into("<I", data, 12, zlib.crc32(data) & 0xFFFFFFFF)
    return bytes(data)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--output-dir", type=Path, default=DEFAULT_OUTPUT)
    parser.add_argument("--only", help="comma-separated scripts (default: all)")
    args = parser.parse_args()
    scripts = args.only.split(",") if args.only else list(SCRIPT_FONTS)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    for script in scripts:
        for set_name in SETS:
            data = build(script, set_name)
            path = args.output_dir / f"{script}-{set_name}.cplf"
            path.write_bytes(data)
            print(f"{path.name}: {len(data)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
