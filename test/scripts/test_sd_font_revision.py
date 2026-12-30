"""--revision of fontconvert_sdcard.py: same tables, but another header (font id) and file size (Manage Fonts)."""

from pathlib import Path
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "lib/EpdFont/scripts"))
import fontconvert_sdcard as converter

HEADER = 32


def raster(fontfile, size, intervals, style_id=0, **options):
    glyph = converter.GlyphProps(4, 1, 80, 0, 1, 1, 0, 65)
    return converter.StyleRasterData(style_id, [(65, 65)], [(glyph, b"\xff")], 1, 20, 15, -5,
                                     [(65, 1)], [(65, 1)], [-16], 1, 1, [])


class SdFontRevisionTest(unittest.TestCase):
    def build(self, **options):
        with tempfile.TemporaryDirectory() as folder, mock.patch.object(converter, "rasterize_font_style", raster):
            path = Path(folder) / "Test_14.cpfont"
            size = converter.generate_cpfont_multistyle({0: "Test.ttf"}, 14, [(65, 65)], str(path), **options)
            data = path.read_bytes()
        self.assertEqual(size, len(data))
        return data

    def test_revision_changes_header_and_size_only(self):
        plain, revised = self.build(), self.build(revision=2)
        self.assertEqual(plain[13:HEADER], bytes(19))
        self.assertEqual(revised[:13], plain[:13])
        self.assertNotEqual(revised[13:HEADER], plain[13:HEADER])
        self.assertEqual(revised[HEADER:], plain[HEADER:] + bytes(2))


if __name__ == "__main__":
    unittest.main()
