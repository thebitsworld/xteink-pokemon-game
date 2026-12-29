#!/usr/bin/env python3
"""Grab the reader's current screen over the USB serial log port.

Sends "CMD:SCREENSHOT" (handled in main.cpp's loop), reads the raw 1-bit framebuffer the firmware answers with and
writes a PNG in reading orientation. The panel's native size is given by --panel (WxH, landscape as the driver
stores it); --rotate turns the picture into what the user sees (portrait UI = 90).

    python scripts/dev/serial_screenshot.py --port COM7 --panel 1216x684 --rotate 90 shot.png
"""

import argparse
import struct
import sys
import time
import zlib

import serial


def open_port(name):
    """Open the reader's USB serial port without touching DTR/RTS: asserting them resets an ESP32-S3."""
    link = serial.Serial()
    link.port, link.baudrate, link.timeout = name, 115200, 0.5
    # Linux: the kernel raises both on open and pyserial would clear DTR first, which resets the chip. Left alone there.
    if not sys.platform.startswith("linux"):
        link.dtr = link.rts = False
    link.open()
    return link


def write_png(path, width, height, rows):
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("output")
    parser.add_argument("--port", required=True)
    parser.add_argument("--panel", default="1216x684", help="native framebuffer size WxH")
    parser.add_argument("--rotate", type=int, default=90, choices=(0, 90, 180, 270), help="clockwise degrees")
    parser.add_argument("--invert", action="store_true", help="the framebuffer stores 1 as black")
    parser.add_argument("--timeout", type=float, default=15.0)
    args = parser.parse_args()
    pw, ph = (int(v) for v in args.panel.lower().split("x"))
    stride = (pw + 7) // 8

    with open_port(args.port) as port:
        port.reset_input_buffer()
        port.write(b"CMD:SCREENSHOT\n")
        deadline = time.monotonic() + args.timeout
        size = None
        while time.monotonic() < deadline:
            line = port.readline().decode("utf-8", "replace").strip()
            if line.startswith("SCREENSHOT_START:"):
                size = int(line.split(":", 1)[1])
                break
        if size is None:
            sys.exit("no SCREENSHOT_START (is the reader awake and not quick-locked?)")
        data = bytearray()
        while len(data) < size and time.monotonic() < deadline:
            data += port.read(size - len(data))
        if len(data) < size:
            sys.exit(f"short read: {len(data)}/{size} bytes")

    if size < stride * ph:
        sys.exit(f"buffer is {size} bytes, panel {pw}x{ph} needs {stride * ph}; check --panel")

    def black(x, y):
        bit = (data[y * stride + x // 8] >> (7 - x % 8)) & 1
        return bit == 1 if args.invert else bit == 0

    if args.rotate in (90, 270):
        width, height = ph, pw
    else:
        width, height = pw, ph
    rows = []
    for y in range(height):
        row = bytearray(width)
        for x in range(width):
            if args.rotate == 0:
                sx, sy = x, y
            elif args.rotate == 90:
                sx, sy = y, ph - 1 - x
            elif args.rotate == 180:
                sx, sy = pw - 1 - x, ph - 1 - y
            else:
                sx, sy = pw - 1 - y, x
            row[x] = 0x11 if black(sx, sy) else 0xFF
        rows.append(row)
    write_png(args.output, width, height, rows)
    print(f"wrote {args.output} ({width}x{height})")


if __name__ == "__main__":
    main()
