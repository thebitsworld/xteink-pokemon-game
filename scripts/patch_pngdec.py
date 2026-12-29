"""PlatformIO pre-build script: PNGdec's CRC-32 from the chip's ROM (CrossPoint #4960).

PNGdec brings its own zlib, whose crc32() links an 8 KB table and a 906-byte function to check one header per
picture. The ESP32-C3 and ESP32-S3 hold the same algorithm in ROM (same polynomial, same start and end inversion).
Other targets (the Metalio Plus, the simulators) keep zlib's own.
"""

try:
    Import("env")  # noqa: F821 (SCons-injected global)
except NameError:
    env = None
import os
from pathlib import Path

TARGETS = ("esp32c3", "esp32s3")
MARKER = "esp_rom_crc32_le"
INCLUDE = '#include "zutil.h"'
PROTOTYPE = """
#ifdef ESP_PLATFORM
#include <stdint.h>
/* xteink-pokemon: declared in esp_rom_crc.h, which library builds may not see. */
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *buf, uint32_t len);
#endif
"""
NULL_GUARD = "    if (buf == Z_NULL) return 0UL;"
ROM_CALL = """
#ifdef ESP_PLATFORM
    /* xteink-pokemon: the same value from ROM; the table and crc32_little() are not linked. */
    return esp_rom_crc32_le((uint32_t)crc, (const uint8_t *)buf, (uint32_t)len);
#endif"""


def patched(text):
    """The patched crc32.c, or None when it is patched already or is not the file this patch knows."""
    if MARKER in text or text.count(INCLUDE) != 1 or text.count(NULL_GUARD) != 1:
        return None
    line_end = text.index("\n", text.index(INCLUDE)) + 1
    text = text[:line_end] + PROTOTYPE + text[line_end:]
    return text.replace(NULL_GUARD, NULL_GUARD + ROM_CALL, 1)


def patch_file(path):
    path = Path(path)
    if not path.is_file():
        return False
    before = path.read_text(encoding="utf-8")
    after = patched(before)
    if after is None:
        if MARKER not in before:
            print("PNGdec crc32.c is not the known one: left as it is (%s)" % path)
        return False
    temporary = path.with_name(path.name + ".tmp")
    temporary.write_text(after, encoding="utf-8")
    os.replace(temporary, path)
    print("PNGdec CRC-32 from ROM: %s" % path)
    return True


if env is not None and env.BoardConfig().get("build.mcu", "") in TARGETS:
    patch_file(Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env.subst("$PIOENV") / "PNGdec" / "src" / "crc32.c")
