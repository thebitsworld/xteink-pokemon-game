#!/usr/bin/env python3
"""Lay out the dictionaries and voices the reader downloads (PLAN 124) as release files, with their lists.

    python3 scripts/generate_content_manifest.py --dictionaries <dir> --voices <dir> --output <dir>

--dictionaries: a folder with one StarDict folder per pack (assets/content/packs.json "folder"), as
scripts/build_wiktionary_dictionary.py writes them. --voices: xteink-pokemon-voices.zip unzipped (voices/ and the
licence files). Either may be left out: its list is then not written.

The output holds dictionaries.json, voices.json, every file they name and SHA256SUMS. Publishing is a separate step,
by the owner: all of it goes to the release `content-1` of thebitsworld/xteink-pokemon-fonts (docs/dictionary.md).
The rules checked here are the reader's own (src/util/ContentPacks.cpp).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
VERSION = 1
MAX_MANIFEST_BYTES = 16 * 1024
MAX_PACKS = 16
MAX_FILES = 10
MAX_FILE_BYTES = 64 * 1024 * 1024
SAFE_NAME = re.compile(r"[A-Za-z0-9_-]([A-Za-z0-9._-]{0,61}[A-Za-z0-9_-])?")
ENDINGS = {
    "dictionaries": (".ifo", ".idx", ".dict", ".dict.dz", ".syn", ".oft", ".cspt", ".txt"),
    "voices": (".vtts", ".bin", ".txt"),
}


def fail(message: str) -> None:
    raise SystemExit(f"ERROR: {message}")


def entry(kind: str, path: Path, asset: str, output: Path) -> dict:
    if not path.is_file():
        fail(f"missing file: {path}")
    for name in (path.name, asset):
        if not SAFE_NAME.fullmatch(name):
            fail(f"name the reader would refuse: {name}")
    if not path.name.endswith(ENDINGS[kind]) or path.name == "pack.txt":
        fail(f"file type the reader would refuse: {path.name}")
    data = path.read_bytes()
    if not 0 < len(data) <= MAX_FILE_BYTES:
        fail(f"size the reader would refuse: {path}")
    target = output / asset
    if target.exists() and target.read_bytes() != data:
        fail(f"two different files would be named {asset}")
    shutil.copyfile(path, target)
    return {"name": path.name, "asset": asset, "bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}


def pack_files(kind: str, pack: dict, source: Path, output: Path) -> list[dict]:
    if kind == "dictionaries":
        paths = sorted(p for p in (source / pack["folder"]).glob("*") if p.is_file())
        names = [p.name for p in paths]
        if not any(n.endswith(".idx") for n in names) or not any(n.endswith((".dict", ".dict.dz")) for n in names):
            fail(f"{pack['id']}: no StarDict dictionary in {source / pack['folder']}")
        if not any(n.lower().startswith("license") for n in names):
            fail(f"{pack['id']}: no LICENSE file beside the dictionary")
        return [entry(kind, p, f"{pack['id']}.{p.name}", output) for p in paths]
    found = []
    for name in pack["files"]:
        path = source / "voices" / name
        found.append(entry(kind, path if path.exists() else source / name, name, output))
    if not any(f["name"].endswith(".vtts") for f in found):
        fail(f"{pack['id']}: no voice")
    return found


def generate(kind: str, packs: list[dict], source: Path, output: Path) -> Path:
    if not 0 < len(packs) <= MAX_PACKS:
        fail(f"{kind}: {len(packs)} packs")
    listed = []
    for pack in packs:
        for key in ("id", "name", "license", "source"):
            if not pack.get(key):
                fail(f"{kind}: a pack without {key}")
        if not SAFE_NAME.fullmatch(pack["id"]):
            fail(f"id the reader would refuse: {pack['id']}")
        files = pack_files(kind, pack, source, output)
        if len(files) > MAX_FILES:
            fail(f"{pack['id']}: {len(files)} files")
        listed.append({key: pack[key] for key in ("id", "name", "license", "source")} | {"files": files})
    if len({pack["id"] for pack in listed}) != len(listed):
        fail(f"{kind}: an id twice")
    text = json.dumps({"version": VERSION, "packs": listed}, ensure_ascii=False, separators=(",", ":"))
    if len(text.encode()) > MAX_MANIFEST_BYTES:
        fail(f"{kind}: the list is over {MAX_MANIFEST_BYTES} bytes")
    path = output / f"{kind}.json"
    path.write_text(text + "\n", encoding="utf-8")
    return path


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--packs", type=Path, default=ROOT / "assets/content/packs.json")
    parser.add_argument("--dictionaries", type=Path)
    parser.add_argument("--voices", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not args.dictionaries and not args.voices:
        parser.error("give --dictionaries, --voices or both")
    if args.output.exists() and any(args.output.iterdir()):
        fail(f"{args.output} is not empty")
    args.output.mkdir(parents=True, exist_ok=True)
    packs = json.loads(args.packs.read_text(encoding="utf-8"))
    for kind, source in (("dictionaries", args.dictionaries), ("voices", args.voices)):
        if source:
            print(generate(kind, packs[kind], source, args.output))
    sums = [f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}" for p in sorted(args.output.iterdir())]
    (args.output / "SHA256SUMS").write_text("\n".join(sums) + "\n", encoding="utf-8")
    print(f"{len(sums)} files, {sum(p.stat().st_size for p in args.output.iterdir()) / 1e6:.1f} MB")


if __name__ == "__main__":
    main()
