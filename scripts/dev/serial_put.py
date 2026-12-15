"""Copy files to a reader's SD card over USB serial (UsbSerialFileTransfer 'W', the reader must be on Home).

    python serial_put.py COM7 <local dir> <remote dir> [--only SUBSTR] [--skip-same]

Protocol (src/network/UsbSerialFileTransfer.cpp handleWrite): "CMND" 'W' <u16 path len> <path> <u32 size>,
the reader answers "READY\\n"; then 256-byte chunks, each but the last acknowledged by 0x06; after the last
chunk one 0x06 (file saved), then the host sends the CRC-32 (LE) and the reader answers "OK\\n" or "ERR:...".
Log lines share the port, so answers are searched for in the stream.
"""
import argparse
import os
import struct
import sys
import time
import zlib

import serial

ACK = 0x06


def open_port(name):
    link = serial.Serial()
    link.port, link.baudrate, link.timeout = name, 115200, 0.05
    link.dtr = link.rts = False
    link.open()
    return link


class Link:
    def __init__(self, port):
        self.s = open_port(port)
        self.buf = bytearray()

    def fill(self):
        data = self.s.read(4096)
        if data:
            self.buf += data
        return bool(data)

    def wait_ack(self, timeout=60):
        end = time.time() + timeout
        while time.time() < end:
            i = self.buf.find(bytes([ACK]))
            if i >= 0:
                err = self.buf[:i].find(b"ERR:")
                if err >= 0:
                    raise RuntimeError(self.buf[err:i].decode(errors="replace"))
                del self.buf[: i + 1]
                return
            err = self.buf.find(b"ERR:")
            if err >= 0 and b"\n" in self.buf[err:]:
                raise RuntimeError(self.buf[err:].split(b"\n")[0].decode(errors="replace"))
            self.fill()
        raise TimeoutError("no ACK")

    def wait_line(self, want, timeout=60):
        end = time.time() + timeout
        while time.time() < end:
            for line in bytes(self.buf).split(b"\n")[:-1]:
                if line.startswith(want):
                    i = self.buf.find(line) + len(line) + 1
                    del self.buf[:i]
                    return line
                if line.startswith(b"ERR:"):
                    raise RuntimeError(line.decode(errors="replace"))
            # keep only an unfinished last line
            last = self.buf.rfind(b"\n")
            if last >= 0:
                del self.buf[: last + 1]
            self.fill()
        raise TimeoutError("no %r" % want)

    def put(self, local, remote):
        data = open(local, "rb").read()
        path = remote.encode()
        self.buf.clear()
        self.s.reset_input_buffer()
        self.s.write(b"CMNDW" + struct.pack("<H", len(path)) + path + struct.pack("<I", len(data)))
        self.wait_line(b"READY")
        for at in range(0, len(data), 256):
            self.s.write(data[at:at + 256])
            self.wait_ack()  # every chunk but the last, then the "saved" one after the last
        if not data:
            pass
        self.s.write(struct.pack("<I", zlib.crc32(data) & 0xFFFFFFFF))
        self.wait_line(b"OK")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("local")
    ap.add_argument("remote")
    ap.add_argument("--only", default="")
    ap.add_argument("--limit", type=int, default=0)
    ap.add_argument("--list", default="")
    args = ap.parse_args()
    files = []
    for dirpath, _, names in os.walk(args.local):
        for n in sorted(names):
            full = os.path.join(dirpath, n)
            rel = os.path.relpath(full, args.local).replace(os.sep, "/")
            if args.only and args.only not in rel:
                continue
            files.append((full, args.remote.rstrip("/") + "/" + rel))
    files.sort()
    if args.list:
        keep = set(open(args.list).read().split())
        files = [f for f in files if os.path.basename(f[0]) in keep]
    if args.limit:
        files = files[: args.limit]
    link = Link(args.port)
    total = sum(os.path.getsize(f) for f, _ in files)
    done, t0 = 0, time.time()
    for k, (local, remote) in enumerate(files, 1):
        for attempt in range(3):
            try:
                link.put(local, remote)
                break
            except Exception as e:  # noqa: BLE001
                print(f"retry {remote}: {e}", flush=True)
                time.sleep(2)
        else:
            print(f"FAILED {remote}", flush=True)
            sys.exit(1)
        done += os.path.getsize(local)
        if k % 50 == 0 or k == len(files):
            rate = done / max(1e-3, time.time() - t0) / 1024
            print(f"{k}/{len(files)} files, {done // 1024}/{total // 1024} KB, {rate:.0f} KB/s", flush=True)


if __name__ == "__main__":
    main()
