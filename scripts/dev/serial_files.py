#!/usr/bin/env python3
"""Pull / push one SD file over the reader's USB serial file protocol (UsbSerialFileTransfer.cpp, CMND T / W).

The reader must be at Home. Hidden folders need Settings > System > Files > Hidden files on.
    python serial_files.py COM7 pull /.crosspoint/pokemon-a.bin out.bin
    python serial_files.py COM7 push in.bin /.crosspoint/pokemon-a.bin
"""
import struct
import sys
import time
import zlib

import serial


def open_port(port):
    link = serial.Serial()
    link.port, link.baudrate, link.timeout = port, 115200, 0.2
    link.dtr = link.rts = False
    link.open()
    time.sleep(0.3)
    link.reset_input_buffer()
    return link


def wait_for(link, token, timeout=10.0):
    buf = b""
    end = time.time() + timeout
    while time.time() < end:
        buf += link.read(256)
        i = buf.find(token)
        if i >= 0:
            return buf[i + len(token):]
        if b"ERR:" in buf:
            j = buf.index(b"ERR:")
            raise RuntimeError(buf[j:j + 80].split(b"\n")[0].decode(errors="replace"))
    raise TimeoutError(f"no {token!r}; got {buf[-200:]!r}")


def read_n(link, n, rest, timeout=30.0):
    data = bytearray(rest)
    end = time.time() + timeout
    while len(data) < n and time.time() < end:
        data += link.read(n - len(data))
    if len(data) < n:
        raise TimeoutError(f"short read {len(data)}/{n}")
    return bytes(data[:n]), bytes(data[n:])


def command(link, sub, path):
    p = path.encode()
    link.write(b"CMND" + sub + struct.pack("<H", len(p)) + p)
    link.flush()


def pull(port, path, out):
    with open_port(port) as link:
        command(link, b"T", path)
        rest = wait_for(link, b"READY\n")
        head, rest = read_n(link, 4, rest)
        size = struct.unpack("<I", head)[0]
        data, rest = read_n(link, size, rest)
        crc, _ = read_n(link, 4, rest)
        if struct.unpack("<I", crc)[0] != zlib.crc32(data):
            raise RuntimeError("crc mismatch")
    open(out, "wb").write(data)
    print(f"pulled {path}: {size} bytes")


def push(port, src, path):
    data = open(src, "rb").read()
    with open_port(port) as link:
        command(link, b"W", path)
        link.write(struct.pack("<I", len(data)))
        link.flush()
        wait_for(link, b"READY\n")
        for off in range(0, len(data), 256):
            link.write(data[off:off + 256])
            link.flush()
            end = time.time() + 45
            got = b""
            while b"\x06" not in got:
                if time.time() > end:
                    raise TimeoutError(f"no ACK at {off}")
                got += link.read(64)
                if b"ERR:" in got:
                    raise RuntimeError(got.decode(errors="replace"))
        link.write(struct.pack("<I", zlib.crc32(data)))
        link.flush()
        wait_for(link, b"OK\n", 20)
    print(f"pushed {path}: {len(data)} bytes")


if __name__ == "__main__":
    port, op, a, b = sys.argv[1:5]
    (pull if op == "pull" else push)(port, a, b)
