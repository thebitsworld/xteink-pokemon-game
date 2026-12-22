"""Write a Vạn Quyển test save for simulator screenshots: a v2 save, which the firmware still
reads (lib/VanQuyen/VanQuyenGame.cpp), so loading it also checks the migration. With VQ_BEASTS=1
it writes a v11 save with eggs (two of them new), an incubating egg and four spirit beasts, one just
hatched, herbs, pills, three pháp bảo (one equipped, one new), two yêu thú waiting, some
linh thạch and wounds (VQ_WOUND=<percent> for the cultivator), thể lực (VQ_THE_LUC, default 60),
no bí cảnh started and a cơ duyên waiting with VQ_CO_DUYEN=1 (small) or 2 (big); VQ_RARE=1 makes
the beast just hatched a thú quý; VQ_LIVES=<n> sets the chuyển thế count; VQ_LO=<0-2> the lò đan
(default 1), VQ_DAO_TAM=<0-100> the đạo tâm (default 50), VQ_DON_NGO=1 a đốn ngộ today; it is a v13
save then, and VQ_SECT=<1-4> puts the cultivator in the tông môn at that rank with this week's board
(a reading quest under way, a won one, a collect quest ready to hand in) and some quest items;
VQ_ROOTS=<k,m,t,h,th> the five linh căn, VQ_CONG_HIEN=<n> the cống hiến to spend (default 180) and VQ_BI_TICH=<bits> the bí tịch learned (bit
element * 3 + tầng - 1, default none). It is a v14 save: VQ_FIELD=<plot>,<plot>,<plot> plants the
linh điền, each plot "<element 0-4>:<minutes grown>:<wilted days ago, - for not wilted>" or "" (empty),
with today seen in season VQ_FIELD_SEASON (element 0-4, default 2 = Thủy; -1 unknown). It is a v15 save:
VQ_FORMATIONS=<tụ linh>,<hộ sơn>,<thanh tâm> the trận pháp levels bought (0-3 each, default none);
VQ_LINH_THACH=<n> the linh thạch held (default 90). It is a v16 save: VQ_TOWER=<0-99> the highest Trấn
Yêu Tháp floor cleared (default 0). It is a v17 save: VQ_DISCIPLES=<d>,<d>,<d> the đệ tử, each
"<element 0-4>:<realm 0-2>:<errand 0-3>:<linh khí>:<errand minutes>" or "" (empty slot); VQ_CANDIDATE=<element
0-4> someone asking to join (default none); VQ_GRADUATED=<n> disciples graduated; VQ_DT_NEWS=1 gifts and a
graduation waiting to be told.

VQ_MINUTES=<n> sets the lifetime reading minutes (default 1250).
VQ_EQUIP=<item>,<item>,<item> the pháp bảo worn (item = (element * 6 + kind) * 4 + grade).
VQ_BOOKS=<n> sets the quyển read (default 3); VQ_NO_ENCOUNTERS=1 leaves no yêu thú waiting (with VQ_BEASTS=1).

Usage: VQ_LK=<linh khí> VQ_REALM=<0-9> VQ_TRIAL=<trial days> [VQ_BEASTS=1] vanquyen_test_save.py <out> <today-local-day>
"""
import os
import struct
import sys
import zlib

out = sys.argv[1]
today = int(sys.argv[2])

lk = int(os.environ.get('VQ_LK', 22000))  # default: Kết Đan, on the way to Nguyên Anh
minutes = int(os.environ.get('VQ_MINUTES', 1250))
roots = [15200, 9100, 12300, 4900, 8500]
if os.environ.get("VQ_ROOTS"):  # five linh căn, comma-separated (Kim, Mộc, Thủy, Hỏa, Thổ)
    roots = [int(v) for v in os.environ["VQ_ROOTS"].split(",")]
finished = [11, 22, 33] + [0] * 13
books, realm, nxt = int(os.environ.get('VQ_BOOKS', 3)), int(os.environ.get('VQ_REALM', 2)), 3
day, minutes_today = today, 18
last_reading, last_trial, covered = today - 1, today - 1, 0
week = (today + 3) // 7
streak, trial_days, bua, week_days, cp_next = 9, int(os.environ.get('VQ_TRIAL', 0)), 2, 3, 1
cong_phap = [(0x4A1B2C3D, 4)] + [(0, 0)] * 7

payload = struct.pack("<II5I16IIHHBB", lk, minutes, *roots, *finished, day, minutes_today, books, realm, nxt)
payload += struct.pack("<IIIIHBBBB", last_reading, last_trial, covered, week, streak, trial_days, bua, week_days, cp_next)
for h, t in cong_phap:
    payload += struct.pack("<IB", h, t)
version = 2
if os.environ.get('VQ_BEASTS') == '1':
    version = 9
    payload += struct.pack("<8H", 320, 0, 0, 0, 0, 0, 0, 0)  # v3: minutes per công pháp
    payload += struct.pack("<IBB", 0, int(os.environ.get("VQ_LIVES", "0")), 0)  # v4: lives (VQ_LIVES), default none
    # v5: rng, egg roll minutes and misses, bag by grade, two incubators, hộ pháp, yêu đan, beasts.
    payload += struct.pack("<IHB5B", 0x1234567, 35, 2, 3, 1, 0, 0, 0)
    payload += struct.pack("<BHBH", 2, 40, 0, 0)
    beasts = [  # species, grade, level, flags (1 contracted, 2 the old bản mệnh: cleared on load, 4 new), exp
        (2, 1, 7, 1 | 2, 120),
        (1, 0, 10, 1, 0),
        (0, 2, 3, 0, 55),
        (3, 0, 1, 1 | 4, 0),
    ]
    if os.environ.get('VQ_RARE') == '1':  # the beast just hatched is a thú quý (Phượng Hoàng)
        beasts[3] = (8, 3, 1, 1 | 4, 0)
    payload += struct.pack("<BHB", 1, 4, len(beasts))
    for b in beasts + [(0, 0, 0, 0, 0)] * (105 - len(beasts)):
        payload += struct.pack("<BBBBI", *b)
    payload += struct.pack("<B", 2)  # v6: two eggs found since the game was last opened
    # v7: herb roll minutes and misses, herbs, pills (Tụ Khí, -, Hộ Mạch, Bồi Nguyên, Tẩy Tủy),
    # Linh Thú Đan by element, the Tụ Khí day, Hộ Mạch day.
    payload += struct.pack("<HB5B5B5BIBI", 10, 1, 4, 2, 3, 0, 6, 2, 0, 1, 1, 0, 0, 0, 2, 0, 0, 0, 0, 0)
    phap_bao = [0] * 120  # item = (element * 6 + kind) * 4 + grade
    phap_bao[(3 * 6 + 0) * 4 + 0] = 3  # Liệt Hỏa Kiếm, Hạ phẩm
    phap_bao[(0 * 6 + 2) * 4 + 0] = 1  # Canh Kim Thuẫn, Hạ phẩm
    payload += struct.pack("<120B", *phap_bao)
    equipped = (2 * 6 + 5) * 4 + 1  # Huyền Thủy Châu, Trung phẩm
    seen = (1 << 18) | (1 << 17) | (1 << 2)
    slots = [equipped + 1, 0, 0]
    if os.environ.get("VQ_EQUIP"):  # item ids (element * 6 + kind) * 4 + grade, comma-separated
        slots = [int(v) + 1 for v in os.environ["VQ_EQUIP"].split(",")][:3]
        slots += [0] * (3 - len(slots))
    payload += struct.pack("<3BIBB", *slots, seen, 1, (3 * 6 + 0) * 4 + 1)
    payload += struct.pack("<8B", 0, 0, 0, 0, 0, 0, 0, 0)  # công pháp: none forged yet
    # v8: the cultivator's wound, each beast's, the yêu thú waiting (species + 1, grade),
    # encounter roll minutes, linh thạch, battles won.
    payload += struct.pack("<B", int(os.environ.get("VQ_WOUND", "0")))
    payload += struct.pack("<105B", 0, 30, 0, 0, *([0] * 101))
    if os.environ.get("VQ_NO_ENCOUNTERS") == "1":  # none waiting: Động phủ's button breaks through or reincarnates
        payload += struct.pack("<6B", 0, 0, 0, 0, 0, 0)
    else:
        payload += struct.pack("<6B", 10 + 12 + 1, 0, 10 + 5 + 1, 2, 0, 0)  # a Hỏa yêu thú, a Mộc one
    payload += struct.pack("<HIH", 5, int(os.environ.get("VQ_LINH_THACH", "90")), 3)
    # v9: thể lực, no bí cảnh (element + 1, seed, position, tiles stood on), bí cảnh won, cơ duyên.
    payload += struct.pack("<BBIB6BHB", int(os.environ.get("VQ_THE_LUC", "60")), 0, 0, 0, *([0] * 6), 0,
                           int(os.environ.get("VQ_CO_DUYEN", "0")))
    # v10: the lò đan (VQ_LO, default Thanh Đồng Lò). v11: đạo tâm (VQ_DAO_TAM), đốn ngộ today
    # (VQ_DON_NGO=1), no tâm ma beaten.
    version = 11
    payload += struct.pack("<B", int(os.environ.get("VQ_LO", "1")))
    payload += struct.pack("<BIB", int(os.environ.get("VQ_DAO_TAM", "50")),
                           today if os.environ.get("VQ_DON_NGO") == "1" else 0, 0)
    # v12: tông môn (VQ_SECT=<rank>, default not joined); v13: the bí tịch.
    version = 13
    rank = int(os.environ.get("VQ_SECT", "0"))
    if rank:
        quests = [(1, 3, rank, 0, 100, 40), (2, 0, rank, 1, 5, 5), (6, 1 * 3 + 1, rank, 0, 3, 0)]
        items = [2, 0, 0, 0, 3, 0, 1, 0, 0]
        cong_hien = int(os.environ.get("VQ_CONG_HIEN", "180"))
        payload += struct.pack("<BIII", rank, cong_hien, max(420, cong_hien), week)
        for q in quests:
            payload += struct.pack("<BBBBHH", *q)
        payload += struct.pack("<9BBB", *items, 10, 1)
    else:
        payload += struct.pack("<BIII", 0, 0, 0, 0) + bytes(8 * 3) + bytes(9) + struct.pack("<BB", 0, 0)
    payload += struct.pack("<H", int(os.environ.get("VQ_BI_TICH", "0"), 0))
    # v14: linh điền.
    version = 17
    plots = (os.environ.get("VQ_FIELD", "") + ",,").split(",")[:3]
    for plot in plots:
        if not plot:
            payload += bytes(9)
            continue
        element, grown, wilted = plot.split(":")
        flags, wilt_day = (0, 0) if wilted == "-" else (1, today - int(wilted))
        payload += struct.pack("<BBHBI", int(element) + 1, flags, min(960, int(grown) * 2), 0, wilt_day)
    season = int(os.environ.get("VQ_FIELD_SEASON", "2"))
    payload += struct.pack("<IB5B", today, season + 1 if season >= 0 else 0, 0, 0, 0, 0, 0)
    # v15: trận pháp.
    levels = [int(v) for v in (os.environ.get("VQ_FORMATIONS", "") or "0,0,0").split(",")]
    payload += struct.pack("<3B", *(levels + [0, 0, 0])[:3])
    # v16: Trấn Yêu Tháp.
    payload += struct.pack("<B", int(os.environ.get("VQ_TOWER", "0")))
    # v17: đệ tử.
    names = [0x00, 0x25, 0x4A]
    disciples = (os.environ.get("VQ_DISCIPLES", "") + ",,").split(",")[:3]
    for i, d in enumerate(disciples):
        if not d:
            payload += bytes(10)
            continue
        element, realm, errand, linh_khi, errand_minutes = (d.split(":") + ["0"] * 5)[:5]
        payload += struct.pack("<BBBBIH", names[i], int(element) + 1, int(realm), int(errand), int(linh_khi),
                               int(errand_minutes))
    candidate = os.environ.get("VQ_CANDIDATE", "")
    payload += struct.pack("<BB", 0x63 + 1 if candidate else 0, int(candidate) if candidate else 0)
    payload += struct.pack("<IH", 0, int(os.environ.get("VQ_GRADUATED", "0")))
    if os.environ.get("VQ_DT_NEWS") == "1":
        # 3 returns: 6 herbs, 1 yêu đan, 45 linh thạch, 2 items; Bạch Vô Song graduated leaving a Thượng phẩm Hỏa kiếm.
        payload += struct.pack("<BBBHBBB", 3, 6, 1, 45, 2, 0x7F + 1, (3 * 6 + 0) * 4 + 2 + 1)
    else:
        payload += bytes(8)
head = b"VQS1" + struct.pack("<HH", version, len(payload))
body = head + payload
open(out, "wb").write(body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF))
print(len(body) + 4)
