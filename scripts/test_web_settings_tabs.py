#!/usr/bin/env python3
"""The web settings page's tabs and hidden values (PLAN 126), against a simulator's own web server.

    python3 scripts/test_web_settings_tabs.py --program .pio/build/pokemon-simulator-X3/program
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import socket
import subprocess
import tempfile
import time
import urllib.error
import urllib.request


def run(program: Path) -> None:
    with tempfile.TemporaryDirectory(prefix="web-settings-tabs-") as directory:
        root = Path(directory)
        (root / "fs_/.crosspoint").mkdir(parents=True)
        (root / "fs_/.crosspoint/crossink-settings.json").write_text("{}")
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", CROSSPOINT_SIM_HTTP_PORT=str(port),
                   CROSSPOINT_SIM_SILENT_REBOOT_MAGIC=str(0xC1EAB007), CROSSPOINT_SIM_SILENT_REBOOT_TARGET="6",
                   CROSSPOINT_SIM_SILENT_REBOOT_PAYLOAD="2")
        with (root / "log.txt").open("w") as log:
            process = subprocess.Popen([str(program)], cwd=root, env=env, stdout=log, stderr=subprocess.STDOUT)
            try:
                url = f"http://127.0.0.1:{port}/api/settings"

                def read():
                    with urllib.request.urlopen(url, timeout=5) as response:
                        return {s["key"]: s for s in json.load(response)}

                def post(body: bytes) -> int:
                    request = urllib.request.Request(url, data=body, headers={"Content-Type": "application/json"})
                    try:
                        with urllib.request.urlopen(request, timeout=5) as response:
                            return response.status
                    except urllib.error.HTTPError as error:
                        return error.code

                deadline = time.monotonic() + 45
                while True:
                    try:
                        settings = read()
                        break
                    except OSError:
                        if process.poll() is not None or time.monotonic() > deadline:
                            raise RuntimeError("the simulator's web server did not start")
                        time.sleep(0.2)
                for key, tab in {"uiTextSize": "interface", "sleepScreen": "sleep", "fontSize": "reading",
                                 "tiltPageTurn": "controls", "deviceName": None}.items():
                    if key == "tiltPageTurn" and key not in settings:
                        continue  # a reader without a tilt sensor
                    assert settings[key].get("tab") == tab, (key, settings[key].get("tab"))

                # Validation is as before: a value out of range changes nothing, bad JSON is refused.
                size = settings["fontSize"]["value"]
                assert post(b'{"fontSize":99}') == 200 and read()["fontSize"]["value"] == size
                assert post(b"nonsense") == 400

                # Touch readers: one action of a held word stays on (PLAN 255), the one(s) from before the save.
                switches = [key for key in ("wordHoldLookup", "wordHoldHighlight", "wordHoldAskAi") if key in settings]
                if switches:
                    def hold(**values):
                        assert post(json.dumps(values).encode()) == 200
                        now = read()
                        return [key for key in switches if now[key]["value"]]
                    assert [key for key in switches if settings[key]["value"]] == switches
                    assert hold(**dict.fromkeys(switches, 0)) == switches
                    assert hold(**dict.fromkeys(switches[1:], 0)) == switches[:1]
                    assert hold(wordHoldLookup=0) == ["wordHoldLookup"]
                    assert hold(wordHoldLookup=0, wordHoldHighlight=1) == ["wordHoldHighlight"]
                    saved = json.loads((root / "fs_/.crosspoint/crossink-settings.json").read_text())
                    assert (saved["wordHoldLookup"], saved["wordHoldHighlight"]) == (0, 1), saved
                    print(f"held word: {len(switches)} switches ok")

                # What is typed into a hidden field is kept but never sent back.
                for key in ("koPassword", "koCustomHeader1"):
                    assert settings[key]["secret"] and not settings[key]["saved"], settings[key]
                    assert post(json.dumps({key: "X-Test: abc"}).encode()) == 200
                    row = read()[key]
                    assert row["value"] == "" and row["saved"], row
                with urllib.request.urlopen(url, timeout=5) as response:
                    assert b"X-Test" not in response.read()
            finally:
                process.terminate()
                process.wait(timeout=10)
    print("web settings tabs: ok")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--program", type=Path, required=True)
    run(parser.parse_args().program.resolve())
