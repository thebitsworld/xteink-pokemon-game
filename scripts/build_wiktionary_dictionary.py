#!/usr/bin/env python3
"""Build a StarDict dictionary for the reader from Vietnamese Wiktionary (PLAN 124).

Input: one language's JSONL from https://kaikki.org/viwiktionary/ (Wiktextract's extraction of vi.wiktionary.org;
"Tiếng Việt" for Vietnamese - Vietnamese, "Tiếng Anh" for English - Vietnamese). Wiktionary's text is CC BY-SA 4.0:
the dictionary keeps that licence and names its source, in the .ifo and in LICENSE.txt beside it.

    python3 scripts/build_wiktionary_dictionary.py --input vi.jsonl --output out/vi-vi \
        --name "Việt - Việt (Wiktionary)" --date 2026-12-19

Output: dict.ifo, dict.idx, dict.dict, dict.idx.oft, dict.idx.oft.cspt (prepared, so the first lookup needs no indexing
on the reader) and LICENSE.txt. scripts/generate_content_manifest.py takes the folder from there.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import dictionary_tools  # noqa: E402

MAX_WORD_BYTES = 200  # the reader reads headwords into 256 bytes
MAX_DEFINITION = 4000  # characters; a longer entry is cut at a line
MAX_BASE_DEFINITION = 600  # of the base word, under an inflected form

LICENSE = """{name}

Source: Wiktionary tiếng Việt (https://vi.wiktionary.org), extracted by Wiktextract
(https://kaikki.org/viwiktionary/), {date}. The authors are the contributors listed in each entry's page history.

Licence: Creative Commons Attribution-ShareAlike 4.0 International (CC BY-SA 4.0),
https://creativecommons.org/licenses/by-sa/4.0/

Changes: entries turned into the StarDict format; pronunciation, etymology, translations and categories left out,
long entries cut, inflected forms given their base word's meaning. This dictionary is under the same licence.
"""


def clean(text: str) -> str:
    return unicodedata.normalize("NFC", " ".join(str(text).split()))


def cut(text: str, limit: int) -> str:
    if len(text) <= limit:
        return text
    kept = text[:limit].rsplit("\n", 1)[0] if "\n" in text[:limit] else text[:limit].rsplit(" ", 1)[0]
    return kept + " …"


def read_entries(lines) -> tuple[dict[str, list[str]], dict[str, set[str]]]:
    """Headword -> its definition lines; and headword -> base words, for words that are only inflected forms."""
    entries: dict[str, list[str]] = {}
    bases: dict[str, set[str]] = {}
    has_meaning: set[str] = set()
    for line in lines:
        if not line.strip():
            continue
        item = json.loads(line)
        word = clean(item.get("word", ""))
        if not word or len(word.encode()) > MAX_WORD_BYTES:
            continue
        part = clean(item.get("pos_title", ""))
        out: list[str] = []
        for sense in item.get("senses", []):
            glosses = [clean(g) for g in sense.get("glosses", []) if clean(g)]
            if not glosses:
                continue
            forms = [clean(f.get("word", "")) for f in sense.get("form_of", [])]
            if forms:
                bases.setdefault(word, set()).update(f for f in forms if f and f != word)
            else:
                has_meaning.add(word)
            text = f"{len(out) + 1}. " + " - ".join(glosses)
            for example in sense.get("examples", [])[:1]:
                sample, meaning = clean(example.get("text", "")), clean(example.get("translation", ""))
                if sample and len(sample) <= 160:
                    text += f"\n   {sample}" + (f" - {meaning}" if meaning else "")
            out.append(text)
        if out:
            entries.setdefault(word, []).append((f"[{part}]\n" if part else "") + "\n".join(out))
    return entries, {word: found for word, found in bases.items() if word not in has_meaning}


def build(lines, output: Path, name: str, date: str) -> int:
    entries, bases = read_entries(lines)
    texts = {word: "\n".join(parts) for word, parts in entries.items()}
    final = {}
    for word, text in texts.items():
        for base in sorted(bases.get(word, ())):
            if base in texts and base not in bases:
                text += f"\n\n{base}\n{cut(texts[base], MAX_BASE_DEFINITION)}"
        final[word] = cut(text, MAX_DEFINITION)
    if not final:
        raise SystemExit("ERROR: no entries in the input")
    output.mkdir(parents=True, exist_ok=True)
    for old in output.iterdir():
        old.unlink()
    index, data = bytearray(), bytearray()
    # StarDict's order: ASCII letters without case, then the bytes.
    for word in sorted(final, key=lambda w: (w.encode().lower(), w.encode())):
        body = final[word].encode()
        index += word.encode() + b"\0" + struct.pack(">II", len(data), len(body))
        data += body
    (output / "dict.idx").write_bytes(index)
    (output / "dict.dict").write_bytes(data)
    (output / "dict.ifo").write_text(
        "StarDict's dict ifo file\nversion=2.4.2\n"
        f"bookname={name}\nwordcount={len(final)}\nidxfilesize={len(index)}\nsametypesequence=m\n"
        f"date={date}\nwebsite=https://vi.wiktionary.org\ndescription=Wiktionary, CC BY-SA 4.0\n", encoding="utf-8")
    (output / "LICENSE.txt").write_text(LICENSE.format(name=name, date=date), encoding="utf-8")
    dictionary_tools.prep(output)
    return len(final)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--name", required=True)
    parser.add_argument("--date", required=True, help="date of the extraction (the file's Last-Modified)")
    args = parser.parse_args()
    with args.input.open(encoding="utf-8") as lines:
        count = build(lines, args.output, args.name, args.date)
    size = sum(p.stat().st_size for p in args.output.iterdir())
    print(f"{args.output}: {count} words, {size / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
