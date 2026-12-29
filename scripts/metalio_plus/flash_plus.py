#!/usr/bin/env python3
"""Back up, flash and read the log of a Metalio E-Ink4 Plus (ESP32-S31) for env pokemon-metalio-plus.

  python scripts/metalio_plus/flash_plus.py --port COM7 info
  python scripts/metalio_plus/flash_plus.py --port COM7 backup  plus-backup.bin
  python scripts/metalio_plus/flash_plus.py --port COM7 flash   BUILD_DIR --backup plus-backup.bin
  python scripts/metalio_plus/flash_plus.py --port COM7 full    BUILD_DIR --backup plus-backup.bin
  python scripts/metalio_plus/flash_plus.py --port COM7 restore plus-backup.bin
  python scripts/metalio_plus/flash_plus.py --port COM7 log     plus-log.txt [--seconds N]

A cut-down, standalone follow-up of thebitsworld/reader's scripts/plus/plus.py (which needs a script that repo does
not publish). It only flashes a unit that is ALREADY on the two-slot table, partitions_metalio_plus.csv - the one
plus.py two-slots moves a unit to. Moving a unit off the vendor table stays with plus.py.

backup   reads the whole flash (16 MB) and writes BACKUP plus BACKUP.sha256 (sha256, the chip's MAC, the flash size),
         then verifies the flash against it. Take one before the first flash and keep it: restore writes it back.
flash    checks the build before it opens the port: firmware.bin is an ESP32-S31 image with exactly one
         "CROSSPOINT-BOARD-V1:metalio_plus;" tag and one "PLUS-WRITES:gauge=0;charger=0" (or charger=otg, USB-C audio) stamp, it fits ota_0, and the
         build's partitions.bin is the two-slot table. On the chip it refuses unless the MAC matches the backup, the
         chip has no secure boot / flash encryption / secure download mode / USB disabled, and the table on the flash
         is byte for byte the build's. Then it writes the app into ota_0 and otadata (seq 1, VALID: boot ota_0), in
         one esptool run. Never written: the bootloader, the table, nvs (the panel's VCOM), phy_init, coredump.
full     for a unit on another table (vendor, or another firmware's): the same checks, then the bootloader (0x2000),
         the table (0x8000), otadata and the app in one run. nvs (0x9000-0xd000) is never written; it refuses
         unless the backup's table has nvs at 0x9000 too.
restore  writes the backup back whole and verifies it (same MAC only): the way back to whatever ran before.
log      prints the running firmware's serial output and keeps it in a file with the time each line arrived.

Writes run without esptool's flasher stub (--no-stub), as plus.py does: the stub's S31 support is new. Reads use
the stub: esptool 5.7's ROM-mode read-flash stops after 8 KB on the S31. The ROM download
mode is reached by esptool's reset over the USB-Serial/JTAG port. Needs esptool >= 5.4 (esp32s31) and pyserial.
"""
import argparse
import hashlib
import re
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

CHIP = 'esp32s31'
CHIP_ID = 32  # esp_image_header_t chip_id of the ESP32-S31
FLASH_BYTES = 16 * 1024 * 1024
BOOTLOADER = 0x2000  # where the S31 ROM loads the bootloader from
PARTITIONS, TABLE_BYTES = 0x8000, 0xC00
SECTOR = 0x1000
OTA0, SLOT_BYTES = 0x10000, 0x7E0000  # partitions_metalio_plus.csv
OTA_VALID = 2
BOARD_TAG = b'CROSSPOINT-BOARD-V1:metalio_plus;'
# The charger is read-only, or (USB-C audio builds) writes only its OTG boost on/off (charger=otg, the owner's one
# exception: MetalioPlusLogic.h CHARGER_OTG_FIELDS). The ';' after the value keeps "charger=0x"/"charger=otgx" out.
WRITES_STAMPS = (b'PLUS-WRITES:gauge=0;charger=0;', b'PLUS-WRITES:gauge=0;charger=otg;')
# RTC watchdog (from plus.py, measured 30/10): a firmware that armed it keeps it running in ROM download mode and it
# resets the chip halfway through a long write. Cleared before every write.
RTC_WDT_CONFIG0, RTC_WDT_WPROTECT, RTC_WDT_WKEY = 0x20801000, 0x20801018, 0x50D83AA1


class Stop(Exception):
    pass


def esptool(port, *args, capture=False, after='no-reset', stub=False):
    cmd = [sys.executable, '-m', 'esptool', '--chip', CHIP, '--before', 'default-reset', '--after', after]
    if not stub:
        cmd.append('--no-stub')
    if port:
        cmd += ['--port', port]
    cmd += [str(a) for a in args]
    print('$ ' + ' '.join(cmd), flush=True)
    if not capture:
        if subprocess.run(cmd).returncode != 0:
            raise Stop('esptool failed; nothing after this step ran')
        return ''
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    print(proc.stdout, end='', flush=True)
    if proc.returncode != 0:
        raise Stop('esptool failed; nothing after this step ran')
    return proc.stdout


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def parse_mac(text):
    m = re.search(r'MAC:\s+((?:[0-9a-fA-F]{2}:){5,7}[0-9a-fA-F]{2})', text)
    if not m:
        raise Stop('esptool printed no MAC')
    return m.group(1).lower()


def check_security(text):
    """Refuses a chip a plain write would brick or that will not take one (esptool get-security-info flags)."""
    flags = re.search(r'^Flags: (0x[0-9a-fA-F]+)', text, re.M)
    count = re.search(r'\(SPI_BOOT_CRYPT_CNT\): (0x[0-9a-fA-F]+)', text)
    if not flags or not count:
        raise Stop('esptool printed no security flags; not writing')
    flags, count = int(flags.group(1), 16), int(count.group(1), 16)
    if flags & (1 << 0) or 'Secure Boot: Enabled' in text:
        raise Stop('secure boot is on; not writing')
    if bin(count).count('1') % 2:
        raise Stop('flash encryption is on; not writing')
    if flags & (1 << 2):
        raise Stop('the ROM is in secure download mode; not writing')
    if flags & (1 << 8):
        raise Stop('USB is disabled in eFuse; not writing')


def read_backup(path):
    """(MAC, size) of a backup whose .sha256 matches it."""
    path = Path(path)
    side = path.with_name(path.name + '.sha256')
    if not path.is_file() or not side.is_file():
        raise Stop(f'{path}: no backup and .sha256 there (run backup first)')
    lines = side.read_text().split('\n')
    fields = dict(line.split(' ', 1) for line in lines[1:] if ' ' in line)
    if lines[0].split()[0:1] != [sha256(path)]:
        raise Stop(f'{path}: its .sha256 does not match')
    mac, size = fields.get('mac', '').strip(), fields.get('flash_bytes', '').strip()
    if not mac or not size.isdigit() or path.stat().st_size != int(size):
        raise Stop(f'{path}: its .sha256 names no MAC / flash size, or the size differs')
    return mac, int(size)


def quiet_rtc_wdt(port):
    for address, value in ((RTC_WDT_WPROTECT, RTC_WDT_WKEY), (RTC_WDT_CONFIG0, 0), (RTC_WDT_WPROTECT, 0)):
        esptool(port, 'write-mem', f'0x{address:x}', f'0x{value:x}')


def check_build(folder):
    folder = Path(folder)
    app_path, table_path = folder / 'firmware.bin', folder / 'partitions.bin'
    for p in (app_path, table_path):
        if not p.is_file():
            raise Stop(f'{p}: missing (pio run -e pokemon-metalio-plus)')
    app = app_path.read_bytes()
    if len(app) < 24 or app[0] != 0xE9 or int.from_bytes(app[12:14], 'little') != CHIP_ID:
        raise Stop('firmware.bin: not an ESP32-S31 image')
    if len(app) > SLOT_BYTES:
        raise Stop(f'firmware.bin: {len(app)} B does not fit ota_0 ({SLOT_BYTES} B)')
    if app.count(b'CROSSPOINT-BOARD-V1:') != 1 or BOARD_TAG not in app:
        raise Stop('firmware.bin: no single metalio_plus board tag')
    if app.count(b'PLUS-WRITES:') != 1 or not any(s in app for s in WRITES_STAMPS):
        raise Stop('firmware.bin: no single PLUS-WRITES:gauge=0;charger=0 (or charger=otg) stamp '
                   '(this tool flashes no other gauge/charger writes)')
    table = table_path.read_bytes()
    apps = []
    for i in range(0, TABLE_BYTES, 32):
        row = table[i:i + 32]
        if row[:2] != b'\xaa\x50':
            break
        kind, sub, offset, size = struct.unpack_from('<BBII', row, 2)
        if kind == 0:
            apps.append((sub, offset, size))
    if sorted(apps) != [(0x10, OTA0, SLOT_BYTES), (0x11, OTA0 + SLOT_BYTES, SLOT_BYTES)]:
        raise Stop('partitions.bin: not partitions_metalio_plus.csv (two 0x7E0000 app slots from 0x10000)')
    return app_path, table_path, table


def cmd_info(args):
    text = esptool(args.port, 'chip-id', capture=True, after='hard-reset')
    print(f'MAC {parse_mac(text)}')


def cmd_backup(args):
    out = Path(args.out)
    if out.exists():
        raise Stop(f'{out}: already there; a backup is never overwritten')
    mac = parse_mac(esptool(args.port, 'read-mac', capture=True))
    # Reads go through the stub: esptool 5.7's ROM-mode read-flash stops after 8 KB on the S31 (30/11).
    esptool(args.port, 'read-flash', '0x0', f'0x{FLASH_BYTES:x}', out, stub=True)
    out.with_name(out.name + '.sha256').write_text(
        f'{sha256(out)}  {out.name}\nmac {mac}\nflash_bytes {out.stat().st_size}\n')
    esptool(args.port, 'verify-flash', '0x0', out, after='hard-reset', stub=True)
    print(f'backup {out} ({out.stat().st_size} B, MAC {mac}) verified; keep it and its .sha256')


def cmd_flash(args):
    app_path, table_path, table = check_build(args.build)
    mac, size = read_backup(args.backup)
    if size != FLASH_BYTES:
        raise Stop(f'{args.backup}: {size} B, not the 16 MB flash')
    port = args.port
    check_security(esptool(port, 'get-security-info', capture=True))
    on_cable = parse_mac(esptool(port, 'read-mac', capture=True))
    if on_cable != mac:
        raise Stop(f'the unit on the cable is {on_cable}; the backup is from {mac}')
    here = Path(args.backup).parent / 'table-on-flash.bin'
    esptool(port, 'read-flash', f'0x{PARTITIONS:x}', f'0x{TABLE_BYTES:x}', here, stub=True)
    if here.read_bytes() != table[:TABLE_BYTES].ljust(TABLE_BYTES, b'\xff'):
        raise Stop('the table on the flash is not partitions_metalio_plus.csv: move the unit with thebitsworld/reader '
                   'scripts/plus/plus.py two-slots first (this tool never writes a table)')
    quiet_rtc_wdt(port)
    otadata = Path(args.backup).parent / 'otadata-ota0.bin'
    entry = struct.pack('<I20sII', 1, b'\xff' * 20, OTA_VALID, zlib.crc32(struct.pack('<I', 1), 0xFFFFFFFF))
    otadata.write_bytes(entry.ljust(SECTOR, b'\xff') + b'\xff' * SECTOR)
    # Address order (esptool writes in it): otadata, then the app. A cut between them leaves otadata on ota_0 with
    # the old or a half app there - run flash again.
    esptool(port, 'write-flash', '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep',
            '0xd000', otadata, f'0x{OTA0:x}', app_path, after='hard-reset')
    print('flashed ota_0; the unit restarts into it')


def cmd_full(args):
    """A unit on another table (the vendor's, or another firmware's): bootloader, table, otadata and app in one run.
    nvs keeps its offset (0x9000) in every Plus table seen so far and is never written: 0x9000-0xd000 stays as it is."""
    app_path, table_path, table = check_build(args.build)
    boot_path = Path(args.build) / 'bootloader.bin'
    boot = boot_path.read_bytes() if boot_path.is_file() else b''
    if len(boot) < 24 or boot[0] != 0xE9 or int.from_bytes(boot[12:14], 'little') != CHIP_ID:
        raise Stop('bootloader.bin: missing or not an ESP32-S31 image')
    if boot[3] >> 4 != 4:
        raise Stop('bootloader.bin: its header does not say 16 MB of flash')
    if len(boot) > PARTITIONS - BOOTLOADER:
        raise Stop(f'bootloader.bin: {len(boot)} B overruns the partition table at 0x{PARTITIONS:x}')
    nvs_rows = [r for r in rows(table) if r[0] == 1 and r[1] == 0x02]
    if nvs_rows != [(1, 0x02, 0x9000, 0x4000)]:
        raise Stop('partitions.bin: nvs is not at 0x9000 / 0x4000')
    mac, size = read_backup(args.backup)
    if size != FLASH_BYTES:
        raise Stop(f'{args.backup}: {size} B, not the 16 MB flash')
    port = args.port
    check_security(esptool(port, 'get-security-info', capture=True))
    on_cable = parse_mac(esptool(port, 'read-mac', capture=True))
    if on_cable != mac:
        raise Stop(f'the unit on the cable is {on_cable}; the backup is from {mac}')
    old = Path(args.backup).read_bytes()[PARTITIONS:PARTITIONS + TABLE_BYTES]
    old_nvs = [r for r in rows(old) if r[0] == 1 and r[1] == 0x02]
    if not old_nvs or old_nvs[0][2] != 0x9000:
        raise Stop('the table in the backup has no nvs at 0x9000; not writing (its nvs would be lost)')
    quiet_rtc_wdt(port)
    otadata = Path(args.backup).parent / 'otadata-ota0.bin'
    entry = struct.pack('<I20sII', 1, b'\xff' * 20, OTA_VALID, zlib.crc32(struct.pack('<I', 1), 0xFFFFFFFF))
    otadata.write_bytes(entry.ljust(SECTOR, b'\xff') + b'\xff' * SECTOR)
    # Address order: our bootloader before anything of ours can boot, the table and otadata, the app last.
    esptool(port, 'write-flash', '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep',
            f'0x{BOOTLOADER:x}', boot_path, f'0x{PARTITIONS:x}', table_path, '0xd000', otadata,
            f'0x{OTA0:x}', app_path, after='hard-reset')
    print('flashed bootloader, table, otadata and ota_0; nvs left as it was. The unit restarts into ota_0')


def rows(table):
    out = []
    for i in range(0, min(len(table), TABLE_BYTES), 32):
        row = table[i:i + 32]
        if row[:2] != b'\xaa\x50':
            break
        out.append(struct.unpack_from('<BBII', row, 2))
    return out


def cmd_restore(args):
    mac, _ = read_backup(args.backup)
    on_cable = parse_mac(esptool(args.port, 'read-mac', capture=True))
    if on_cable != mac:
        raise Stop(f'the unit on the cable is {on_cable}; the backup is from {mac}')
    quiet_rtc_wdt(args.port)
    esptool(args.port, 'write-flash', '--flash-mode', 'keep', '--flash-freq', 'keep', '--flash-size', 'keep',
            '0x0', args.backup)
    esptool(args.port, 'verify-flash', '0x0', args.backup, after='hard-reset')


def cmd_log(args):
    import serial
    end = time.monotonic() + args.seconds if args.seconds else None
    # Open without asserting DTR/RTS: pyserial's default raises both, which resets the S31 (the log then starts at
    # boot and closing the port reset it again, on 2026-12-18 while the owner was on the Bluetooth screen).
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = args.port, 115200, 0.5
    # Linux: the kernel raises both on open and clearing DTR first is what resets it there (2026-12-29); left alone.
    if not sys.platform.startswith('linux'):
        s.dtr = s.rts = False
    s.open()
    with s, open(args.out, 'a', encoding='utf-8') as log:
        print(f'reading {args.port} into {args.out}; Ctrl+C stops', flush=True)
        while end is None or time.monotonic() < end:
            line = s.readline()
            if not line:
                continue
            text = line.decode('utf-8', 'replace').rstrip()
            log.write(f'{time.time():.3f} {text}\n')
            log.flush()
            print(text, flush=True)


def main():
    cli = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    cli.add_argument('--port', required=True, help='e.g. COM7 or /dev/ttyACM0')
    sub = cli.add_subparsers(dest='command', required=True)
    sub.add_parser('info')
    sub.add_parser('backup').add_argument('out')
    p = sub.add_parser('flash')
    p.add_argument('build', help='the build folder holding firmware.bin and partitions.bin')
    p.add_argument('--backup', required=True, help='this unit\'s backup (its MAC must match the cable)')
    p = sub.add_parser('full')
    p.add_argument('build')
    p.add_argument('--backup', required=True)
    sub.add_parser('restore').add_argument('backup')
    p = sub.add_parser('log')
    p.add_argument('out')
    p.add_argument('--seconds', type=float)
    args = cli.parse_args()
    try:
        {'info': cmd_info, 'backup': cmd_backup, 'flash': cmd_flash, 'full': cmd_full, 'restore': cmd_restore, 'log': cmd_log}[
            args.command](args)
    except Stop as e:
        print(f'STOP: {e}', file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        sys.exit(130)


if __name__ == '__main__':
    main()
