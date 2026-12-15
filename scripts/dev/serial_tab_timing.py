#!/usr/bin/env python3
"""Time tab changes on a reader over USB serial (test builds: CROSSINK_SERIAL_INPUT).

Taps the bottom tab bar (CMD:TAP) in the given order and prints, with seconds since the start, the lines that tell
where the time goes: the tap's KEY_OK, [HOME] (Today's data loaded), [CVR] (screens entered, covers made or
cancelled), STALL (test builds: the main loop stood still >= 2 s, and who held the card), panel refreshes
("Wait complete" on the X4 Pro, VDIAG / EPDD on the Plus) and Library scan lines.

    python scripts/dev/serial_tab_timing.py --port COM5 --device x4pro
    python scripts/dev/serial_tab_timing.py --port COM7 --device plus --tabs today,library,apps,today --wait 6

DTR/RTS stay low: asserting them resets an ESP32-S3.
"""
import argparse
import sys
import time

import serial

# Tab centres on the touch tab bar, portrait (x per tab, y of the bar).
DEVICES = {
    "x4pro": {"y": 780, "x": {"today": 55, "library": 137, "pokemon": 220, "apps": 333, "settings": 430}},
    "plus": {"y": 1190, "x": {"today": 68, "library": 205, "pokemon": 342, "apps": 479, "settings": 616}},
}
KEYS = ("KEY_OK", "HOME]", "CVR]", "STALL", "Wait complete", "VDIAG", "EPDD", "LIBSCAN", "LIBIDX")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True)
    ap.add_argument("--device", choices=sorted(DEVICES), required=True)
    ap.add_argument("--tabs", default="today,library,today,apps,today,library,today")
    ap.add_argument("--wait", type=float, default=6.0, help="seconds to log after each tap")
    ap.add_argument("--all", action="store_true", help="print every line, not only the timing ones")
    args = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    dev = DEVICES[args.device]
    link = serial.Serial()
    link.port, link.baudrate, link.timeout = args.port, 115200, 0.05
    link.dtr = link.rts = False
    link.open()
    start = time.time()

    def pump(seconds):
        end = time.time() + seconds
        while time.time() < end:
            line = link.readline().decode("utf-8", "replace").strip()
            if line and (args.all or any(k in line for k in KEYS)):
                print(f"{time.time() - start:7.2f} {line[:170]}")

    try:
        pump(2)
        for tab in args.tabs.split(","):
            x = dev["x"][tab.strip()]
            print(f"{time.time() - start:7.2f} ==== TAP {tab}")
            link.write(f"CMD:TAP:{x},{dev['y']},80\n".encode())
            pump(args.wait)
    except serial.SerialException as error:
        # A reader that sleeps or is unplugged takes its USB port with it.
        print(f"{time.time() - start:7.2f} port lost ({error}); is the reader awake and plugged in?")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
