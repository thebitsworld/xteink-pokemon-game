"""The font converters read GPOS kerning as a text shaper does: the first matching subtable of a lookup, all lookups."""

import importlib.util
from io import BytesIO
from pathlib import Path
import sys
from types import SimpleNamespace as Table
import unittest

SCRIPTS = Path(__file__).resolve().parents[2] / "lib/EpdFont/scripts"
sys.path.insert(0, str(SCRIPTS))
from gpos_kerning import add_gpos_kerning

GLYPHS = {name: [ord(name)] for name in "AVWY"}


def record(adjust, **fields):
    return Table(Value1=Table(XAdvance=adjust), **fields)


def pairs_subtable(pairs):
    """Format 1: {left: {right: adjustment}}."""
    return Table(Format=1, Coverage=Table(glyphs=list(pairs)),
                 PairSet=[Table(PairValueRecord=[record(adjust, SecondGlyph=right) for right, adjust in rights.items()])
                          for rights in pairs.values()])


def class_subtable(lefts, right_classes, adjusts):
    """Format 2 with every left glyph in class 0; `adjusts` by right class, class 0 first."""
    return Table(Format=2, Coverage=Table(glyphs=lefts), ClassDef1=Table(classDefs={}),
                 ClassDef2=Table(classDefs=right_classes),
                 Class1Record=[Table(Class2Record=[record(adjust) for adjust in adjusts])])


def extension(subtable):
    return Table(Format=1, ExtensionLookupType=2, ExtSubTable=subtable)


def kerning(*lookups, tag="kern"):
    table = Table(
        FeatureList=Table(FeatureRecord=[Table(FeatureTag=tag, Feature=Table(LookupListIndex=list(range(len(lookups)))))]),
        LookupList=Table(Lookup=[Table(LookupType=kind, SubTable=subtables) for kind, subtables in lookups]))
    result = {}
    add_gpos_kerning(table, GLYPHS, result)
    return {left + right: adjust for (left, right), adjust in result.items()}


class GposKerningTest(unittest.TestCase):
    EXCEPTIONS = pairs_subtable({"A": {"V": -40, "W": 0}})
    CLASSES = class_subtable(["A"], {"V": 1, "W": 1, "Y": 1}, [0, -20])

    def test_exception_wins_over_its_class_and_zero_counts(self):
        self.assertEqual(kerning((2, [self.EXCEPTIONS, self.CLASSES])), {"AV": -40, "AY": -20})

    def test_extension_wrapped_subtables(self):
        self.assertEqual(kerning((9, [extension(self.EXCEPTIONS), extension(self.CLASSES)])), {"AV": -40, "AY": -20})

    def test_covered_left_glyph_never_reaches_a_later_subtable(self):
        # A-A is class 0 in CLASSES: an adjustment of zero, but a match.
        later = class_subtable(["A", "V"], {"A": 1}, [0, -60])
        self.assertEqual(kerning((2, [self.CLASSES, later, pairs_subtable({"A": {"A": -7}})])),
                         {"AV": -20, "AW": -20, "AY": -20, "VA": -60})

    def test_separate_lookups_add(self):
        second = (2, [pairs_subtable({"A": {"V": -4, "W": -3}})])
        self.assertEqual(kerning((2, [self.EXCEPTIONS, self.CLASSES]), second), {"AV": -44, "AW": -3, "AY": -20})

    def test_other_features_and_lookup_types_are_left_out(self):
        self.assertEqual(kerning((2, [self.CLASSES]), tag="cpsp"), {})
        self.assertEqual(kerning((8, [Table(Format=1)])), {})

    @unittest.skipUnless(importlib.util.find_spec("fontTools"), "fontTools is not installed")
    def test_compiled_font(self):
        from fontTools.feaLib.builder import addOpenTypeFeaturesFromString
        from fontTools.fontBuilder import FontBuilder
        from fontconvert_sdcard import extract_kerning_fonttools

        builder = FontBuilder(1024)
        cmap = {ord(name): name for name in GLYPHS}
        builder.setupGlyphOrder([".notdef", *cmap.values()])
        builder.setupCharacterMap(cmap)
        addOpenTypeFeaturesFromString(builder.font, """
            feature kern {
                lookup First { pos A V -40; pos A W 0; pos [A] [V W Y] -20; subtable; pos [A] [A] -60; } First;
                lookup Second { pos A V -4; } Second;
            } kern;
        """)
        data = BytesIO()
        builder.save(data)
        data.seek(0)
        # At 64 ppem one design unit is one 4.4 fixed-point unit.
        pairs = extract_kerning_fonttools(data, cmap, 64)
        self.assertEqual({chr(a) + chr(b): v for (a, b), v in pairs.items()}, {"AV": -44, "AY": -20})


if __name__ == "__main__":
    unittest.main()
