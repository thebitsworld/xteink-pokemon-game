"""Write a Vạn Quyển test save for simulator screenshots: a v2 save, which the firmware still
reads (lib/VanQuyen/VanQuyenGame.cpp), so loading it also checks the migration.

Usage: VQ_LK=<linh khí> VQ_REALM=<0-9> VQ_TRIAL=<trial days> vanquyen_test_save.py <out> <today-local-day>
"""
import os
import struct
import sys
import zlib

out = sys.argv[1]
today = int(sys.argv[2])

lk = int(os.environ.get('VQ_LK', 22000))  # default: Kết Đan, on the way to Nguyên Anh
minutes = 1250
roots = [15200, 9100, 12300, 4900, 8500]
finished = [11, 22, 33] + [0] * 13
books, realm, nxt = 3, int(os.environ.get('VQ_REALM', 2)), 3
day, minutes_today = today, 18
last_reading, last_trial, covered = today - 1, today - 1, 0
week = (today + 3) // 7
streak, trial_days, bua, week_days, cp_next = 9, int(os.environ.get('VQ_TRIAL', 0)), 2, 3, 1
cong_phap = [(0x4A1B2C3D, 4)] + [(0, 0)] * 7

payload = struct.pack("<II5I16IIHHBB", lk, minutes, *roots, *finished, day, minutes_today, books, realm, nxt)
payload += struct.pack("<IIIIHBBBB", last_reading, last_trial, covered, week, streak, trial_days, bua, week_days, cp_next)
for h, t in cong_phap:
    payload += struct.pack("<IB", h, t)
head = b"VQS1" + struct.pack("<HH", 2, len(payload))
body = head + payload
open(out, "wb").write(body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF))
print(len(body) + 4)
