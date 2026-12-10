#!/usr/bin/env python3
"""Walk a reader's screens from the host: press buttons over the USB serial port and take screenshots.

Needs a test build with -DCROSSINK_SERIAL_INPUT=1 (e.g. PLATFORMIO_BUILD_FLAGS=-DCROSSINK_SERIAL_INPUT=1 pio run -e pokemon-x4-pro): main.cpp takes
"CMD:KEY:<BUTTON>[:<hold ms>]" lines and presses the button through the remote-control input path.
Buttons: BACK CONFIRM LEFT RIGHT UP DOWN POWER PAGEBACK PAGEFORWARD.

A script is a list of steps separated by ';':
    KEY[:ms]        press a button (hold for ms; a held Left/Right changes tab on the new UI)
    tap:X,Y         tap the touch screen at a screen point (touch readers; X,Y as in the screenshot)
    swipe:X1,Y1,X2,Y2  a swipe between two screen points (one released flick; CMD:SWIPE)
    wait:ms         pause
    shot:NAME       screenshot to OUTDIR/NAME.png (serial_screenshot.py does the decoding)

    python scripts/dev/serial_input.py --port COM5 --panel 800x480 --out shots \\
        "RIGHT:900;wait:3000;shot:library;CONFIRM;wait:4000;shot:book"
"""

import argparse
import os
import subprocess
import sys
import time

import serial

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from serial_screenshot import open_port  # noqa: E402


def press(port, button, hold_ms):
    with open_port(port) as link:
        link.write(f"CMD:KEY:{button}:{hold_ms}\n".encode())
        link.flush()
        deadline = time.time() + 2.0
        seen = b""
        while time.time() < deadline and b"KEY_OK" not in seen:
            seen += link.read(256)
        time.sleep(hold_ms / 1000.0 + 0.1)  # the firmware releases the button after hold_ms
    return b"KEY_OK" in seen


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("script")
    parser.add_argument("--port", required=True)
    parser.add_argument("--panel", default="800x480")
    parser.add_argument("--rotate", default="90")
    parser.add_argument("--out", default=".")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    for step in filter(None, (s.strip() for s in args.script.split(";"))):
        name, _, value = step.partition(":")
        if name in ("tap", "swipe"):
            with open_port(args.port) as link:
                link.write(f"CMD:{name.upper()}:{value}\n".encode())
                link.flush()
                deadline, seen = time.time() + 2.0, b""
                while time.time() < deadline and b"KEY_OK" not in seen:
                    seen += link.read(256)
            if b"KEY_OK" not in seen:
                print(f"{step}: no KEY_OK (not a touch CROSSINK_SERIAL_INPUT build?)", file=sys.stderr)
                return 1
            time.sleep(0.4)
        elif name == "wait":
            time.sleep(int(value) / 1000.0)
        elif name == "shot":
            path = os.path.join(args.out, value + ".png")
            subprocess.run([sys.executable, os.path.join(HERE, "serial_screenshot.py"), "--port", args.port,
                            "--panel", args.panel, "--rotate", args.rotate, path], check=True)
        else:
            if not press(args.port, name.upper(), int(value) if value else 80):
                print(f"{step}: no KEY_OK (not a CROSSINK_SERIAL_INPUT build?)", file=sys.stderr)
                return 1
            time.sleep(0.4)
    return 0


if __name__ == "__main__":
    sys.exit(main())
