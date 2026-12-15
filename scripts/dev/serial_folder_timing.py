#!/usr/bin/env python3
"""How long a reader takes to find a file in a big folder (FAT reads a folder entry by entry).

Lists the folder over USB serial (UsbSerialFileTransfer 'A'), then times opening its first, middle and last files
('T', which streams the file after "READY"; only the time to READY is the lookup). The reader must be at Home.
On the owner's units (/books, ~10,000 files, 2026-12-15): X4 Pro first 0.02 s, middle 1.49 s; Plus first 0.08 s,
middle 1.0 s, last 2.0 s.

    MSYS_NO_PATHCONV=1 python scripts/dev/serial_folder_timing.py COM5 /books   (from Git Bash)
"""
import struct
import sys
import time

import serial


def open_port(name):
    link = serial.Serial()
    link.port, link.baudrate, link.timeout = name, 115200, 0.05
    link.dtr = link.rts = False
    link.open()
    return link


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    link = open_port(sys.argv[1])
    folder = sys.argv[2].rstrip("/")
    if ":" in folder:  # Git Bash turned /books into C:/Program Files/Git/books
        print(f"{folder}: a Windows path; from Git Bash run with MSYS_NO_PATHCONV=1")
        return 2
    link.reset_input_buffer()
    path = folder.encode()
    t = time.time()
    link.write(b"CMNDA" + struct.pack("<H", len(path)) + path)
    buf = b""
    end = time.time() + 120
    while time.time() < end and b"\nEND\n" not in buf and b"ERR:" not in buf:
        buf += link.read(65536)
    rows = [l.split("|") for l in buf.decode("utf-8", "replace").split("\n") if l.startswith("f|")]
    print(f"listed {len(rows)} files in {time.time() - t:.1f} s")
    if not rows:
        i = buf.find(b"ERR:")
        print(buf[i:i + 80] if i >= 0 else "no files (is the reader at Home?)")
        return 1
    for row in (rows[0], rows[len(rows) // 2], rows[-1]):
        name, size = row[1], row[2]
        target = f"{folder}/{name}".encode()
        link.reset_input_buffer()
        t = time.time()
        link.write(b"CMNDT" + struct.pack("<H", len(target)) + target)
        answer = b""
        end = time.time() + 30
        while time.time() < end and b"READY\n" not in answer and b"ERR:" not in answer:
            answer += link.read(256)
        took = time.time() - t
        print(f"{took:6.3f} s to open ({size} bytes) {name[:60]}")
        end = time.time() + 120  # the file streams after READY: let it pass before the next request
        while time.time() < end and link.read(65536):
            pass
    return 0


if __name__ == "__main__":
    sys.exit(main())
