#!/usr/bin/env python3
"""Build and run the simulator smoke test against an isolated fs_ directory."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_BOOK = ROOT / "test" / "epubs" / "test_reader_rendering_matrix.epub"
# fs_/pokemon is the simulator's own SD sandbox; images/pokemon is where a
# locally built art pack lands (docs/artwork-setup.md). Either works.
POKEMON_ASSET_CANDIDATES = (ROOT / "fs_" / "pokemon", ROOT / "images" / "pokemon")
CRASH_PATTERNS = (
    "std::bad_alloc",
    "terminating due to uncaught exception",
    "Assertion failed",
    "Segmentation fault",
    "AddressSanitizer",
    "UndefinedBehaviorSanitizer",
)
POKEMON_ART_ERROR_PATTERNS = (
    "[PKART] Missing Pokemon art",
    "[PKART] Invalid Pokemon art",
    "[PKART] Could not render Pokemon art",
    "[GFX] Failed to read row",
)
POKEMON_DETAIL_SUCCESS_MARKER = "Pokemon Pokedex detail card rendered"
# test/lua_apps/<id>/ are copied into the SD sandbox for --lua-apps; the smoke
# app logs these markers as it runs (test/lua_apps/smoke/main.lua).
LUA_APPS_SOURCE = ROOT / "test" / "lua_apps"
LUA_SMOKE_MARKERS = ("LUA_SMOKE sandbox ok", "LUA_SMOKE init ok", "LUA_SMOKE draw ok", "LUA_SMOKE confirm 1", "LUA_SMOKE exit")


def dictzip_bytes(data: bytes, chunk_length: int = 60000) -> bytes:
    """Create a real dictzip RA fixture with independently readable chunks."""
    compressor = zlib.compressobj(wbits=-15)
    chunks = [compressor.compress(data[pos:pos + chunk_length]) + compressor.flush(zlib.Z_FULL_FLUSH)
              for pos in range(0, len(data), chunk_length)]
    table = struct.pack("<HHH", 1, chunk_length, len(chunks))
    table += b"".join(struct.pack("<H", len(chunk)) for chunk in chunks)
    extra = b"RA" + struct.pack("<H", len(table)) + table
    return (b"\x1f\x8b\x08\x04" + b"\0" * 6 + struct.pack("<H", len(extra)) + extra
            + b"".join(chunks) + compressor.flush(zlib.Z_FINISH)
            + struct.pack("<II", zlib.crc32(data), len(data)))


def program_path(env_name: str) -> Path:
    build_dir = Path(os.environ.get("PLATFORMIO_BUILD_DIR", ROOT / ".pio" / "build"))
    return build_dir / env_name / "program"


def build_simulator(env_name: str) -> None:
    print(f"Building {env_name} simulator...", flush=True)
    proc = subprocess.run(["pio", "run", "-e", env_name, "-j1"], cwd=ROOT)
    if proc.returncode != 0:
        raise SystemExit(proc.returncode)


def prepare_fs(temp_root: Path, book: Path) -> str:
    books_dir = temp_root / "fs_" / "books"
    books_dir.mkdir(parents=True, exist_ok=True)

    target = books_dir / book.name
    shutil.copy2(book, target)
    return f"/books/{book.name}"


def prepare_asset_mock(temp_root: Path, snapshot: str | None, hyphenation_only: bool = False) -> Path:
    """Copy immutable producer bytes into a disposable mock, or make local fixtures.

    Preserve full snapshot paths for companions and provide scoped translation
    discovery for the running firmware. Never mutate
    the supplied snapshot and never qualify TLS/publication with this transport.
    """
    mock = temp_root / "asset-http-mock"
    mock.mkdir()
    if snapshot:
        source = Path(snapshot).resolve()
        if source.is_file():
            source = source.parent
        if not (source / "snapshot.json").is_file():
            raise ValueError("--asset-snapshot must name one snapshot directory or snapshot.json")
        kinds = (("hyphenation", "cphyph"),) if hyphenation_only else (("hyphenation", "cphyph"), ("translation", "yaml"))
        for kind, extension in kinds:
            catalog_file = source / "catalogs" / "stable" / f"{kind}.json"
            catalog = json.loads(catalog_file.read_bytes())
            for entry in catalog["entries"]:
                if not re.fullmatch(r"[0-9a-f]{64}", entry["sha256"]) or not 0 < entry["bytes"] <= 262144:
                    raise ValueError("Snapshot contains an invalid digest or payload size")
                payload = source / kind / f"{entry['sha256']}.{extension}"
                data = payload.read_bytes()
                if len(data) != entry["bytes"] or hashlib.sha256(data).hexdigest() != entry["sha256"]:
                    raise ValueError(f"Snapshot payload mismatch: {payload}")
                destination = mock / "snapshots" / catalog["revision"] / kind / payload.name
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(payload, destination)
            shutil.copy2(catalog_file, mock / catalog_file.name)
        # Derive each recipient closure from both exact indexes, including
        # opaque source archives. This fixture validator never approves a release.
        indexes = {}
        for name in ("notices.json", "sources.json"):
            raw = (source / name).read_bytes()
            if not 0 < len(raw) <= 2097152:
                raise ValueError("Companion index exceeds bound")
            indexes[name] = json.loads(raw)
        for kind, _ in kinds:
            catalog = json.loads((mock / f"{kind}.json").read_bytes())
            prefix = f"snapshots/{catalog['revision']}/"
            for name in indexes:
                target = mock / prefix / name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source / name, target)
            for entry in catalog["entries"]:
                references = {}
                total = 0
                for index in indexes.values():
                    files = index[kind][entry["code"]]["files"]
                    if not 0 < len(files) <= 16:
                        raise ValueError("Selected companion list exceeds bound")
                    for ref in files:
                        path = ref["path"]
                        if (len(path) > 240 or not path.startswith(prefix + "source/") or
                            not re.fullmatch(r"[A-Za-z0-9._/-]+", path) or
                            any(part in ("", ".", "..") for part in path.split("/")) or
                            not re.fullmatch(r"[0-9a-f]{64}", ref["sha256"]) or
                            not 0 < ref["bytes"] <= 2097152):
                            raise ValueError("Invalid companion reference")
                        total += ref["bytes"]
                        if path in references and references[path] != ref:
                            raise ValueError("Conflicting companion references")
                        references[path] = ref
                if len(references) > 32 or total > 8388608:
                    raise ValueError("Companion closure exceeds bound")
                expected = temp_root / "asset-expected" / f"{kind}-{entry['code']}.txt"
                expected.parent.mkdir(exist_ok=True)
                lines = []
                for path, ref in references.items():
                    original = source / path.removeprefix(prefix)
                    data = original.read_bytes()
                    if len(data) != ref["bytes"] or hashlib.sha256(data).hexdigest() != ref["sha256"]:
                        raise ValueError(f"Companion mismatch: {original}")
                    target = mock / path
                    target.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(original, target)
                    lines.append(path.removeprefix(prefix))
                expected.write_text("\n".join([*lines, "notices.json", "sources.json"]) + "\n")
        print(f"Asset smoke uses copied, unpublished snapshot and complete indexed companions: {source}", flush=True)
    else:
        from generate_language_template import generate
        from package_hyphenation import CODES, pack_bytes
        generated = generate("simulator-local-fixture")
        contract = json.loads(generated["language-template.json"])
        common = {"schema": 1, "channel": "stable", "revision": contract["sourceCommit"],
                  "format": 1, "requires": 0, "notices": "notices.json", "sources": "sources.json"}
        hyphenation = dict(common, kind="hyphenation", entries=[])
        for code in CODES:
            data = pack_bytes(code)
            digest = hashlib.sha256(data).hexdigest()
            (mock / f"{digest}.cphyph").write_bytes(data)
            hyphenation["entries"].append({"code": code, "bytes": len(data), "sha256": digest})
        translation = dict(common, kind="translation", source=contract["englishSourceSha256"],
                           keyset=contract["keysetSha256"], entries=[])
        for language in contract["languages"]:
            if "translation" not in language:
                continue
            reference = language["translation"]
            data = generated[reference["filename"]]
            (mock / f"{reference['sha256']}.yaml").write_bytes(data)
            translation["entries"].append({"code": language["code"], "name": language["name"],
                                            "bytes": len(data), "sha256": reference["sha256"]})
        for kind, catalog in (("hyphenation", hyphenation), ("translation", translation)):
            (mock / f"{kind}.json").write_text(json.dumps(catalog, ensure_ascii=False, separators=(",", ":")))
        revision = common["revision"]
        prefix = f"snapshots/{revision}/"
        notice = b"TEST-ONLY functional fixture; not a distributable source/license arrangement.\n"
        path = prefix + "source/TEST-ONLY.txt"
        target = mock / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(notice)
        ref = {"path": path, "bytes": len(notice), "sha256": hashlib.sha256(notice).hexdigest()}
        index = {kind: {entry["code"]: {"files": [ref]} for entry in catalog["entries"]}
                 for kind, catalog in (("hyphenation", hyphenation), ("translation", translation))}
        for name in ("notices.json", "sources.json"):
            (mock / prefix / name).write_text(json.dumps(index, separators=(",", ":")))
        for kind, catalog in (("hyphenation", hyphenation), ("translation", translation)):
            extension = "cphyph" if kind == "hyphenation" else "yaml"
            for entry in catalog["entries"]:
                payload = mock / f"{entry['sha256']}.{extension}"
                destination = mock / prefix / kind / payload.name
                destination.parent.mkdir(parents=True, exist_ok=True)
                shutil.move(payload, destination)
                expected = temp_root / "asset-expected" / f"{kind}-{entry['code']}.txt"
                expected.parent.mkdir(exist_ok=True)
                expected.write_text("source/TEST-ONLY.txt\nnotices.json\nsources.json\n")
        print("Asset smoke uses disposable working-source fixtures, not a release snapshot", flush=True)
    translation_file = mock / "translation.json"
    if translation_file.is_file():
        from generate_language_template import generate
        from publish_language_assets import catalog_key
        contract = json.loads(generate("simulator-local-fixture")["language-template.json"])
        # Obsolete-snapshot tests intentionally serve mismatched bytes at the
        # running firmware's lookup path, so parser rejection is still exercised.
        lookup = dict(json.loads(translation_file.read_bytes()),
                      source=contract["englishSourceSha256"], keyset=contract["keysetSha256"])
        destination = mock / catalog_key(lookup)
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(translation_file, destination)
    return mock


def prepare_pokemon_assets(temp_root: Path) -> None:
    source = next((path for path in POKEMON_ASSET_CANDIDATES if path.is_dir()), None)
    if source is None:
        raise FileNotFoundError(f"Pokemon assets not found in any of: {', '.join(map(str, POKEMON_ASSET_CANDIDATES))}")
    target = temp_root / "fs_" / "pokemon"
    shutil.copytree(source, target)
    prepare_pokedex_card_fixture(target / "pokedex" / "portrait" / "004.bmp")
    prepare_pokedex_card_fixture(target / "pokedex" / "landscape" / "004.bmp", 288, 432)


def prepare_pokedex_card_fixture(target: Path, width: int = 472, height: int = 708) -> None:
    """Write a packaged-size 1-bit card that exercises the dedicated SD path."""
    row_stride = ((width + 31) // 32) * 4
    palette = bytes((0, 0, 0, 0, 255, 255, 255, 0))
    pixels = bytearray()
    for y in range(height):
        row = bytearray(b"\xff" * row_stride)
        for x in range(width):
            if (x % 23 == 0 or y % 29 == 0):
                row[x // 8] &= ~(0x80 >> (x % 8))
        pixels.extend(row)

    pixel_offset = 14 + 40 + len(palette)
    file_size = pixel_offset + len(pixels)
    header = struct.pack("<2sIHHI", b"BM", file_size, 0, 0, pixel_offset)
    dib = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 1, 0, len(pixels), 2835, 2835, 2, 2)
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(header + dib + palette + pixels)


def prepare_lua_apps(temp_root: Path) -> None:
    target = temp_root / "fs_" / ".crosspoint" / "apps"
    target.mkdir(parents=True, exist_ok=True)
    for app in sorted(LUA_APPS_SOURCE.iterdir()):
        if app.is_dir():
            shutil.copytree(app, target / app.name)


def lua_smoke_output_error(output: str) -> str | None:
    for line in output.splitlines():
        if "[ERR]" in line and "[LUA]" in line:
            return f"Lua error: {line.strip()}"
    for marker in LUA_SMOKE_MARKERS:
        if marker not in output:
            return f"missing Lua app marker: {marker}"
    return None


def pokemon_smoke_output_error(output: str) -> str | None:
    for pattern in POKEMON_ART_ERROR_PATTERNS:
        if pattern in output:
            return f"artwork failure: {pattern}"
    if POKEMON_DETAIL_SUCCESS_MARKER not in output:
        return "Pokédex detail card was not rendered"
    return None


def build_smoke_environment(
    base_env: dict[str, str], args: argparse.Namespace, storage_root: Path, simulator_book_path: str
) -> dict[str, str]:
    env = base_env.copy()
    env["CROSSPOINT_SIM_SD"] = str(storage_root)
    env["CROSSINK_SIMULATOR_SMOKE_TEST"] = "1"
    env["CROSSINK_SIMULATOR_SMOKE_BOOK"] = simulator_book_path
    env["CROSSINK_SIMULATOR_SMOKE_PAGE_TURNS"] = str(args.page_turns)
    if args.pokemon:
        env["CROSSINK_SIMULATOR_START_POKEMON"] = "1"
    if args.lua_apps:
        env["CROSSINK_SIMULATOR_LUA_APPS"] = "1"
    if args.home_navigation:
        env["CROSSINK_SIMULATOR_HOME_NAVIGATION"] = "1"
    if args.landscape:
        env["CROSSINK_SIMULATOR_POKEMON_LANDSCAPE"] = "1"
    if args.font_dir and args.font_family:
        env["CROSSINK_SIMULATOR_SMOKE_ISOLATED_FONTS"] = "1"
    if args.font_family:
        env["CROSSINK_SIMULATOR_SMOKE_FONT_FAMILY"] = args.font_family
    if args.frontlight_sync:
        env["CROSSINK_SIMULATOR_SMOKE_FRONTLIGHT_SYNC"] = "1"
    if args.frontlight_layout:
        env["CROSSINK_SIMULATOR_SMOKE_FRONTLIGHT_LAYOUT"] = "1"
    if args.frontlight_captures:
        capture_dir = Path(args.frontlight_captures).resolve()
        capture_dir.mkdir(parents=True, exist_ok=True)
        env["CROSSINK_SIMULATOR_SMOKE_FRONTLIGHT_CAPTURES"] = str(capture_dir)
    if args.headless:
        env.setdefault("SDL_VIDEODRIVER", "dummy")
    return env


def write_long_chapter_book(target: Path, chapters: int = 1) -> None:
    """A book of 150 KB chapters of plain paragraphs, over the copied fixture."""
    names = [f"c{i or ''}" for i in range(chapters)]
    words = ("the quiet river carried small boats past willow trees while children watched from bridges and old men "
             "told stories of winters long ago when snow covered every roof in valley").split()
    body = []
    size = position = 0
    while size < 150_000:
        length = 25 + position % 53
        text = [words[(position * 7 + i * i) % len(words)] for i in range(length)]
        text[3] = f"<i>{text[3]}</i>"
        text[7] = f"<b>{text[7]}</b>"
        body.append(f"<p>{' '.join(text)}.</p>")
        size += len(body[-1])
        position += length
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as book:
        book.writestr("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
        book.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" '
                      'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile '
                      'full-path="c.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
        book.writestr("c.opf", '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" '
                      'unique-identifier="i"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
                      '<dc:identifier id="i">long-chapter</dc:identifier><dc:title>Long Chapter</dc:title>'
                      '<dc:language>en</dc:language></metadata><manifest>'
                      '<item id="n" href="n.xhtml" media-type="application/xhtml+xml" properties="nav"/>'
                      + "".join(f'<item id="{n}" href="{n}.xhtml" media-type="application/xhtml+xml"/>' for n in names)
                      + '</manifest><spine>' + "".join(f'<itemref idref="{n}"/>' for n in names)
                      + '</spine></package>')
        book.writestr("n.xhtml", '<html xmlns="http://www.w3.org/1999/xhtml" '
                      'xmlns:epub="http://www.idpf.org/2007/ops"><body><nav epub:type="toc"><ol>'
                      '<li><a href="c.xhtml">Chapter</a></li></ol></nav></body></html>')
        for name in names:
            book.writestr(f"{name}.xhtml", '<?xml version="1.0" encoding="utf-8"?>'
                          '<html xmlns="http://www.w3.org/1999/xhtml">'
                          f"<head><title>c</title></head><body>{''.join(body)}</body></html>")


TRIES_BYTES = 108  # sizeof(Tries), ChargingLayoutPolicy.h


def check_charge_boot(program: Path, args: argparse.Namespace) -> str | None:
    """A sleeping reader whose charger is plugged in (runChargeBoot, PLAN 260): one process for each boot. The fault found."""
    with tempfile.TemporaryDirectory(prefix="crossink-sim-charge-boot-") as temp_dir_name:
        temp_root = Path(temp_dir_name)
        card = temp_root / "fs_"
        data = card / ".crosspoint"
        data.mkdir(parents=True)
        (card / "books").mkdir()
        write_long_chapter_book(card / "books" / "long.epub", chapters=4)
        (data / "crossink-settings.json").write_text(json.dumps({"layOutWhileCharging": 1}))
        state = data / "state.json"
        state.write_text(json.dumps({"openEpubPath": "/books/long.epub", "lastSleepFromReader": True,
                                     "showBootScreen": False, "welcomeStep": 255}))
        tries = data / "charge-layout-tries.bin"

        def chapters() -> dict[str, int]:
            return {str(f): f.stat().st_mtime_ns for f in data.rglob("*") if f.is_file() and "layout" in f.parent.parts}

        def boot(**extra: str) -> str:
            env = {k: v for k, v in os.environ.items() if not k.startswith(("CROSSINK_SIM", "CROSSPOINT_SIM"))}
            env.update(CROSSPOINT_SIM_SD=str(card), **extra)
            if args.headless:
                env.setdefault("SDL_VIDEODRIVER", "dummy")
            proc = subprocess.run([str(program)], cwd=temp_root, env=env, text=True, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, timeout=120)
            print(proc.stdout, end="")
            if proc.returncode != 0 or any(pattern in proc.stdout for pattern in CRASH_PATTERNS):
                raise RuntimeError(f"exit code {proc.returncode}")
            return proc.stdout

        try:
            before = state.read_bytes()
            # Power in the middle of the work opens the reader; what was laid out stays.
            out = boot(CROSSINK_SIMULATOR_CHARGE_BOOT="cable", CROSSPOINT_SIM_INPUT_SCRIPT="1:POWER:900",
                       CROSSPOINT_SIM_INPUT_SCRIPT_AFTER_WAKE="4000:QUIT")
            if "Power while on the charger: restarting" not in out or "Back to sleep" in out:
                return "Power did not open the reader"
            state.write_bytes(before)
            for file in chapters():
                Path(file).unlink()

            out = boot(CROSSINK_SIMULATOR_CHARGE_BOOT="crashed")
            if "Back to sleep" not in out or chapters():
                return "it laid books out after a crash"
            tries.write_bytes(bytes([1, 1]) + bytes(TRIES_BYTES - 2))
            boot(CROSSINK_SIMULATOR_CHARGE_BOOT="cable")
            tries.write_bytes(bytes([5, 0]) + bytes(TRIES_BYTES - 2))
            boot(CROSSINK_SIMULATOR_CHARGE_BOOT="cable")
            if chapters():
                return "it went on after a try that did not end, or after too many"

            tries.unlink()
            settings = (data / "crossink-settings.json").read_bytes()
            out = boot(CROSSINK_SIMULATOR_CHARGE_BOOT="cable")
            done = chapters()
            if "Back to sleep" not in out or len(done) != 4:
                return f"{len(done)} chapters of 4"
            if tries.read_bytes() != bytes([1, 0]) + bytes(TRIES_BYTES - 2):
                return "the try was not closed"
            if state.read_bytes() != before or (data / "crossink-settings.json").read_bytes() != settings:
                return "the reader's state or settings changed"
            if "plugged in asleep, done" not in (data / "charge-layout-log.txt").read_text():
                return "no line in the log"

            boot(CROSSPOINT_SIM_WAKE_REASON="power", CROSSPOINT_SIM_INPUT_SCRIPT="5000:QUIT")
            if chapters() != done:
                return "the reader laid the chapters out again"
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            return str(error)
    return None


def write_nested_contents_book(target: Path) -> None:
    """Six short chapters whose table of contents has two levels (TocFoldingSmokeTest.cpp), over the copied fixture."""
    parts = [("Foreword", []), ("Part 1", ["Chapter 1.1", "Chapter 1.2"]), ("Part 2", ["Chapter 2.1"])]
    titles = [title for part, chapters in parts for title in (part, *chapters)]
    link = lambda title: f'<a href="c{titles.index(title)}.xhtml">{title}</a>'
    nested = lambda chapters: f"<ol>{''.join(f'<li>{link(c)}</li>' for c in chapters)}</ol>" if chapters else ""
    contents = "".join(f"<li>{link(part)}{nested(chapters)}</li>" for part, chapters in parts)
    names = [f"c{i}" for i in range(len(titles))]
    with zipfile.ZipFile(target, "w", zipfile.ZIP_DEFLATED) as book:
        book.writestr("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
        book.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" '
                      'xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile '
                      'full-path="c.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
        book.writestr("c.opf", '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" '
                      'unique-identifier="i"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
                      '<dc:identifier id="i">nested-contents</dc:identifier><dc:title>Nested Contents</dc:title>'
                      '<dc:language>en</dc:language></metadata><manifest>'
                      '<item id="n" href="n.xhtml" media-type="application/xhtml+xml" properties="nav"/>'
                      + "".join(f'<item id="{n}" href="{n}.xhtml" media-type="application/xhtml+xml"/>' for n in names)
                      + '</manifest><spine>' + "".join(f'<itemref idref="{n}"/>' for n in names)
                      + '</spine></package>')
        book.writestr("n.xhtml", '<html xmlns="http://www.w3.org/1999/xhtml" '
                      'xmlns:epub="http://www.idpf.org/2007/ops"><body><nav epub:type="toc"><ol>'
                      f'{contents}</ol></nav></body></html>')
        for name, title in zip(names, titles):
            book.writestr(f"{name}.xhtml", '<html xmlns="http://www.w3.org/1999/xhtml"><head><title>c</title></head>'
                          f"<body><h1>{title}</h1><p>Text of {title}.</p></body></html>")


def write_filename_font(target: Path) -> None:
    """DejaVu Sans with the ideographs the filename font route draws, as copies of its own letters."""
    source = (ROOT / "freeink-sdk/libs/book/FreeInkBook/test/fixtures/fonts/DejaVuSans.ttf").read_bytes()
    count = struct.unpack_from(">H", source, 4)[0]
    tables = {}
    for i in range(count):
        tag, _, offset, length = struct.unpack_from(">4sIII", source, 12 + 16 * i)
        tables[tag] = source[offset:offset + length]
    cmap = tables[b"cmap"]
    groups = []
    for i in range(struct.unpack_from(">H", cmap, 2)[0]):
        offset = struct.unpack_from(">I", cmap, 8 + 8 * i)[0]
        if struct.unpack_from(">H", cmap, offset)[0] == 12:
            groups = [struct.unpack_from(">III", cmap, offset + 16 + 12 * g)
                      for g in range(struct.unpack_from(">I", cmap, offset + 12)[0])]
    if not groups:
        raise ValueError("DejaVuSans.ttf has no format 12 cmap")
    letter = next(first + ord("A") - start for start, end, first in groups if start <= ord("A") <= end)
    groups = sorted(groups + [(ord(c), ord(c), letter + i) for i, c in enumerate("一丁日本語")])
    tables[b"cmap"] = (struct.pack(">HHHHI", 0, 1, 3, 10, 12)
                       + struct.pack(">HHIII", 12, 0, 16 + 12 * len(groups), 0, len(groups))
                       + b"".join(struct.pack(">III", *group) for group in groups))
    directory, body = source[:12], b""
    for tag, data in sorted(tables.items()):
        padded = data + bytes(-len(data) % 4)
        checksum = sum(struct.unpack(f">{len(padded) // 4}I", padded)) & 0xFFFFFFFF
        directory += struct.pack(">4sIII", tag, checksum, 12 + 16 * count + len(body), len(data))
        body += padded
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(directory + body)


def run_smoke(args: argparse.Namespace) -> int:
    book = Path(args.book).resolve()
    if not book.exists():
        print(f"Smoke test book not found: {book}", file=sys.stderr)
        return 2

    if args.build:
        build_simulator(args.env)

    program = program_path(args.env)
    if not program.exists():
        print(f"Simulator binary not found: {program}", file=sys.stderr)
        print(f"Run: pio run -e {args.env}", file=sys.stderr)
        return 2

    if args.charging_layout:
        fault = check_charge_boot(program, args)
        if fault is not None:
            print(f"Charger plugged in while asleep: {fault}", file=sys.stderr)
            return 2

    with tempfile.TemporaryDirectory(prefix="crossink-sim-smoke-") as temp_dir_name:
        temp_root = Path(temp_dir_name)
        simulator_book_path = prepare_fs(temp_root, book)
        if args.pokemon:
            prepare_pokemon_assets(temp_root)
        if args.lua_apps:
            prepare_lua_apps(temp_root)

        if args.custom_sleep_images:
            # Small square with black/white halves: Fit needs centered margins,
            # Crop must fill the viewport, and both must scale the source up.
            size = 80
            pixels = b"".join(bytes([0 if x < size // 2 else 255]) * 3 for x in range(size)) * size
            header = struct.pack("<2sIHHIIIIHHIIIIII", b"BM", 54 + len(pixels), 0, 0, 54, 40,
                                 size, size, 1, 24, 0, len(pixels), 0, 0, 0, 0)
            (temp_root / "fs_" / "sleep-test.bmp").write_bytes(header + pixels)
            (temp_root / "fs_" / "sleep-replacement.bmp").write_bytes(header + bytes(255 - b for b in pixels))
        if args.font_dir:
            shutil.copytree(Path(args.font_dir), temp_root / "fs_" / "fonts", dirs_exist_ok=True)
        env = build_smoke_environment(os.environ, args, temp_root / "fs_", simulator_book_path)
        if args.ruled_lines:
            env["CROSSINK_SIMULATOR_SMOKE_RULED_LINES"] = "1"
        if args.text_darkness:
            env["CROSSINK_SIMULATOR_SMOKE_TEXT_DARKNESS"] = "1"
        if args.touch_availability:
            env["CROSSINK_SIMULATOR_SMOKE_TOUCH_AVAILABILITY"] = "1"
        if args.sleep_screen_colors:
            env["CROSSINK_SIMULATOR_SMOKE_SLEEP_SCREEN_COLORS"] = "1"
        if args.sleep_screen_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.sleep_screen_captures).resolve())
        if args.custom_sleep_images:
            env["CROSSINK_SIMULATOR_SMOKE_CUSTOM_SLEEP_IMAGES"] = "1"
            if args.about_captures:
                env["CROSSINK_UPSTREAM_FEATURE_CAPTURES"] = str(Path(args.about_captures).resolve())
        if args.font_browser_return:
            env["CROSSINK_SIMULATOR_SMOKE_FONT_BROWSER_RETURN"] = "1"
            env["CROSSPOINT_SIM_SILENT_REBOOT_MAGIC"] = str(0xC1EAB007)
            env["CROSSPOINT_SIM_SILENT_REBOOT_TARGET"] = "7"  # Manage Fonts minimal boot
            env["CROSSPOINT_SIM_SILENT_REBOOT_PAYLOAD"] = "0"
            settings = temp_root / "fs_" / ".crosspoint" / "crossink-settings.json"
            settings.parent.mkdir(parents=True, exist_ok=True)
            settings.write_text(json.dumps({"sdFontFamilyName": args.font_family, "fontSize": 12}))
        if args.dictionary_hints:
            env["CROSSINK_SIMULATOR_SMOKE_DICTIONARY_HINTS"] = "1"
        if args.unicode_spaces:
            env["CROSSINK_SIMULATOR_SMOKE_UNICODE_SPACES"] = "1"
        if args.language_bundle:
            shutil.copy2(Path(args.language_bundle), temp_root / "fs_" / "xteink-pokemon-languages.zip")
            env["CROSSINK_LANGUAGE_FLASH"] = str(temp_root / "language-flash.bin")
            if args.language_bundle_preferred:
                settings = temp_root / "fs_" / ".crosspoint" / "crossink-settings.json"
                settings.parent.mkdir(parents=True, exist_ok=True)
                settings.write_text(json.dumps({"language": args.language_bundle_preferred}))
        factory_flash = None
        if args.factory_flash:
            factory_flash = temp_root / "language-flash.bin"
            factory_flash.write_bytes(b"\xa5" * 0x14000)
            env["CROSSINK_LANGUAGE_FLASH"] = str(factory_flash)
        if args.asset_downloads:
            env["CROSSINK_SIMULATOR_SMOKE_ASSET_DOWNLOADS"] = "1"
            env["CROSSINK_ASSET_SMOKE_STAGE"] = "0"
            env.pop("CROSSINK_ASSET_SMOKE_HYPHENATION_ONLY", None)
            env.pop("CROSSINK_ASSET_SMOKE_EXPECT_TRANSLATION_REJECTION", None)
            env.pop("CROSSINK_ASSET_SMOKE_EMPTY_CATALOG", None)
            env.pop("CROSSINK_ASSET_SMOKE_SAVE_FAILURE", None)
            if args.asset_save_failure:
                env["CROSSINK_ASSET_SMOKE_SAVE_FAILURE"] = "1"
            if args.asset_expect_translation_rejection:
                env["CROSSINK_ASSET_SMOKE_EXPECT_TRANSLATION_REJECTION"] = "1"
            env["CROSSINK_SIM_HTTP_MOCK_ROOT"] = str(prepare_asset_mock(temp_root, args.asset_snapshot, args.asset_hyphenation_only))
            if args.asset_empty_catalog:
                catalog_path = Path(env["CROSSINK_SIM_HTTP_MOCK_ROOT"]) / "hyphenation.json"
                catalog = json.loads(catalog_path.read_bytes())
                catalog["entries"] = []
                catalog_path.write_text(json.dumps(catalog, ensure_ascii=False, separators=(",", ":")))
                env["CROSSINK_ASSET_SMOKE_EMPTY_CATALOG"] = "1"
            env["CROSSPOINT_SIM_WIFI_NETWORKS"] = "asset-smoke:-40:open"
            env["CROSSINK_LANGUAGE_FLASH"] = str(temp_root / "language-flash.bin")
            if args.asset_hyphenation_only:
                env["CROSSINK_ASSET_SMOKE_HYPHENATION_ONLY"] = "1"
            if args.asset_captures:
                env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.asset_captures).resolve())
        if args.language_file:
            language_path = temp_root / "fs_" / ".crossink" / "languages" / "smoke.yaml"
            language_path.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(Path(args.language_file), language_path)
            env["CROSSINK_LANGUAGE_FLASH"] = str(temp_root / "language-flash.bin")
            installer_env = dict(env, CROSSINK_TEST_SD=str(temp_root / "fs_"))
            installed = subprocess.run(
                [str(Path(args.language_installer).resolve()), "install", "EN", "0",
                 "/.crossink/languages/smoke.yaml"],
                cwd=temp_root, env=installer_env, text=True, capture_output=True, check=True, timeout=30,
            )
            code, generation = installed.stdout.strip().split("|")
            settings = temp_root / "fs_" / ".crosspoint" / "crossink-settings.json"
            settings.parent.mkdir(parents=True, exist_ok=True)
            settings.write_text(
                json.dumps({"language": code, "languageCacheGeneration": int(generation)})
            )
        if args.hyphenation:
            from package_hyphenation import pack_bytes
            # Only the disposable fixture changes: exercise the reader's book
            # language independently of the selected interface language.
            target = temp_root / "fs_" / simulator_book_path.lstrip("/")
            updated = target.with_suffix(".hyphenation.epub")
            languages = 0
            with zipfile.ZipFile(target) as source, zipfile.ZipFile(updated, "w") as destination:
                for entry in source.infolist():
                    data = source.read(entry)
                    if entry.filename.endswith(".opf"):
                        data, found = re.subn(rb"(<dc:language[^>]*>).*?(</dc:language>)",
                                             rb"\g<1>de-DE\g<2>", data, flags=re.S)
                        languages += found
                    destination.writestr(entry, data)
            if not languages:
                raise ValueError("Hyphenation smoke fixture needs dc:language metadata")
            updated.replace(target)
            packs = temp_root / "fs_" / ".crossink" / "hyphenation"
            packs.mkdir(parents=True, exist_ok=True)
            data = pack_bytes("de")
            (packs / "hyph-de.cphyph").write_bytes(data)
            (packs / "hyph-fr.cphyph").write_bytes(data)  # mismatched header identity
            env["CROSSINK_SIMULATOR_SMOKE_HYPHENATION"] = "1"
            env["CROSSINK_HYPHENATION_SMOKE_UI"] = code if args.language_file else "EN"
        if args.hyphenation_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.hyphenation_captures).resolve())
        if args.filename_font_dir:
            shutil.copytree(Path(args.filename_font_dir), temp_root / "fs_" / ".crossink" / "languages" / "fonts", dirs_exist_ok=True)
        elif args.filename_font_family:
            write_filename_font(temp_root / "fs_" / ".crossink" / "languages" / "fonts" / args.filename_font_family /
                                f"{args.filename_font_family}-Regular.ttf")
        if args.filename_font_family:
            env["CROSSINK_SIMULATOR_SMOKE_FILENAME_FONT"] = args.filename_font_family
        if args.filename_font_error_family:
            env["CROSSINK_SIMULATOR_SMOKE_FILENAME_FONT_ERROR"] = args.filename_font_error_family
        if args.filename_font_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.filename_font_captures).resolve())
        if args.screen_calibration:
            env["CROSSINK_SIMULATOR_SMOKE_CALIBRATION"] = "1"
            env["CROSSINK_CALIBRATION_PATH"] = str(temp_root / "device-calibration.nvs")
        if args.status_bar_lifecycle:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_LIFECYCLE"] = "1"
        if args.chapter_percentage:
            env["CROSSINK_SIMULATOR_SMOKE_CHAPTER_PERCENTAGE"] = "1"
        if args.centered_status_bar:
            env["CROSSINK_SIMULATOR_SMOKE_CENTERED_STATUS_BAR"] = "1"
        if args.status_bar_feature:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_FEATURE"] = "1"
        if args.status_bar_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.status_bar_captures).resolve())
        if args.clipping_selection:
            env["CROSSINK_SIMULATOR_SMOKE_CLIPPING_SELECTION"] = "1"
        if args.dictionary or args.clipping_selection:
            dictionary = temp_root / "fs_" / "dictionary-smoke"
            dictionary.mkdir()
            words = sorted(["accord", "aime", "après", "d'accord", "est", "histoire", "inspecteur", "école"])
            index = bytearray()
            definitions = bytearray()
            for word in words:
                definition = f"Definition of {word}".encode()
                index.extend(word.encode() + b"\0" + struct.pack(">II", len(definitions), len(definition)))
                definitions.extend(definition)
            (dictionary / "dict.idx").write_bytes(index)
            if args.dictionary_dictzip:
                (dictionary / "dict.dict.dz").write_bytes(dictzip_bytes(definitions))
            else:
                (dictionary / "dict.dict").write_bytes(definitions)
            (dictionary / "dict.ifo").write_text(
                "StarDict's dict ifo file\nversion=2.4.2\nbookname=French smoke\n"
                f"wordcount={len(words)}\nidxfilesize={len(index)}\nsametypesequence=m\n"
            )
            if args.clipping_selection:
                fallback = temp_root / "fs_" / "Fallback"
                fallback.mkdir()
                definition = b"Definition from the fallback dictionary."
                (fallback / "dict.dict").write_bytes(definition)
                (fallback / "dict.idx").write_bytes(b"the\0" + struct.pack(">II", 0, len(definition)))
                (fallback / "dict.syn").write_bytes(b"bottom\0" + struct.pack(">I", 0))
                (fallback / "dict.ifo").write_text("StarDict's dict ifo file\nsametypesequence=m\n")
            if args.dictionary and not args.clipping_selection:
                env["CROSSINK_SIMULATOR_SMOKE_DICTIONARY"] = "1"
        if args.dictionary_dictzip:
            env["CROSSINK_SIMULATOR_SMOKE_DICTZIP"] = "1"
            compressed_dictionary = temp_root / "fs_" / ".dictionaries" / "Dictzip"
            compressed_dictionary.mkdir(parents=True)
            definitions = b"Dictionary power button paging keeps this definition readable.\n" * 60
            (compressed_dictionary / "dict.dict.dz").write_bytes(dictzip_bytes(definitions))
            (compressed_dictionary / "dict.idx").write_bytes(b"Paging\0" + struct.pack(">II", 0, len(definitions)))
            (compressed_dictionary / "dict.ifo").write_text("StarDict's dict ifo file\nsametypesequence=m\n")
        if args.dictionary_paging:
            env["CROSSINK_SIMULATOR_SMOKE_DICTIONARY_PAGING"] = "1"
        if args.font_dir and args.font_family:
            env["CROSSINK_SIMULATOR_SMOKE_ISOLATED_FONTS"] = "1"
        if args.font_family:
            env["CROSSINK_SIMULATOR_SMOKE_FONT_FAMILY"] = args.font_family
        if args.reader_font_layout:
            env["CROSSINK_SIMULATOR_SMOKE_READER_FONT_LAYOUT"] = "1"
        if args.font_cache_identity:
            env["CROSSINK_SIMULATOR_SMOKE_FONT_CACHE_IDENTITY"] = "1"
        if args.c3_font_sizes:
            env["CROSSINK_SIMULATOR_SMOKE_C3_FONT_SIZES"] = "1"
        if args.cpfont_heading_sizes:
            env["CROSSINK_SIMULATOR_SMOKE_CPFONT_HEADINGS"] = "1"
        if args.font_size_book:
            env["CROSSINK_SIMULATOR_SMOKE_FONT_SIZE_BOOK"] = "1"
            env["CROSSINK_SIMULATOR_SMOKE_FONT_SIZE_INITIAL"] = args.font_size_initial
        if args.gesture_shortcuts:
            env["CROSSINK_SIMULATOR_SMOKE_GESTURE_SHORTCUTS"] = "1"
        if args.font_recovery:
            env["CROSSINK_SIMULATOR_SMOKE_FONT_RECOVERY"] = "1"
        if args.wifi_transmit_power:
            env["CROSSINK_SIMULATOR_SMOKE_WIFI_POWER"] = "1"
        if args.image_display:
            env["CROSSINK_SIMULATOR_SMOKE_IMAGE_DISPLAY"] = "1"
        if args.tilt_settings:
            env["CROSSINK_SIMULATOR_SMOKE_TILT_SETTINGS"] = "1"
        if args.receive_folder:
            env["CROSSINK_SIMULATOR_SMOKE_RECEIVE_FOLDER"] = "1"
        if args.receive_folder_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.receive_folder_captures).resolve())
        env["CROSSINK_SIMULATOR_SMOKE_BOOK"] = simulator_book_path
        env["CROSSINK_SIMULATOR_SMOKE_PAGE_TURNS"] = str(args.page_turns)
        if args.context_menu_sync_return:
            env["CROSSINK_SIMULATOR_SMOKE_CONTEXT_MENU_SYNC_RETURN"] = args.context_menu_sync_return
            env["CROSSINK_SIMULATOR_SMOKE_FILE_BROWSER_SYNC_RETURN"] = "1"
        if args.file_browser_sync_return:
            env["CROSSINK_SIMULATOR_SMOKE_FILE_BROWSER_SYNC_RETURN"] = "1"
        if args.reader_top_drawer:
            env["CROSSINK_SIMULATOR_SMOKE_READER_TOP_DRAWER"] = "1"
        if args.frontlight_sync:
            env["CROSSINK_SIMULATOR_SMOKE_FRONTLIGHT_SYNC"] = "1"
        if args.frontlight_layout:
            env["CROSSINK_SIMULATOR_SMOKE_FRONTLIGHT_LAYOUT"] = "1"
        if args.frontlight_captures:
            capture_dir = Path(args.frontlight_captures).resolve()
            capture_dir.mkdir(parents=True, exist_ok=True)
            env["CROSSINK_SIMULATOR_SMOKE_FRONTLIGHT_CAPTURES"] = str(capture_dir)
        if args.opds_catalog:
            env["CROSSINK_SIMULATOR_SMOKE_OPDS_CATALOG"] = "1"
        if args.support_export:
            env["CROSSINK_SIMULATOR_SMOKE_SUPPORT_EXPORT"] = "1"
        if args.page_ahead:
            env["CROSSINK_SIMULATOR_SMOKE_PAGE_AHEAD"] = "1"
            write_long_chapter_book(temp_root / "fs_" / simulator_book_path.lstrip("/"))
        if args.charging_layout:
            env["CROSSINK_SIMULATOR_SMOKE_CHARGING_LAYOUT"] = "1"
            write_long_chapter_book(temp_root / "fs_" / simulator_book_path.lstrip("/"), chapters=4)
        if args.toc_folding:
            env["CROSSINK_SIMULATOR_SMOKE_TOC_FOLDING"] = "1"
            write_nested_contents_book(temp_root / "fs_" / simulator_book_path.lstrip("/"))
        if args.bluetooth_typing:
            env["CROSSINK_SIMULATOR_SMOKE_BLUETOOTH_TYPING"] = "1"
        if args.voice_recorder:
            env["CROSSINK_SIMULATOR_SMOKE_VOICE_RECORDER"] = "1"
            env["CROSSINK_SIM_REC_STALL_MS"] = "2000"
            env["CROSSINK_SIM_AUDIO_OPEN_MS"] = "1500"
        if args.file_moves:
            env["CROSSINK_SIMULATOR_SMOKE_FILE_MOVES"] = "1"
            with socket.socket() as probe:
                probe.bind(("127.0.0.1", 0))
                env["CROSSPOINT_SIM_HTTP_PORT"] = str(probe.getsockname()[1])
        if args.bookmarks:
            env["CROSSINK_SIMULATOR_SMOKE_BOOKMARKS"] = "1"
        if args.clipping_metadata:
            env["CROSSINK_SIMULATOR_SMOKE_CLIPPING_METADATA"] = "1"
        if args.about:
            env["CROSSINK_SIMULATOR_SMOKE_ABOUT"] = "1"
        if args.release_notes:
            env["CROSSINK_SIMULATOR_SMOKE_RELEASE_NOTES"] = "1"
        if args.about_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.about_captures).resolve())
        if args.sync_server_captures:
            env["CROSSINK_SIMULATOR_SMOKE_STATUS_BAR_CAPTURES"] = str(Path(args.sync_server_captures).resolve())
            env["CROSSINK_SIMULATOR_SMOKE_SYNC_SERVER_CAPTURES"] = "1"
        if args.settings_back:
            env["CROSSINK_SIMULATOR_SMOKE_SETTINGS_BACK"] = "1"
        if args.interval_layout:
            env["CROSSINK_SIMULATOR_SMOKE_INTERVAL_LAYOUT"] = "1"
        if args.menu_orientation:
            env["CROSSINK_SIMULATOR_SMOKE_MENU_ORIENTATION"] = "1"
        if args.home_swipe:
            env["CROSSINK_SIMULATOR_SMOKE_HOME_SWIPE"] = "1"

        print(f"Running simulator smoke test with isolated fs_: {temp_root / 'fs_'}", flush=True)
        proc = subprocess.run(
            [str(program)],
            cwd=temp_root,
            env=env,
            text=True,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            timeout=args.timeout if args.timeout is not None else (300 if args.asset_downloads or args.frontlight_layout else 180 if args.about or args.support_export or args.filename_font_family else 120),
        )

        if factory_flash and factory_flash.read_bytes() != b"\xa5" * 0x14000:
            raise AssertionError("Factory partition was modified")

    print(proc.stdout, end="")

    if args.language_bundle and "[LANGBUNDLE] Installed " not in proc.stdout.replace("[INF] ", ""):
        print("The language bundle was not installed", file=sys.stderr)
        return 2

    if proc.returncode != 0:
        print(f"Simulator smoke test failed with exit code {proc.returncode}", file=sys.stderr)
        return proc.returncode

    if args.language_file and f"Mapped {code} " not in proc.stdout:
        print(f"Simulator did not boot with cached language {code}", file=sys.stderr)
        return 2

    for pattern in CRASH_PATTERNS:
        if pattern in proc.stdout:
            print(f"Simulator smoke test output contained crash pattern: {pattern}", file=sys.stderr)
            return 2

    if args.pokemon:
        pokemon_error = pokemon_smoke_output_error(proc.stdout)
        if pokemon_error is not None:
            print(f"Pokemon smoke test failed: {pokemon_error}", file=sys.stderr)
            return 2

    if args.lua_apps:
        lua_error = lua_smoke_output_error(proc.stdout)
        if lua_error is not None:
            print(f"Lua apps smoke test failed: {lua_error}", file=sys.stderr)
            return 2

    if "Simulator smoke test passed" not in proc.stdout:
        print("Simulator smoke test did not print its success marker", file=sys.stderr)
        return 2

    if args.text_darkness and "Simulator smoke test passed: text darkness" not in proc.stdout:
        print("Simulator did not complete text darkness checks", file=sys.stderr)
        return 2

    if args.page_ahead and "Simulator smoke test passed: page ahead" not in proc.stdout:
        print("Simulator did not complete the page ahead checks", file=sys.stderr)
        return 2

    if args.charging_layout and "Simulator smoke test passed: charging layout" not in proc.stdout:
        print("Simulator did not complete the charging layout checks", file=sys.stderr)
        return 2

    if args.toc_folding and "Simulator smoke test passed: contents folding" not in proc.stdout:
        print("Simulator did not complete the contents folding checks", file=sys.stderr)
        return 2

    if args.bluetooth_typing and "Simulator smoke test passed: bluetooth typing" not in proc.stdout:
        print("Simulator did not complete the Bluetooth typing checks", file=sys.stderr)
        return 2

    if args.voice_recorder and "Simulator smoke test passed: voice recorder" not in proc.stdout:
        print("Simulator did not complete the voice recorder checks", file=sys.stderr)
        return 2

    if args.file_moves and "Simulator smoke test passed: file moves" not in proc.stdout:
        print("Simulator did not complete the file move checks", file=sys.stderr)
        return 2

    if args.bookmarks and "Simulator smoke test passed: bookmarks" not in proc.stdout:
        print("Simulator did not complete bookmark checks", file=sys.stderr)
        return 2

    if args.wifi_transmit_power and "Simulator smoke test passed: Wi-Fi transmit power" not in proc.stdout:
        print("Simulator did not complete Wi-Fi transmit-power checks", file=sys.stderr)
        return 2

    if args.settings_back and "Simulator smoke test passed: settings back zones" not in proc.stdout:
        print("Simulator did not complete the Settings back-zone checks", file=sys.stderr)
        return 2

    if args.interval_layout and "Simulator smoke test passed: interval layout" not in proc.stdout:
        print("Simulator did not complete the interval layout checks", file=sys.stderr)
        return 2

    if args.menu_orientation and "Simulator smoke test passed: menu orientation" not in proc.stdout:
        print("Simulator did not complete the menu orientation checks", file=sys.stderr)
        return 2

    if args.release_notes and "Simulator smoke test passed: release notes" not in proc.stdout:
        print("Simulator did not complete the release notes checks", file=sys.stderr)
        return 2

    if args.clipping_metadata and "Simulator smoke test passed: clipping metadata" not in proc.stdout:
        print("Simulator did not complete clipping metadata checks", file=sys.stderr)
        return 2

    if args.clipping_selection and "Simulator smoke test passed: touch clipping actions" not in proc.stdout:
        print("Simulator did not complete the touch clipping checks", file=sys.stderr)
        return 2

    asset_marker = ("Simulator smoke test passed: empty catalog" if args.asset_empty_catalog else
                    "Simulator smoke test passed: language save failure" if args.asset_save_failure else
                    "Simulator smoke test passed: asset downloads")
    if args.asset_downloads and asset_marker not in proc.stdout:
        print("Simulator did not complete asset download integration checks", file=sys.stderr)
        return 2

    if args.asset_expect_translation_rejection and "obsolete translation catalog rejected" not in proc.stdout:
        print("Simulator did not reject the obsolete translation contract", file=sys.stderr)
        return 2

    if args.font_recovery and "Simulator smoke test passed: font recovery" not in proc.stdout:
        print("Simulator did not complete the font recovery checks", file=sys.stderr)
        return 2

    if args.c3_font_sizes and "Simulator smoke test passed: bitmap font sizes" not in proc.stdout:
        print("Simulator did not complete the bitmap font-size checks", file=sys.stderr)
        return 2

    if args.cpfont_heading_sizes and "Publisher cpfont headings: sizes, layout, reload, dictionary and resize passed" not in proc.stdout:
        print("Simulator did not complete the publisher cpfont heading checks", file=sys.stderr)
        return 2

    if args.reader_font_layout and "Simulator smoke test passed: reader font layout" not in proc.stdout:
        print("Simulator did not complete the Reader Font layout checks", file=sys.stderr)
        return 2

    if args.font_browser_return and "Simulator smoke test passed: font browser return" not in proc.stdout:
        print("Simulator did not complete the font browser return checks", file=sys.stderr)
        return 2

    if args.font_cache_identity and "Simulator smoke test passed: font cache identity" not in proc.stdout:
        print("Simulator did not complete font cache identity checks", file=sys.stderr)
        return 2

    if args.font_family and not args.c3_font_sizes and not args.reader_font_layout and not args.font_browser_return and not args.font_cache_identity:
        tab_change = proc.stdout.find("Reader Menu tab changed after TTF Native selection")
        reader_return = proc.stdout.find("Reader restored after TTF Native selection", tab_change)
        if tab_change < 0 or reader_return < 0 or "Loading file:" not in proc.stdout[tab_change:reader_return]:
            print("Reader did not reload its page after changing TTF options and switching tabs", file=sys.stderr)
            return 2

    return 0


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--touch-availability", action="store_true", help="Check Home redraws after delayed touch startup and hardware loss")
    parser.add_argument("--sleep-screen-colors", action="store_true", help="Check retained sleep screen colors, Dark Mode preference and default fallback")
    parser.add_argument("--sleep-screen-captures", help="Directory for Page Overlay display-color captures (PGM)")
    parser.add_argument("--custom-sleep-images", action="store_true", help="Check custom BMP Fit/Crop, orientation and cached redraws; captures via --about-captures")
    parser.add_argument("--dictionary-hints", action="store_true", help="Check dictionary hints preserve surrounding book pixels and clear old labels")
    parser.add_argument("--unicode-spaces", action="store_true", help="Check native Unicode spacing metrics and blank normal, rotated and scaled rendering")
    parser.add_argument("--factory-flash", action="store_true",
                        help="Use the reported 80 KiB factory partition; verify it remains unchanged (S3 profiles)")
    parser.add_argument("--book", default=str(DEFAULT_BOOK), help="EPUB fixture to copy into the isolated simulator fs_")
    parser.add_argument("--env", choices=("pokemon-simulator-X3", "pokemon-x4-pro-simulator", "pokemon-metalio-plus-simulator"), default="pokemon-simulator-X3",
                        help="PlatformIO simulator environment to build and run")
    parser.add_argument("--status-bar-lifecycle", action="store_true", help="Exercise reader settings return and reflow")
    parser.add_argument("--wifi-transmit-power", action="store_true", help="Check Wi-Fi power defaults, device picker and persistence")
    parser.add_argument("--image-display", action="store_true", help="Check combined image choices and saved preference compatibility")
    parser.add_argument("--tilt-settings", action="store_true", help="Check tilt preference visibility, device editing and persistence")
    parser.add_argument("--chapter-percentage", action="store_true", help="Check chapter percentage slot selection, removal, reload and rendered formats")
    parser.add_argument("--centered-status-bar", action="store_true", help="Check Center Status Bar and Separator rows, popups and persistence")
    parser.add_argument("--status-bar-feature", action="store_true", help="Check status bar visibility, independent sizes, disk reload and rendered theme/orientation matrix")
    parser.add_argument("--screen-calibration", action="store_true", help="Check screen calibration button/touch editing, save, cancel, reset and rotations")
    parser.add_argument("--receive-folder", action="store_true", help="Check receive folder selection, navigation and cancellation")
    parser.add_argument("--receive-folder-captures", help="Directory for receive folder picker framebuffer captures (PGM)")
    parser.add_argument("--status-bar-captures", help="Directory for status bar feature framebuffer captures (PGM)")
    parser.add_argument("--language-file", help="SD language YAML installed before boot for localized smoke checks")
    parser.add_argument("--language-installer", help="Native I18nIntegrationTool built from the same source (required with --language-file)")
    parser.add_argument("--asset-downloads", action="store_true", help="Check mocked online catalog/download/explicit activation across minimal-boot reboots (requires test-only .invalid compiled endpoint)")
    parser.add_argument("--asset-snapshot", help="Producer snapshot directory or snapshot.json copied read-only into disposable HTTP fixtures")
    parser.add_argument("--asset-hyphenation-only", action="store_true", help="Run first-phase hyphenation without requiring a matching translation contract")
    parser.add_argument("--asset-expect-translation-rejection", action="store_true", help="Require supplied obsolete translation catalog to be rejected after hyphenation succeeds")
    parser.add_argument("--asset-empty-catalog", action="store_true", help="Verify a valid empty catalog exits without a transfer or network-error retry")
    parser.add_argument("--asset-save-failure", action="store_true", help="Force settings publication failure after language preparation and verify explicit recovery restart")
    parser.add_argument("--asset-captures", help="Directory for asset-download framebuffer captures (PGM)")
    parser.add_argument("--hyphenation", action="store_true", help="Check SD pack management, pinned flash banks, restart activation and deletion")
    parser.add_argument("--hyphenation-captures", help="Directory for hyphenation manager framebuffer captures (PGM)")
    parser.add_argument("--clipping-selection", action="store_true", help="Check floating text actions, selection handles, dismissal and saving")
    parser.add_argument("--dictionary", action="store_true", help="Check French contractions and exact dictionary matches")
    parser.add_argument("--dictionary-dictzip", action="store_true", help="Use dictzip fixtures with dictionary lookup/paging checks")
    parser.add_argument("--dictionary-paging", action="store_true", help="Check power-button dictionary page turns")
    parser.add_argument("--gesture-shortcuts", action="store_true", help="Check page gesture and front-button shortcut migrations, input, catalogs and UI")
    parser.add_argument("--c3-font-sizes", "--bitmap-font-sizes", dest="c3_font_sizes", action="store_true", help="Check bitmap font sizes, inline layout, page cache, selection and SD reload")
    parser.add_argument("--font-cache-identity", action="store_true", help="Check equivalent bitmap size hints preserve fonts and cached pages (requires a cpfont family with 14/17/21pt files)")
    parser.add_argument("--cpfont-heading-sizes", action="store_true", help="Check publisher heading targets with an 8-20pt cpfont family (requires --c3-font-sizes, --font-dir and --font-family)")
    parser.add_argument("--font-size-book", action="store_true", help="Also render every page of --book with C3 fonts, checking its opening drop cap")
    parser.add_argument("--font-size-initial", default="R", help="Expected drop-cap text in --font-size-book (default: R)")
    parser.add_argument("--font-dir", help="Font fixtures copied into isolated /fonts")
    parser.add_argument("--filename-font-dir", help="TTF family fixtures copied into /.crossink/languages/fonts")
    parser.add_argument("--filename-font-family", help="Check filename font picker, mixed glyphs and storage lifecycle (S3); without --filename-font-dir the family is made from DejaVu Sans")
    parser.add_argument("--filename-font-error-family", help="Family that must remain visible with a load error and preserve the previous choice")
    parser.add_argument("--filename-font-captures", help="Directory for filename font framebuffer captures (PGM)")
    parser.add_argument("--ruled-lines", action="store_true", help="Check line shades on the same EPUB or TXT page; captures via --about-captures")
    parser.add_argument("--text-darkness", action="store_true", help="Check text darkness persistence, reader menu and bitmap/TTF shading (S3); captures via --about-captures")
    parser.add_argument("--font-recovery", action="store_true", help="Check reader selection recovery after font catalog memory pressure")
    parser.add_argument("--font-browser-return", action="store_true", help="Check SD font lookup and book rendering after leaving a minimal-network font browser boot")
    parser.add_argument("--font-family", help="Exercise custom-font size and dictionary lifecycle")
    parser.add_argument("--reader-font-layout", action="store_true", help="Check Reader Font row bounds, scrolling and TTF touch navigation across orientations and UI sizes (X4 Pro; requires --font-dir and --font-family)")
    parser.add_argument("--timeout", type=int, help="Seconds before the simulator run is treated as hung (default: 120; 180 for about, support export or filename fonts; 300 for frontlight layout or asset downloads)")
    parser.add_argument("--page-turns", type=int, default=2, help="Number of EPUB page-forward taps to run")
    parser.add_argument("--language-bundle", help="Put this language bundle on the SD card; the boot must unpack it")
    parser.add_argument("--language-bundle-preferred", help="Saved language code the bundle must install by itself")
    parser.add_argument("--pokemon", action="store_true", help="Run the Pokemon onboarding and collection smoke route")
    parser.add_argument("--home-navigation", action="store_true",
                        help="Exercise Home navigation through the Pokemon row to Settings")
    parser.add_argument("--lua-apps", action="store_true",
                        help="Run the Lua Applications route with the test/lua_apps smoke app")
    parser.add_argument("--landscape", action="store_true", help="Run the Pokemon route in landscape orientation")
    parser.add_argument("--context-menu-sync-return", choices=["file-browser", "library", "library-tab"], help="Check context-menu sync return across network reboots (touch profiles): from Folders, the Library's search screen or the Library tab")
    parser.add_argument("--file-browser-sync-return", action="store_true", help="Check browser sync return across network reboots (touch profiles)")
    parser.add_argument("--reader-top-drawer", action="store_true", help="Check capability-based reader top drawer, details/light controls, dismissal, bottom menu and Home action")
    parser.add_argument("--frontlight-sync", action="store_true", help="Check frontlight sync outside the reader with stats enabled and disabled (X4 Pro)")
    parser.add_argument("--frontlight-layout", action="store_true", help="Check frontlight drawer bounds, handle swipes/taps, reader return and explicit Home across scales, orientations and themes (X4 Pro)")
    parser.add_argument("--frontlight-captures", help="Directory for frontlight layout framebuffer captures (PGM)")
    parser.add_argument("--opds-catalog", action="store_true", help="Check OPDS catalog release and download return flows")
    parser.add_argument("--support-export", action="store_true", help="Check support export privacy, scopes, cancellation and failure preservation")
    parser.add_argument("--charging-layout", action="store_true", help="Check books laid out while asleep on a charger: stops, finishes, keeps settings, and the reader takes the chapters; the same for a charger plugged in while asleep")
    parser.add_argument("--toc-folding", action="store_true", help="Check folding a table of contents of two levels with the keys: what a hold does, the chapter opened, and what is kept")
    parser.add_argument("--bluetooth-typing", action="store_true", help="Check that a Bluetooth keyboard types in the text entry screen and nowhere else")
    parser.add_argument("--voice-recorder", action="store_true", help="Check the voice recorder on a card that stalls: repair, a whole recording, playback, delete, leaving the screen (Metalio Plus)")
    parser.add_argument("--file-moves", action="store_true", help="Check that reading data follows a book moved from the web page or over WebDAV")
    parser.add_argument("--page-ahead", action="store_true", help="Check turns to a page drawn ahead: the same planes and pages, dropped by changes, stopped by keys, idle afterwards (readers with PSRAM)")
    parser.add_argument("--bookmarks", action="store_true", help="Check long bookmark lists from Home and the reader, scrolling, deletion and jumps; captures via --about-captures")
    parser.add_argument("--clipping-metadata", action="store_true", help="Check finished-book metadata migration, blank saved-book recovery and filename fallback; captures via --about-captures")
    parser.add_argument("--about", action="store_true", help="Check About navigation, paging and read-only snapshots across scales/orientations")
    parser.add_argument("--release-notes", action="store_true", help="Check the one-time What's New screen (Download, Update, touch Later vs swipe, landscape hints) and the Settings Release Notes entry; captures via --about-captures")
    parser.add_argument("--about-captures", help="Directory for About framebuffer captures (PGM)")
    parser.add_argument("--sync-server-captures", help="Directory for Sync Server settings captures (PGM)")
    parser.add_argument("--settings-back", action="store_true", help="Check consistent back headers, tap targets and navigation across screens, themes, orientations and sizes (touch profiles)")
    parser.add_argument("--interval-layout", action="store_true", help="Check interval picker spacing and touch targets in all rotations and UI scales; captures via --about-captures")
    parser.add_argument("--menu-orientation", action="store_true", help="Check physical menu labels/actions in all rotations independently of reader preferences; captures via --about-captures")
    parser.add_argument("--home-swipe", action="store_true", help="Check bottom-edge Home swipes, ordinary list swipes, and reader menu gestures on touch devices")
    parser.add_argument("--no-build", dest="build", action="store_false", help="Run the existing simulator binary")
    parser.add_argument("--window", dest="headless", action="store_false", help="Show the SDL window instead of using dummy video")
    parser.set_defaults(build=True, headless=True)
    args = parser.parse_args()
    if args.landscape and not args.pokemon:
        parser.error("--landscape requires --pokemon")
    if args.pokemon and args.env not in ("pokemon-simulator-X3", "pokemon-x4-pro-simulator"):
        parser.error("--pokemon requires --env pokemon-simulator-X3 or pokemon-x4-pro-simulator")
    if args.lua_apps and args.pokemon:
        parser.error("--lua-apps and --pokemon are separate routes; run them one at a time")
    if args.lua_apps and args.env not in ("pokemon-simulator-X3", "pokemon-x4-pro-simulator"):
        parser.error("--lua-apps requires --env pokemon-simulator-X3 or pokemon-x4-pro-simulator")
    if args.voice_recorder and args.env != "pokemon-metalio-plus-simulator":
        parser.error("--voice-recorder requires --env pokemon-metalio-plus-simulator")
    if args.home_navigation and args.env != "pokemon-simulator-X3":
        parser.error("--home-navigation requires --env pokemon-simulator-X3")
    if args.touch_availability and args.env != "pokemon-x4-pro-simulator":
        parser.error("--touch-availability requires a touch simulator")
    if args.settings_back and args.env != "pokemon-x4-pro-simulator":
        parser.error("--settings-back requires a touch simulator profile")
    if args.home_swipe and args.env != "pokemon-x4-pro-simulator":
        parser.error("--home-swipe requires --env pokemon-x4-pro-simulator")
    if (args.context_menu_sync_return or args.file_browser_sync_return) and args.env != "pokemon-x4-pro-simulator":
        parser.error("the sync return routes require --env pokemon-x4-pro-simulator")
    if args.page_ahead and args.env == "pokemon-simulator-X3":
        parser.error("--page-ahead requires a simulator of a reader with PSRAM (X4 Pro, Metalio Plus)")
    if args.filename_font_family and args.env != "pokemon-x4-pro-simulator":
        parser.error("--filename-font-family requires --env pokemon-x4-pro-simulator")
    if (args.filename_font_dir or args.filename_font_error_family or args.filename_font_captures) and not args.filename_font_family:
        parser.error("the filename font options require --filename-font-family")
    if args.font_browser_return and (not args.font_dir or not args.font_family):
        parser.error("--font-browser-return requires --font-dir and --font-family")
    if args.reader_font_layout and (args.env != "pokemon-x4-pro-simulator" or not args.font_dir or not args.font_family):
        parser.error("--reader-font-layout requires --env pokemon-x4-pro-simulator, --font-dir and --font-family")
    if (args.asset_snapshot or args.asset_hyphenation_only or args.asset_captures or args.asset_expect_translation_rejection or args.asset_empty_catalog or args.asset_save_failure) and not args.asset_downloads:
        parser.error("asset fixture/capture options require --asset-downloads")
    if args.asset_expect_translation_rejection and (args.asset_hyphenation_only or not args.asset_snapshot):
        parser.error("--asset-expect-translation-rejection requires a snapshot and the translation stage")
    if args.asset_empty_catalog and (args.asset_expect_translation_rejection or args.asset_hyphenation_only):
        parser.error("--asset-empty-catalog is a separate scenario")
    if args.asset_save_failure and (args.asset_expect_translation_rejection or args.asset_hyphenation_only or args.asset_empty_catalog):
        parser.error("--asset-save-failure requires a successful translation stage")
    if args.asset_downloads and args.hyphenation:
        parser.error("--asset-downloads and --hyphenation are separate smoke scenarios")
    if args.c3_font_sizes and args.env != "pokemon-simulator-X3" and not (args.font_dir and args.font_family):
        parser.error("--bitmap-font-sizes on S3 requires --font-dir and --font-family with cpfont fixtures")
    if args.cpfont_heading_sizes and not (args.c3_font_sizes and args.font_dir and args.font_family):
        parser.error("--cpfont-heading-sizes requires --c3-font-sizes, --font-dir and --font-family")
    if args.font_cache_identity and not (args.font_dir and args.font_family):
        parser.error("--font-cache-identity requires --font-dir and --font-family with 14/17/21pt cpfonts")
    if args.font_size_book and not args.c3_font_sizes:
        parser.error("--font-size-book requires --c3-font-sizes")
    if args.language_file and not args.language_installer:
        parser.error("--language-file requires --language-installer")
    return args


def main() -> int:
    return run_smoke(parse_args())


if __name__ == "__main__":
    raise SystemExit(main())
