#!/usr/bin/env python3
"""Drive a reader over one open USB serial link and keep every line it prints (test builds, CROSSINK_SERIAL_INPUT).

Unlike serial_input.py (one port open per step, no log), this keeps the port open, so the firmware's own lines
([EPDD] per panel push on the Metalio Plus, KICKBACK, BOARD, CLEAN...) land in the log between the steps.
DTR/RTS stay low: asserting them resets an ESP32.

Steps separated by ';':
    KEY[:ms]        press a button (BACK CONFIRM LEFT RIGHT UP DOWN POWER PAGEBACK PAGEFORWARD), hold ms
    tap:X,Y         tap the touch screen at a screen point
    wait:ms         pause
    cmd:LINE        send a raw line, e.g. cmd:CMD:BOARD, cmd:CMD:VCOMMEASURE:5, cmd:CMD:CLEAN
    mark:TEXT       put a marker in the output

    python scripts/dev/serial_drive.py COM9 "wait:20000;RIGHT;wait:2500;BACK;wait:4000;cmd:CMD:CLEAN" --log run.log
"""
import argparse
import re
import threading
import time

import serial


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port")
    ap.add_argument("script")
    ap.add_argument("--log", default="serial_drive.log")
    ap.add_argument("--grep", default=r"EPDD|KICKBACK|CLEAN|VCOM|BOARD|KEY_OK|A3TOPUP|BLACKDEPTH|Guru|panic|abort|EPDE|mark",
                    help="lines matching this regex are also printed")
    args = ap.parse_args()

    link = serial.Serial()
    link.port, link.baudrate, link.timeout = args.port, 115200, 0.1
    link.dtr = link.rts = False
    link.open()
    pat = re.compile(args.grep)
    t0 = time.time()
    stop = False
    log = open(args.log, "w", encoding="utf-8")

    def emit(text):
        stamp = f"[{time.time() - t0:7.2f}] {text}"
        log.write(stamp + "\n")
        log.flush()
        if pat.search(text):
            print(stamp, flush=True)

    def reader():
        buf = b""
        while not stop:
            buf += link.read(4096)
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode("utf-8", "replace").rstrip()
                if text:
                    emit(text)

    th = threading.Thread(target=reader, daemon=True)
    th.start()

    def send(line):
        link.write((line + "\n").encode())
        link.flush()

    for step in filter(None, (s.strip() for s in args.script.split(";"))):
        name, _, value = step.partition(":")
        if name == "wait":
            time.sleep(int(value) / 1000)
        elif name == "tap":
            send(f"CMD:TAP:{value}")
            time.sleep(0.3)
        elif name == "cmd":
            send(value)
            time.sleep(0.3)
        elif name == "mark":
            emit(f"mark {value}")
        else:
            hold = int(value) if value else 80
            send(f"CMD:KEY:{name}:{hold}")
            time.sleep(hold / 1000 + 0.2)
    time.sleep(1.5)
    stop = True
    th.join(1)
    link.close()


if __name__ == "__main__":
    main()
