#!/usr/bin/env python3
"""scripts/build_wiktionary_dictionary.py and scripts/generate_content_manifest.py on a few made-up entries."""
import contextlib
import hashlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "scripts"))
import build_wiktionary_dictionary as builder  # noqa: E402
import generate_content_manifest as manifest  # noqa: E402

LINES = [json.dumps(item, ensure_ascii=False) for item in (
    {"word": "cat", "pos_title": "Danh từ", "senses": [
        {"glosses": ["Con mèo."], "examples": [{"text": "a black cat", "translation": "một con mèo đen"}]}]},
    {"word": "cats", "pos_title": "Danh từ", "senses": [
        {"glosses": ["Số nhiều của cat"], "form_of": [{"word": "cat"}]}]},
    {"word": "Bee", "senses": [{"glosses": ["Con ong."]}]},
    {"word": "empty", "senses": [{}]},
)]
PACK = {"id": "Anh-Viet", "folder": "en-vi", "name": "Anh - Việt", "license": "CC BY-SA 4.0", "source": "w"}


class ContentManifestTest(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.root = Path(self.folder.name)
        self.output = self.root / "out"
        self.output.mkdir()
        with contextlib.redirect_stdout(io.StringIO()):
            self.words = builder.build(LINES, self.root / "en-vi", "Anh - Việt", "2026-12-19")

    def tearDown(self):
        self.folder.cleanup()

    def look_up(self, word):
        index = (self.root / "en-vi/dict.idx").read_bytes()
        at = index.index(word.encode() + b"\0") + len(word.encode()) + 1
        start, size = (int.from_bytes(index[at + i:at + i + 4], "big") for i in (0, 4))
        return (self.root / "en-vi/dict.dict").read_bytes()[start:start + size].decode()

    def test_dictionary(self):
        self.assertEqual(self.words, 3)
        self.assertEqual(self.look_up("cat"), "[Danh từ]\n1. Con mèo.\n   a black cat - một con mèo đen")
        self.assertIn("Con mèo.", self.look_up("cats"))  # an inflected form carries its base word's meaning
        index = (self.root / "en-vi/dict.idx").read_bytes()
        self.assertLess(index.index(b"Bee\0"), index.index(b"cat\0"))  # StarDict's order ignores case
        self.assertIn("CC BY-SA 4.0", (self.root / "en-vi/LICENSE.txt").read_text(encoding="utf-8"))

    def test_manifest(self):
        path = manifest.generate("dictionaries", [PACK], self.root, self.output)
        listed = json.loads(path.read_text(encoding="utf-8"))
        self.assertEqual(listed["version"], 1)
        names = {f["name"] for f in listed["packs"][0]["files"]}
        self.assertEqual(names, {"dict.ifo", "dict.idx", "dict.dict", "dict.idx.oft", "dict.idx.oft.cspt",
                                 "LICENSE.txt"})
        for item in listed["packs"][0]["files"]:
            data = (self.output / item["asset"]).read_bytes()
            self.assertEqual((item["bytes"], item["sha256"]), (len(data), hashlib.sha256(data).hexdigest()))

    def test_refuses(self):
        with self.assertRaises(SystemExit):
            manifest.generate("dictionaries", [PACK | {"id": "../x"}], self.root, self.output)
        with self.assertRaises(SystemExit):
            manifest.generate("dictionaries", [PACK | {"license": ""}], self.root, self.output)
        (self.root / "en-vi/LICENSE.txt").unlink()
        with self.assertRaises(SystemExit):
            manifest.generate("dictionaries", [PACK], self.root, self.output)

    def test_packs_file(self):
        packs = json.loads((ROOT / "assets/content/packs.json").read_text(encoding="utf-8"))
        for pack in packs["dictionaries"] + packs["voices"]:
            self.assertRegex(pack["id"], manifest.SAFE_NAME)
            self.assertTrue(pack["name"] and pack["license"] and pack["source"])


if __name__ == "__main__":
    unittest.main()
