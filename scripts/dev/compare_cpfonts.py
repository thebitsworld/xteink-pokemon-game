#!/usr/bin/env python3
"""Compare two sets of SD-card fonts (.cpfont v4) file by file: a rebuild against the published release (PLAN 250).

  compare_cpfonts.py <old dir> <new dir> [--only Family,Family] [--pairs 8] [--json out.json]

Both directories are searched for <Family>_<size>.cpfont. Reported per family: file sizes, glyph set, Vietnamese
letters, metrics, glyphs and ligatures that differ, and the kerning pairs that changed (in pixels at that size).
Two traps for a republished font are checked file by file:
  same size   Manage Fonts compares sizes only (FontDownloadActivity::installedFilesMatch): no update is offered.
  same id     the font id hashes the header and the style table only (SdCardFont::load): cached chapters are kept.
Needs numpy.
"""

import argparse
import json
import struct
import sys
import unicodedata
from pathlib import Path

import numpy as np

STYLES = {0: "regular", 1: "bold", 2: "italic", 3: "bolditalic"}
VIETNAMESE = sorted({ord(c) for base in "aăâeêioôơuưy" for tone in ("", "\u0300", "\u0301", "\u0303", "\u0309", "\u0323")
                     for c in (unicodedata.normalize("NFC", base + tone), unicodedata.normalize("NFC", base + tone).upper())}
                    | {ord("đ"), ord("Đ")})
GLYPH = np.dtype([("w", "u1"), ("h", "u1"), ("adv", "<u2"), ("left", "<i2"), ("top", "<i2"), ("len", "<u2"),
                  ("pad", "<u2"), ("off", "<u4")])
CLASS = np.dtype([("cp", "<u2"), ("cls", "u1")])


class Style:
    def __init__(self, data, toc):
        (self.id, intervals, glyphs, self.advance_y, self.ascender, self.descender, kern_l, kern_r, self.classes_l,
         self.classes_r, ligatures, at) = struct.unpack("<B3xIIBhhHHBBBI4x", toc)
        spans = np.frombuffer(data, "<u4", intervals * 3, at).reshape(-1, 3)
        at += intervals * 12
        self.glyphs = np.frombuffer(data, GLYPH, glyphs, at)
        at += glyphs * 16
        self.left = np.frombuffer(data, CLASS, kern_l, at)
        at += kern_l * 3
        self.right = np.frombuffer(data, CLASS, kern_r, at)
        at += kern_r * 3
        self.matrix = np.frombuffer(data, "i1", self.classes_l * self.classes_r, at).reshape(self.classes_l, self.classes_r)
        at += self.matrix.size
        self.ligatures = data[at:at + ligatures * 8]
        self.bitmaps = data[at + ligatures * 8:]
        self.index = {cp: int(first) + cp - int(start) for start, end, first in spans
                      for cp in range(int(start), int(end) + 1)}

    def glyph(self, cp):
        g = self.glyphs[self.index[cp]]
        return (int(g["w"]), int(g["h"]), int(g["adv"]), int(g["left"]), int(g["top"]),
                self.bitmaps[int(g["off"]):int(g["off"]) + int(g["len"])])

    def kerning(self, lefts, rights):
        """Adjustments (1/16 px) of every left x right code point."""
        table = np.zeros((self.classes_l + 1, self.classes_r + 1), "i2")
        table[1:, 1:] = self.matrix
        row = {int(e["cp"]): int(e["cls"]) for e in self.left}
        column = {int(e["cp"]): int(e["cls"]) for e in self.right}
        return table[np.ix_([row.get(cp, 0) for cp in lefts], [column.get(cp, 0) for cp in rights])]


class Font:
    def __init__(self, path):
        self.data = Path(path).read_bytes()
        magic, version, _, count = struct.unpack_from("<8sHHB", self.data)
        if magic != b"CPFONT\0\0" or version != 4:
            raise ValueError(f"{path}: not a v4 .cpfont")
        self.table = self.data[:32 + count * 32]
        self.styles = {}
        for i in range(count):
            style = Style(self.data, self.data[32 + i * 32:64 + i * 32])
            self.styles[style.id] = style


def compare(old, new):
    """Differences of two fonts of the same family and size."""
    out = {"old_size": len(old.data), "new_size": len(new.data), "same_file": old.data == new.data,
           "same_table": old.table == new.table, "styles": {}}
    for sid in sorted(set(old.styles) | set(new.styles)):
        a, b = old.styles.get(sid), new.styles.get(sid)
        if not a or not b:
            out["styles"][sid] = {"missing": "old" if not a else "new"}
            continue
        shared = [cp for cp in a.index if cp in b.index]
        lefts = sorted({int(c) for s in (a, b) for c in s.left["cp"]})
        rights = sorted({int(c) for s in (a, b) for c in s.right["cp"]})
        before, after = a.kerning(lefts, rights), b.kerning(lefts, rights)
        delta = after - before
        order = np.argsort(-np.abs(delta), axis=None, kind="stable")
        changed = int(np.count_nonzero(delta))
        worst = []
        for flat in order[:changed]:
            i, j = divmod(int(flat), len(rights))
            worst.append((lefts[i], rights[j], int(before[i, j]), int(after[i, j])))
        out["styles"][sid] = {
            "removed": [cp for cp in a.index if cp not in b.index],
            "added": [cp for cp in b.index if cp not in a.index],
            "glyphs": [cp for cp in shared if a.glyph(cp) != b.glyph(cp)],
            "metrics": [(a.advance_y, a.ascender, a.descender), (b.advance_y, b.ascender, b.descender)],
            "ligatures": a.ligatures != b.ligatures,
            "no_vietnamese": [cp for cp in VIETNAMESE if cp not in b.index or not b.glyph(cp)[0]],
            "pairs": [int(np.count_nonzero(before)), int(np.count_nonzero(after))],
            "classes": [(a.classes_l, a.classes_r), (b.classes_l, b.classes_r)],
            "changed": changed, "wider": int(np.count_nonzero(delta > 0)), "worst": worst,
        }
    return out


def letters(pair):
    return all(unicodedata.category(chr(cp))[0] == "L" and (cp < 0x250 or 0x1E00 <= cp < 0x1F00) for cp in pair[:2])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("old", type=Path)
    parser.add_argument("new", type=Path)
    parser.add_argument("--only", default="")
    parser.add_argument("--pairs", type=int, default=8)
    parser.add_argument("--json", type=Path)
    args = parser.parse_args()

    old = {p.name: p for p in args.old.rglob("*.cpfont")}
    new = {p.name: p for p in args.new.rglob("*.cpfont")}
    families = {}
    for name in sorted(new):
        family, size = name[:-len(".cpfont")].rsplit("_", 1)
        if not args.only or family in args.only.split(","):
            families.setdefault(family, []).append(int(size))
    result = {}
    for family, sizes in families.items():
        result[family] = files = {}
        print(f"== {family}")
        for size in sorted(sizes):
            name = f"{family}_{size}.cpfont"
            if name not in old:
                print(f"  {size}: only in the new set")
                continue
            files[size] = c = compare(Font(old[name]), Font(new[name]))
            traps = [] if c["same_file"] else [t for t, hit in (("SAME SIZE", c["old_size"] == c["new_size"]),
                                                                ("SAME ID", c["same_table"])) if hit]
            print(f"  {size}: {c['old_size']} -> {c['new_size']} bytes{' identical' if c['same_file'] else ''} "
                  f"{' '.join(traps)}")
            for sid, s in c["styles"].items():
                if "missing" in s:
                    print(f"    {STYLES[sid]}: missing in the {s['missing']} set")
                    continue
                notes = [f"{len(s[k])} glyphs {label}" for k, label in
                         (("removed", "removed"), ("added", "added"), ("glyphs", "drawn differently")) if s[k]]
                if s["metrics"][0] != s["metrics"][1]:
                    notes.append(f"metrics {s['metrics'][0]} -> {s['metrics'][1]}")
                if s["ligatures"]:
                    notes.append("ligatures differ")
                if s["no_vietnamese"]:
                    notes.append(f"{len(s['no_vietnamese'])} Vietnamese letters missing")
                if s["pairs"][0] and not s["pairs"][1]:
                    notes.append("KERNING LOST")
                worst = ", ".join(f"{chr(l)}{chr(r)} {b / 16:+.2f}>{a / 16:+.2f}" for l, r, b, a in
                                  [p for p in s["worst"] if letters(p)][:args.pairs])
                print(f"    {STYLES[sid]}: pairs {s['pairs'][0]} -> {s['pairs'][1]}, {s['changed']} changed "
                      f"({s['wider']} wider), classes {s['classes'][0]} -> {s['classes'][1]}"
                      f"{'; ' + '; '.join(notes) if notes else ''}{'; ' + worst if worst else ''}")
    if args.json:
        args.json.write_text(json.dumps(result))


if __name__ == "__main__":
    sys.exit(main())
