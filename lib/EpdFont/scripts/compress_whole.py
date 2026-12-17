#!/usr/bin/env python3
"""Compress a 1-bit built-in font header (fontconvert.py output) into one DEFLATE stream.

The packed bitmap array becomes a single raw-DEFLATE stream and the font gets one EpdFontGroup describing it; glyph
offsets stay the packed offsets. Such a font only draws after ResidentFont::inflate() (lib/EpdFont/ResidentFont.h)
puts the bitmaps back in RAM at boot (the Metalio Plus's notoui_* set, PLAN 185).

    python compress_whole.py ../builtinFonts/notoui_16_regular.h            # rewrite in place
    python fontconvert.py ... | python compress_whole.py - > out.h          # filter
"""

import re
import sys
import zlib


def deflate_raw(data: bytes) -> bytes:
    try:
        import zopfli.zlib  # smaller streams, same format

        raw = zopfli.zlib.compress(data)[2:-4]
    except ImportError:
        compressor = zlib.compressobj(level=9, wbits=-15)
        raw = compressor.compress(data) + compressor.flush()
    if zlib.decompress(raw, -15) != data:
        raise RuntimeError("raw-DEFLATE round trip failed")
    return raw


def compress_header(text: str) -> str:
    if "compressed: whole" in text:
        return text
    m = re.search(r"static const uint8_t (\w+)Bitmaps\[(\d+)\] = \{(.*?)\};", text, re.S)
    if not m:
        raise ValueError("no Bitmaps array")
    name, length = m.group(1), int(m.group(2))
    if "mode: 1-bit" not in text or "compressed: true" in text:
        raise ValueError(f"{name}: only uncompressed 1-bit headers can be compressed whole")
    raw = bytes(int(b, 16) for b in re.findall(r"0x([0-9A-Fa-f]{2})", m.group(3)))
    if len(raw) != length:
        raise ValueError(f"{name}: {len(raw)} bitmap bytes, header says {length}")
    packed = deflate_raw(raw)
    glyph_count = len(re.findall(r"^\s*\{[^}]*\},\s*//", text[text.index(f"{name}Glyphs[]"):].split("};")[0], re.M))

    lines = [f"static const uint8_t {name}Bitmaps[{len(packed)}] = {{  // one raw-DEFLATE stream of {length} bytes"]
    for i in range(0, len(packed), 16):
        lines.append("    " + " ".join(f"0x{b:02X}," for b in packed[i:i + 16]))
    lines.append("};")
    text = text[: m.start()] + "\n".join(lines) + text[m.end():]

    group = (f"// The whole bitmap as one group (compress_whole.py): ResidentFont::inflate() unpacks it at boot.\n"
             f"static const EpdFontGroup {name}Groups[] = {{\n    {{ 0, {len(packed)}, {length}, {glyph_count}, 0 }},\n}};\n\n")
    data_at = text.index(f"static constexpr EpdFontData {name} = {{")
    text = text[:data_at] + group + text[data_at:]

    # The EpdFontData fields after is2Bit: groups, groupCount.
    pat = re.compile(r"(static constexpr EpdFontData " + name + r" = \{(?:\n[^\n]*){7}\n    false,\n)    nullptr,\n    0,\n")
    text, n = pat.subn(lambda mm: mm.group(1) + f"    {name}Groups,\n    1,\n", text)
    if n != 1:
        raise ValueError(f"{name}: EpdFontData groups fields not found")
    text = text.replace(" * mode: 1-bit", " * mode: 1-bit  compressed: whole", 1)
    print(f"{name}: {length} -> {len(packed)} bytes ({100 * len(packed) / length:.1f}%), {glyph_count} glyphs",
          file=sys.stderr)
    return text


def main() -> None:
    for path in sys.argv[1:] or ["-"]:
        if path == "-":
            sys.stdout.write(compress_header(sys.stdin.read()))
            continue
        with open(path, encoding="utf-8", newline="") as f:
            text = f.read()
        crlf = "\r\n" in text
        out = compress_header(text.replace("\r\n", "\n"))
        if crlf:
            out = out.replace("\n", "\r\n")
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(out)


if __name__ == "__main__":
    main()
