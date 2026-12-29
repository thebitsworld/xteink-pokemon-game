#!/usr/bin/env python3
"""scripts/patch_pngdec.py: PNGdec's CRC from ROM on the readers, zlib's own on a host build."""
import importlib.util
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[2] / 'scripts' / 'patch_pngdec.py'
SPEC = importlib.util.spec_from_file_location('patch_pngdec', SCRIPT)
PATCH = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PATCH)

SOURCE = '''#include "zutil.h"      /* for STDC and FAR definitions */
unsigned long crc32_z(unsigned long crc, const unsigned char *buf, unsigned long len)
{
    if (buf == Z_NULL) return 0UL;

    return ~0UL;
}
'''
# The ROM routine as esp_rom_crc.h describes it, and a call in two parts as a decoder may make.
MAIN = '''#include <stdint.h>
#include <stdio.h>
unsigned long crc32_z(unsigned long, const unsigned char *, unsigned long);
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *buf, uint32_t len) {
  crc = ~crc;
  while (len--) {
    crc ^= *buf++;
    for (int i = 0; i < 8; ++i) crc = crc & 1 ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
  }
  return ~crc;
}
int main(void) {
  const unsigned char text[] = "IHDR and more";
  printf("%lu %lu", crc32_z(crc32_z(0, text, 4), text + 4, 9), crc32_z(5, 0, 0));
}
'''


class PatchPngdecTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.source = self.root / 'crc32.c'

    def run_with(self, *flags):
        (self.root / 'zutil.h').write_text('#define Z_NULL 0\n')
        (self.root / 'main.c').write_text(MAIN)
        subprocess.run(['cc', *flags, str(self.source), str(self.root / 'main.c'), '-o', str(self.root / 'a')],
                       check=True)
        return subprocess.run([str(self.root / 'a')], check=True, capture_output=True, text=True).stdout.split()

    def test_readers_use_the_rom_and_a_host_build_does_not(self):
        self.source.write_text(SOURCE)
        self.assertTrue(PATCH.patch_file(self.source))
        self.assertEqual(self.run_with('-DESP_PLATFORM'), [str(zlib.crc32(b'IHDR and more')), '0'])
        self.assertNotEqual(self.run_with()[0], str(zlib.crc32(b'IHDR and more')))

    def test_a_second_run_changes_nothing(self):
        self.source.write_text(SOURCE)
        PATCH.patch_file(self.source)
        once = self.source.read_bytes()
        self.assertFalse(PATCH.patch_file(self.source))
        self.assertEqual(self.source.read_bytes(), once)
        self.assertEqual(sorted(p.name for p in self.root.iterdir()), ['crc32.c'])

    def test_an_unknown_source_is_left_alone(self):
        self.source.write_text('another library')
        self.assertFalse(PATCH.patch_file(self.source))
        self.assertEqual(self.source.read_text(), 'another library')


if __name__ == '__main__':
    unittest.main()
