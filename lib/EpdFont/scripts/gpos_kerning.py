"""Pair kerning out of a parsed GPOS table (fontTools objects), shared by fontconvert.py and fontconvert_sdcard.py.

OpenType applies one subtable per lookup: the first that matches the pair ends the lookup, with an adjustment of zero
too. Font tools rely on it: a Format 1 subtable lists exceptions and a Format 2 subtable after it holds the classes.
The adjustments of separate lookups add up.
"""

import sys

PAIR_ADJUSTMENT = 2
EXTENSION = 9


def _x_advance(record):
    value = getattr(record, 'Value1', None)
    return (getattr(value, 'XAdvance', 0) or 0) if value else 0


def _read_pairpos(subtable, glyphs, pairs, settled):
    """Add one PairPos subtable to a lookup's `pairs`, where the earlier subtables are already.

    `settled` holds the left glyphs an earlier Format 2 subtable covers: those match every right glyph (class 0 is
    "all the others"), so no later subtable is reached for them.
    """
    if subtable.Format == 1:
        for i, left in enumerate(subtable.Coverage.glyphs):
            if left not in glyphs or left in settled:
                continue
            for record in subtable.PairSet[i].PairValueRecord:
                if record.SecondGlyph in glyphs:
                    pairs.setdefault((left, record.SecondGlyph), _x_advance(record))
    elif subtable.Format == 2:
        # By class, not by glyph: O(glyphs^2) is too much for a CJK font. Zero adjustments need no entry, `settled`
        # stands for them.
        class_def1 = subtable.ClassDef1.classDefs if subtable.ClassDef1 else {}
        class_def2 = subtable.ClassDef2.classDefs if subtable.ClassDef2 else {}
        left_by_class = {}
        for left in subtable.Coverage.glyphs:
            if left in glyphs and left not in settled:
                left_by_class.setdefault(class_def1.get(left, 0), []).append(left)
        right_by_class = {}
        for right in glyphs:
            right_by_class.setdefault(class_def2.get(right, 0), []).append(right)
        for class1, lefts in left_by_class.items():
            if class1 >= len(subtable.Class1Record):
                continue
            settled.update(lefts)
            for class2, record in enumerate(subtable.Class1Record[class1].Class2Record):
                adjust = _x_advance(record)
                if adjust == 0:
                    continue
                for left in lefts:
                    for right in right_by_class.get(class2, ()):
                        pairs.setdefault((left, right), adjust)


def add_gpos_kerning(gpos, glyphs, raw_kern):
    """Add the 'kern' feature's adjustments between `glyphs` (a set or dict of glyph names) to `raw_kern`,
    (left glyph, right glyph) -> font design units."""
    if not gpos.FeatureList or not gpos.LookupList:
        return
    lookup_indices = set()
    for feature in gpos.FeatureList.FeatureRecord:
        if feature.FeatureTag == 'kern':
            lookup_indices.update(feature.Feature.LookupListIndex)
    for index in sorted(lookup_indices):
        lookup = gpos.LookupList.Lookup[index]
        pairs = {}
        settled = set()
        for subtable in lookup.SubTable:
            # An Extension wrapper carries the real type; `lookup.LookupType` stays 9.
            kind = getattr(subtable, 'ExtensionLookupType', lookup.LookupType)
            if lookup.LookupType == EXTENSION and hasattr(subtable, 'ExtSubTable'):
                subtable = subtable.ExtSubTable
            if not hasattr(subtable, 'Format'):
                continue
            if kind != PAIR_ADJUSTMENT:
                # Cursive, mark and contextual lookups reachable through 'kern' have another shape.
                print(f"  Debug: skipping unsupported GPOS kern lookupType={kind} (outer={lookup.LookupType}, "
                      f"Format={subtable.Format})", file=sys.stderr)
                continue
            _read_pairpos(subtable, glyphs, pairs, settled)
        for pair, adjust in pairs.items():
            if adjust != 0:
                raw_kern[pair] = raw_kern.get(pair, 0) + adjust
