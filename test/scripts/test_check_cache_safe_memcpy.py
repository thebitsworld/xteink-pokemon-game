#!/usr/bin/env python3
"""The build check that refuses an image whose memcpy is in flash, on ELF files made here.

`python test/scripts/test_check_cache_safe_memcpy.py firmware.elf` also takes a real image: it must pass as built and
fail once its memcpy is moved to the flash section in a copy.
"""

from pathlib import Path
import struct
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "scripts/check_cache_safe_memcpy.py"
sys.path.insert(0, str(ROOT / "scripts"))
import check_cache_safe_memcpy as check  # noqa: E402

GLOBAL_FUNC, LOCAL_FUNC, WEAK_FUNC = 0x12, 0x02, 0x22
UNDEF, ABS = 0, 0xFFF1
SECTIONS = ["", ".iram0.text", ".flash.text", ".symtab", ".strtab", ".shstrtab"]
IRAM, FLASH = 1, 2


def strings(names):
    table, offsets = b"\0", {"": 0}
    for name in names:
        offsets.setdefault(name, len(table))
        table += name.encode() + b"\0"
    return table, offsets


def elf(symbols):
    names, name_at = strings([s[0] for s in symbols])
    section_names, section_name_at = strings(SECTIONS)
    symtab = bytes(16) + b"".join(
        struct.pack("<IIIBBH", name_at[name], address, 16, info, 0, section)
        for name, address, info, section in symbols)
    body = symtab + names + section_names
    starts = {3: (52, len(symtab)), 4: (52 + len(symtab), len(names)),
              5: (52 + len(symtab) + len(names), len(section_names))}
    headers = b""
    for i, name in enumerate(SECTIONS):
        kind = {0: 0, 3: 2, 4: 3, 5: 3}.get(i, 1)
        offset, size = starts.get(i, (0, 0))
        headers += struct.pack("<10I", section_name_at[name], kind, 0, 0, offset, size, 4 if i == 3 else 0, 0, 1,
                               16 if i == 3 else 0)
    header = b"\x7fELF\x01\x01\x01" + bytes(9)
    header += struct.pack("<HHIIIIIHHHHHH", 2, 243, 1, 0, 0, 52 + len(body), 0, 52, 0, 0, 40, len(SECTIONS), 5)
    return header + body + headers


def run(path):
    return subprocess.run([sys.executable, str(SCRIPT), str(path)], capture_output=True, text=True)


class FakeEnv:
    def __init__(self, mcu):
        self.mcu = mcu
        self.code = None

    def BoardConfig(self):
        return {"build.mcu": self.mcu}

    def Exit(self, code):
        self.code = code


CASES = {
    "IRAM": ([("memcpy", 0x40388028, GLOBAL_FUNC, IRAM)], True),
    "weak in IRAM": ([("memcpy", 0x40388028, WEAK_FUNC, IRAM)], True),
    "ROM": ([("memcpy", 0x40000358, GLOBAL_FUNC, ABS)], True),
    "flash": ([("memcpy", 0x4246110C, GLOBAL_FUNC, FLASH)], False),
    "missing": ([("memset", 0x40000354, GLOBAL_FUNC, ABS)], False),
    "only referenced": ([("memcpy", 0, GLOBAL_FUNC, UNDEF)], False),
    # Names that contain memcpy, and a file's own static one, say nothing about the global symbol.
    "look-alikes": ([("esp_memcpy", 0x40388000, GLOBAL_FUNC, IRAM), ("memcpy_s", 0x40388010, GLOBAL_FUNC, IRAM),
                     ("memcpy", 0x40388020, LOCAL_FUNC, IRAM), ("memcpy", 0x4246110C, GLOBAL_FUNC, FLASH)], False),
}

with tempfile.TemporaryDirectory(prefix="memcpy-check-") as tmp:
    image = Path(tmp) / "firmware.elf"
    for label, (symbols, safe) in CASES.items():
        image.write_bytes(elf(symbols))
        result = run(image)
        assert (result.returncode == 0) == safe, (label, result.stdout, result.stderr)
        for mcu, enforced in (("esp32c3", True), ("esp32s3", True), ("esp32s31", True), ("esp32c6", False)):
            env = FakeEnv(mcu)
            check.check_cache_safe_memcpy([image], [], env)
            assert env.code == (1 if enforced and not safe else None), (label, mcu)

    for broken in (b"", b"not an ELF" * 10, elf(CASES["IRAM"][0])[:120]):
        image.write_bytes(broken)
        assert run(image).returncode != 0

    if len(sys.argv) > 1:
        real = Path(sys.argv[1])
        assert run(real).returncode == 0, "the real image was refused"
        data = bytearray(real.read_bytes())
        offset, (size, count, names_index) = struct.unpack_from("<I", data, 32)[0], struct.unpack_from("<3H", data, 46)
        headers = [struct.unpack_from("<10I", data, offset + i * size) for i in range(count)]
        section_names = headers[names_index][4]
        flash = next(i for i, h in enumerate(headers) if data.startswith(b".flash.text\0", section_names + h[0]))
        moved = 0
        for h in (h for h in headers if h[1] == 2):
            for at in range(h[4], h[4] + h[5], 16):
                name = struct.unpack_from("<I", data, at)[0]
                if data[at + 12] >> 4 and data.startswith(b"memcpy\0", headers[h[6]][4] + name):
                    struct.pack_into("<H", data, at + 14, flash)
                    moved += 1
        assert moved == 1
        image.write_bytes(data)
        result = run(image)
        assert result.returncode == 1 and ".flash.text" in result.stdout, result.stdout
        print(f"Real image: passes as built; doctored copy refused ({result.stdout.strip()})")

print(f"PASS: {len(CASES)} symbol placements, unreadable ELF files")
