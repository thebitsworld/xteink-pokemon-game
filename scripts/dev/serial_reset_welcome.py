#!/usr/bin/env python3
"""Show the getting-started guide (PLAN 178) again on a reader over USB serial (test builds: CROSSINK_SERIAL_INPUT).

Pulls /.crosspoint/state.json, sets "welcomeStep" (default 1: from the first step), pushes it back and resets the
reader at once (esptool), so the firmware cannot write its own copy over it first. Nothing else changes: settings,
languages and books stay. Leave the reader at Home.

    python scripts/dev/serial_reset_welcome.py COM5            (X4 Pro)
    python scripts/dev/serial_reset_welcome.py COM7 --step 3   (Plus, from step 3)

From Git Bash run it with MSYS_NO_PATHCONV=1 (the card path must reach the reader as is).
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
STATE = "/.crosspoint/state.json"


def run(*args):
    result = subprocess.run([sys.executable, *args], capture_output=True, text=True)
    if result.returncode != 0:
        sys.exit(f"failed: {' '.join(args)}\n{result.stdout}{result.stderr}")
    return result.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port")
    ap.add_argument("--step", type=int, default=1, help="1-7 (255 hides the guide)")
    args = ap.parse_args()
    files = os.path.join(HERE, "serial_files.py")
    with tempfile.TemporaryDirectory() as tmp:
        local = os.path.join(tmp, "state.json")
        run(files, args.port, "pull", STATE, local)
        with open(local, encoding="utf-8") as f:
            state = json.load(f)
        print(f"welcomeStep {state.get('welcomeStep')} -> {args.step}")
        state["welcomeStep"] = args.step
        with open(local, "w", encoding="utf-8") as f:
            json.dump(state, f, ensure_ascii=False, separators=(",", ":"))
        run(files, args.port, "push", local, STATE)
    # Reset straight away (esptool's hard reset), before the reader saves its state from memory.
    run("-m", "esptool", "--port", args.port, "read-mac")
    print("reset; the guide shows over Home after the boot")


if __name__ == "__main__":
    main()
