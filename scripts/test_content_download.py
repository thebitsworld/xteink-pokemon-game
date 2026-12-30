#!/usr/bin/env python3
"""Download dictionaries and voices (PLAN 124) in a simulator from a fake server on 127.0.0.1, card by card.

    python3 scripts/test_content_download.py --program .pio/build/pokemon-simulator-X3/program [--only partial] [--keep DIR]

Each case starts with a new card, opens the download screen as the restart would, joins the simulated Wi-Fi, chooses
the first pack and checks what is on the card afterwards.
"""
from __future__ import annotations

import argparse
import contextlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import build_wiktionary_dictionary as builder  # noqa: E402
import generate_content_manifest as manifest  # noqa: E402

DICTIONARY = {"id": "Anh-Viet", "folder": "en-vi", "name": "Anh - Việt (Wiktionary)", "license": "CC BY-SA 4.0",
              "source": "vi.wiktionary.org"}
VOICES = [
    {"id": "vi-en-s", "name": "Tiếng Việt + English (S)", "license": "Apache-2.0", "source": "vtts",
     "files": ["one.vtts", "lex_en.bin", "LICENSE-vtts.txt"]},
    {"id": "en-s", "name": "English (S)", "license": "Apache-2.0", "source": "vtts",
     "files": ["two.vtts", "lex_en.bin", "LICENSE-vtts.txt"]},
]
FOLDER = "dictionaries/Anh-Viet"


class Server(ThreadingHTTPServer):
    def __init__(self, files: Path, fault: str = "") -> None:
        super().__init__(("127.0.0.1", 0), Handler)
        self.files, self.fault, self.requests = files, fault, []
        threading.Thread(target=self.serve_forever, daemon=True).start()


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        name, wanted = self.path.lstrip("/"), self.headers.get("Range")
        self.server.requests.append((name, wanted))
        path = self.server.files / name
        fault = self.server.fault
        if fault == "slow" and not name.endswith(".json"):
            time.sleep(1.5)
        if fault == "missing" or not path.is_file():
            self.send_error(404)
            return
        data = path.read_bytes()
        if fault == "corrupt" and name.endswith(".idx"):
            data = b"?" + data[1:]
        start = int(wanted.split("=")[1].rstrip("-")) if wanted else 0
        if start:
            self.send_response(206)
            self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
        else:
            self.send_response(200)
        body = data[start:]
        self.send_header("Content-Length", str(len(body)))
        self.send_header("ETag", '"1"')
        self.end_headers()
        if fault == "down" and name.endswith(".dict"):
            body = body[:1000]
        self.wfile.write(body)
        self.close_connection = True

    def log_message(self, *_):
        pass


def make_files(work: Path) -> tuple[Path, Path, Path]:
    """The files on the server, and the folders they were made from."""
    made, files = work / "made", work / "server"
    files.mkdir()
    entries = [json.dumps({"word": f"word{i}", "senses": [{"glosses": [f"nghĩa {i} " * 40]}]}) for i in range(2000)]
    with contextlib.redirect_stdout(io.StringIO()):
        builder.build(entries, made / "en-vi", DICTIONARY["name"], "2026-12-19")
    (made / "voices").mkdir()
    for name, size in (("one.vtts", 90000), ("two.vtts", 80000), ("lex_en.bin", 50000)):
        (made / "voices" / name).write_bytes(os.urandom(size))
    (made / "LICENSE-vtts.txt").write_text("Apache-2.0\n")
    manifest.generate("dictionaries", [DICTIONARY], made, files)
    manifest.generate("voices", VOICES, made, files)
    return files, made / "en-vi", made / "voices"


class Run:
    def __init__(self, program: Path, work: Path, files: Path, keep: Path | None) -> None:
        self.program, self.work, self.files, self.keep = program, work, files, keep

    def __call__(self, name: str, fault: str = "", payload: int = 0, keys: str = "9000:CONFIRM", end: int = 20000,
                 card=None, env=None, shots: str = "8000:list;17000:end"):
        folder = self.work / name
        root = folder / "fs_"
        (root / ".crosspoint").mkdir(parents=True)
        (root / ".crosspoint/crossink-settings.json").write_text('{"language":"VI"}')
        (root / ".crosspoint/state.json").write_text('{"releaseNotesSeen":99,"welcomeStep":255}')
        if card:
            card(root)
        server = Server(self.files, fault)
        # The scan's first network is open: Confirm joins it.
        values = dict(os.environ, SDL_VIDEODRIVER="offscreen", CROSSPOINT_SIM_SILENT_REBOOT_MAGIC=str(0xC1EAB007),
                      CROSSPOINT_SIM_SILENT_REBOOT_TARGET="10", CROSSPOINT_SIM_SILENT_REBOOT_PAYLOAD=str(payload),
                      CROSSINK_SIMULATOR_PSRAM_TOTAL="8388608", CROSSPOINT_SIM_WIFI_NETWORKS="cafe:-50:open",
                      CROSSINK_CONTENT_URL=f"http://127.0.0.1:{server.server_port}/",
                      CROSSPOINT_SIM_INPUT_SCRIPT=f"4000:CONFIRM;{keys};{end}:QUIT",
                      CROSSPOINT_SIM_INPUT_SCRIPT_AFTER_REBOOT="3000:QUIT", **(env or {}))
        if self.keep:
            out = self.keep / name
            out.mkdir(parents=True, exist_ok=True)
            values["CROSSPOINT_SIM_SCREENSHOTS"] = ";".join(
                f"{s.split(':')[0]}:{out / s.split(':')[1]}.bmp" for s in shots.split(";"))
        with (folder / "log.txt").open("w") as log:
            subprocess.run([str(self.program)], cwd=folder, env=values, stdout=log, stderr=subprocess.STDOUT,
                           timeout=120)
        server.shutdown()
        if self.keep:
            shutil.copy(folder / "log.txt", self.keep / name / "log.txt")
        return root, server.requests


def same(card: Path, made: Path) -> bool:
    return card.is_dir() and all((card / p.name).read_bytes() == p.read_bytes() for p in made.iterdir()
                                 if (card / p.name).is_file()) and {p.name for p in made.iterdir()} | {
        "pack.txt"} == {p.name for p in card.iterdir()}


def leftovers(root: Path) -> list[str]:
    staging = root / ".crosspoint/content"
    return sorted(p.name for p in staging.iterdir()) if staging.is_dir() else []


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, required=True)
    parser.add_argument("--only")
    parser.add_argument("--keep", type=Path, help="keep screenshots and logs here")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="content-download-") as directory:
        work = Path(directory)
        files, dictionary, voices = make_files(work)
        run = Run(args.program.resolve(), work, files, args.keep and args.keep.resolve())

        def missing():
            root, requests = run("missing", "missing", keys="9000:RIGHT")
            assert not (root / "dictionaries").exists()
            assert len(requests) == 1, requests  # a 404 is an answer: not asked again

        def install():
            root, _ = run("install")
            assert same(root / FOLDER, dictionary), "dictionary not installed whole"
            assert not leftovers(root), leftovers(root)

        def other_root():
            root, _ = run("other_root", card=lambda c: (c / ".dictionaries").mkdir())
            assert same(root / ".dictionaries/Anh-Viet", dictionary)
            assert not (root / "dictionaries").exists()

        def partial():
            # A download a power cut stopped: one file whole, one half there. The simulator does not pass the
            # Content-Range header on, so it refuses every resumed answer: this also covers a server that will not
            # go on from the middle, where the file is started again.
            def half(card):
                staging = card / ".crosspoint/content/Anh-Viet"
                staging.mkdir(parents=True)
                shutil.copy(dictionary / "dict.idx", staging / "dict.idx")
                data = (dictionary / "dict.dict").read_bytes()
                (staging / "dict.dict").write_bytes(data[:len(data) // 2])
            root, requests = run("partial", card=half)
            size = (dictionary / "dict.dict").stat().st_size
            assert same(root / FOLDER, dictionary), "half a download not completed"
            assert ("Anh-Viet.dict.dict", f"bytes={size // 2}-") in requests, requests
            assert ("Anh-Viet.dict.dict", None) in requests, requests
            assert not any(n.endswith(".idx") for n, _ in requests), "a finished file was downloaded again"

        def down():
            root, _ = run("down", "down", end=30000, shots="8000:list;27000:end")
            assert not (root / "dictionaries").exists() or not (root / FOLDER).exists()

        def corrupt():
            def old(card):
                (card / FOLDER).mkdir(parents=True)
                (card / FOLDER / "dict.idx").write_bytes(b"old")
                (card / FOLDER / "pack.txt").write_text("older pack")
            root, _ = run("corrupt", "corrupt", card=old, end=25000, shots="8000:list;22000:end")
            assert (root / FOLDER / "dict.idx").read_bytes() == b"old", "a bad file replaced the old dictionary"

        def update():
            def old(card):
                (card / FOLDER).mkdir(parents=True)
                (card / FOLDER / "dict.idx").write_bytes(b"old")
                (card / FOLDER / "gone.txt").write_bytes(b"old")
                (card / FOLDER / "pack.txt").write_text("older pack")
            root, _ = run("update", card=old)
            assert same(root / FOLDER, dictionary), "not replaced whole"
            assert not leftovers(root), leftovers(root)

        def own_folder():
            def own(card):
                (card / FOLDER).mkdir(parents=True)
                (card / FOLDER / "mine.idx").write_bytes(b"mine")
            root, requests = run("own_folder", card=own)
            assert [p.name for p in (root / FOLDER).iterdir()] == ["mine.idx"], "the user's folder was touched"
            assert len(requests) == 1, requests

        def full_card():
            def hidden(card):
                other = card / ".crosspoint/xfer/http-resume"
                other.mkdir(parents=True)
                (other / "0123456789abcdef").write_bytes(b"part of a book")
                (other / "0123456789abcdef.note").write_text(
                    '1\n0123456789abcdef\n90000\n1\n"1"\n\nend\n')
            root, requests = run("full_card", card=hidden, env={"CROSSINK_CONTENT_FREE_BYTES": "500000"})
            assert not (root / FOLDER).exists() and len(requests) == 1, requests
            assert not list((root / ".crosspoint/xfer/http-resume").iterdir()), "hidden parts left on a full card"

        def nearly_full():
            # Room for the rest of an interrupted download, not for the whole of it.
            size = (dictionary / "dict.dict").stat().st_size

            def most(card):
                staging = card / ".crosspoint/content/Anh-Viet"
                staging.mkdir(parents=True)
                shutil.copy(dictionary / "dict.idx", staging / "dict.idx")
                (staging / "dict.dict").write_bytes((dictionary / "dict.dict").read_bytes()[:size - 1000])
            root, _ = run("nearly_full", card=most, env={"CROSSINK_CONTENT_FREE_BYTES": str(1024 * 1024 + size // 2)})
            assert same(root / FOLDER, dictionary), "what is on the card already was counted as needed"

        def power_cut():
            # Between the two renames of an update: the old dictionary is set aside, the new one not in place.
            def parked(card):
                old = card / ".crosspoint/content/old-Anh-Viet"
                old.mkdir(parents=True)
                (card / "dictionaries").mkdir()
                (old / "dict.idx").write_bytes(b"old")
                (card / ".crosspoint/content/replacing.txt").write_text(
                    "/.crosspoint/content/old-Anh-Viet\n/dictionaries/Anh-Viet")
            root, _ = run("power_cut", "missing", card=parked, keys="9000:RIGHT")
            assert (root / FOLDER / "dict.idx").read_bytes() == b"old", "old dictionary not put back"
            assert not leftovers(root), leftovers(root)

        def cancel():
            root, requests = run("cancel", "slow", keys="9000:CONFIRM;11000:BACK", end=22000,
                                 shots="8000:list;20000:end")
            # What came so far stays for the next time (PLAN 257), out of the dictionaries.
            assert not (root / FOLDER).exists() and leftovers(root) == ["Anh-Viet"], leftovers(root)
            assert 1 < len(requests) < 7, requests

        def delete():
            def installed(card):
                shutil.copytree(dictionary, card / FOLDER)
                listed = json.loads((files / "dictionaries.json").read_text())["packs"][0]
                (card / FOLDER / "pack.txt").write_text(f"{listed['name']}\n{listed['license']}\n" + "".join(
                    f"{f['sha256']}  {f['name']}\n" for f in listed["files"]))
            root, _ = run("delete", card=installed, keys="9000:CONFIRM;11000:DOWN;13000:CONFIRM",
                          shots="8000:list;10500:ask;17000:end")
            assert not (root / FOLDER).exists(), "not deleted"

        def voice():
            root, requests = run("voice", payload=1)
            for name in ("one.vtts", "lex_en.bin"):
                assert (root / "voices" / name).read_bytes() == (voices / name).read_bytes(), name
            assert (root / "voices/LICENSE-vtts.txt").is_file() and not leftovers(root)

        def voice_shared():
            def has_words(card):
                (card / "voices").mkdir()
                shutil.copy(voices / "lex_en.bin", card / "voices/lex_en.bin")
            root, requests = run("voice_shared", payload=1, card=has_words)
            assert (root / "voices/one.vtts").is_file()
            assert not any(n == "lex_en.bin" for n, _ in requests), "word list downloaded again"

        cases = [missing, install, other_root, partial, down, corrupt, update, own_folder, full_card, nearly_full, power_cut, cancel,
                 delete, voice, voice_shared]
        failed = 0
        for case in cases:
            if args.only and case.__name__ != args.only:
                continue
            try:
                case()
                print("ok  ", case.__name__, flush=True)
            except (AssertionError, OSError, subprocess.TimeoutExpired) as error:
                failed += 1
                print("FAIL", case.__name__, repr(error), flush=True)
        sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
