"""
Fail the build when memcpy was linked into flash.

The flash driver calls memcpy while the flash cache is off, so a copy in flash
crashes the reader in early boot, every boot (X3 images of 2026-12-01). It must
come from IRAM or from the chip's ROM. This only looks at the linked ELF.

PlatformIO post-build script; also `python scripts/check_cache_safe_memcpy.py firmware.elf`.
"""

import struct
import sys

# Where a memcpy in flash fails the build. X3, X4 Pro and Metalio Plus images were each checked to pass; another chip
# only gets a line in the build log until one of its images was checked too.
ENFORCED_MCUS = ("esp32c3", "esp32s3", "esp32s31")

SHN_UNDEF = 0
SHN_ABS = 0xFFF1
SHT_SYMTAB = 2
STB_LOCAL = 0

SECTION_HEADER = struct.Struct("<10I")
SYMBOL = struct.Struct("<IIIBBH")


def _name(table, offset):
    return table[offset:table.index(b"\0", offset)].decode("utf-8", "replace")


def find_symbol(elf_path, wanted):
    """(address, section name) of a global symbol in a 32-bit little-endian ELF, or None.

    The section of a symbol the linker script defines (the ROM's) is "ABS".
    """
    with open(elf_path, "rb") as elf:
        header = elf.read(52)
        if len(header) < 52 or header[:6] != b"\x7fELF\x01\x01":
            raise ValueError(f"{elf_path}: not a 32-bit little-endian ELF")
        section_offset = struct.unpack_from("<I", header, 32)[0]
        entry_size, count, names_index = struct.unpack_from("<3H", header, 46)

        def read(offset, size):
            elf.seek(offset)
            data = elf.read(size)
            if len(data) != size:
                raise ValueError(f"{elf_path}: truncated ELF")
            return data

        sections = [SECTION_HEADER.unpack(read(section_offset + i * entry_size, SECTION_HEADER.size))
                    for i in range(count)]
        section_names = read(*sections[names_index][4:6])
        for section in sections:
            if section[1] != SHT_SYMTAB:
                continue
            symbol_names = read(*sections[section[6]][4:6])
            for name, value, _size, info, _other, index in SYMBOL.iter_unpack(read(*section[4:6])):
                if info >> 4 == STB_LOCAL or index == SHN_UNDEF:
                    continue
                if not symbol_names.startswith(wanted.encode() + b"\0", name):
                    continue
                if index == SHN_ABS:
                    return value, "ABS"
                if index >= count:
                    raise ValueError(f"{elf_path}: {wanted} is in no section")
                return value, _name(section_names, sections[index][0])
    return None


def locate(elf_path, symbol="memcpy"):
    """(description of where the symbol is, whether that is safe with the flash cache off)."""
    found = find_symbol(elf_path, symbol)
    if found is None:
        return f"{symbol} is missing from {elf_path}", False
    address, section = found
    if section == "ABS":
        return f"{symbol} at 0x{address:08x} in the chip ROM", True
    return f"{symbol} at 0x{address:08x} in {section}", section.startswith(".iram")


def check_cache_safe_memcpy(target, source, env):
    del source
    where, safe = locate(str(target[0]))
    if safe:
        print(f"Flash cache audit passed: {where}")
        return
    mcu = env.BoardConfig().get("build.mcu")
    if mcu not in ENFORCED_MCUS:
        print(f"Flash cache audit: {where}; not enforced on {mcu}", file=sys.stderr)
        return
    print(f"Unsafe firmware: {where}. The flash driver needs memcpy in IRAM or ROM; this image would crash at every "
          "boot. Usual cause: an old sdkconfig.<env> rebuilt the framework libraries (see CLAUDE.md, Machine setup).",
          file=sys.stderr)
    env.Exit(1)


if __name__ == "__main__":
    description, is_safe = locate(sys.argv[1])
    print(description)
    sys.exit(0 if is_safe else 1)

try:
    Import("env")                                           # noqa: F821  # type: ignore[name-defined]
except NameError:
    pass  # imported by its test
else:
    env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", check_cache_safe_memcpy)  # noqa: F821  # type: ignore[name-defined]
