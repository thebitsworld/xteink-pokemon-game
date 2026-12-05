# Kế hoạch dự án

Danh sách **duy nhất** mọi việc còn lại, việc cần thử trên máy, ý tưởng và quyết định của chủ dự án. Mỗi mục có số
cố định để gọi tên ("làm 12, 15"); mục xong thì chuyển xuống "Đã xong", không đánh số lại. Chi tiết kỹ thuật nằm ở
các file được dẫn link. Cập nhật lần cuối: 2026-12-05 (main tại 7969ba9d7, sau v2.4.0).

Ký hiệu: **[nhỏ] / [vừa] / [lớn]** = khối lượng ước tính; **(máy)** = đã có code, chờ thử trên máy thật;
**(ý tưởng)** = chưa có code.

## A. Lỗi đang mở

1. **Plus: tai nghe Bluetooth kết nối được nhưng Đọc to báo "không tìm thấy loa"** (v2.4.0). Nghi: đo xung I2S theo
   RX trong mode 2 (EchoPoint đo TX), thiếu thời gian chờ sau AT+PP=1, không có bước đánh thức / kết nối lại. Hướng mới
   (EchoPoint 2026-12-05): giữ kênh I2S mở suốt phiên đọc to, báo "Đang kết nối tai nghe…" thay vì im lặng. Bước tiếp:
   bản test `CROSSINK_SERIAL_INPUT`, cắm máy, đọc log `[BTHS]` / PlusAudio rồi sửa. Chi tiết: CLAUDE.md "OPEN BUG".

## B. Phát hành

2. **Bản phát hành tiếp theo**: main đã có sách nói MP3, trang pin, hiệu ứng lật trang, tai nghe USB-C, công cụ trợ lý,
   Hỏi AI mới, sửa giao diện (CHANGELOG [Unreleased]). Chỉ tag khi chủ dự án bảo, nên thử nhóm C trước.
3. **Web flasher**: đã chạy Full install và Update trên máy Plus. Chưa thử: Restore, Backup only, nạp Xteink từ trình
   duyệt.

## C. Plus: đã code, chờ thử trên máy

Máy Plus đã cài lại toàn bộ ngày 2026-12-05 (mất NVS): đo lại Panel VCOM (đang 1700 mặc định) và nhập lại Wi-Fi trước.

4. (máy) **Sách nói MP3** (Ứng dụng > Sách nói, `/audiobooks/<sách>/*.mp3`): phát, phát nền + màn khóa, hẹn giờ tắt,
   tốc độ, tiêu đề / bìa ID3, nhớ vị trí.
5. (máy) **Tai nghe / DAC USB-C** (Cài đặt > Đầu ra âm thanh): thử theo thứ tự: đo 5 V ở cổng, máy nhận thiết bị, có
   tiếng. Dùng ngoại lệ OTG của chip sạc. Chi tiết: metalio-e-ink4-plus.md "USB-C earbuds".
6. (máy) **Công cụ trợ lý giọng nói**: tra từ, Pomodoro, liệt kê / mở sách - thử với xiaozhi, Gemini Live, ChatGPT
   Realtime.
7. (máy) **Hỏi AI mới** (cả X4 Pro): ôn lại truyện, hỏi về trang, dịch trang, từ vựng, ai/cái gì, nghĩa trong câu,
   lưu vào ghi chú - cần key AI thật.
8. (máy) **Tay bấm Bluetooth** (shim NimBLEIdf): chưa thử với tay bấm thật.
9. (máy) **Nghe thử bằng tai**: đọc to có giật không, câu trả lời AI đọc to.
10. (máy) **Trang bìa ảo** của sách chưa mở, **tên ngôn ngữ trên phím cách**.
11. (máy) **Game Lua** ngoài 2048, Cờ vua, Dò mìn, Solitaire, Sudoku, Wordle chưa mở trên Plus.
12. (máy) **Kiểm tra dài hạn**: PSRAM còn nguyên sau hàng trăm lần thức dậy từ chế độ chờ; lỗi SHA khi nối Wi-Fi WPA
    (chỉ khi nối mạng hỏng).

## D. Plus: phần cứng, độ bền (rút từ firmware khác)

13. [nhỏ] **Cấp nguồn màn hình an toàn hơn** (hãng, `docs/epd-spv-investigation.en.md`): sau WAKEUP của TPS65185 chờ
    rồi mới I2C, chờ PWR_GOOD tối đa 200 ms, lỗi thì tắt bật lại và thử lại.
14. [nhỏ] **Đọc PR FreeInk SDK #166** (bảng tra cặp điểm ảnh cho S31, hàng đợi dòng) và CrossPoint #4277 (Plus +
    phóng to giao diện), so với EpdiyLcd của mình.
15. [nhỏ] **Dự phòng thiếu dữ liệu quét** (mogo): hạ xung 20 -> 12 MHz khi "line buffer underrun", rồi tăng lại.
16. [nhỏ] **Ngủ sâu thật trên S31** (Mikeung PATCHES.md #35): bộ nhớ RMT tắt sau ngủ sâu làm màn hình đứng; phải ép
    bật lại. Đánh thức bằng ext1 từ chân INT của TCA9555. Cần nếu chuyển chế độ chờ sang ngủ sâu.
17. [vừa] **Chính sách xung CPU** của hãng (`power_policy_cpu.cc`, v2.0.86) - lần trước hạ xung khi rảnh làm treo máy.
18. [vừa] **Lắc máy để lật trang** (SC7A20H, nghỉ 0,6 s).
19. [lớn] **Game Boy trên Plus**: quét xung từng điểm ảnh (~30 lần/s ước tính). inkdesk: dither 4x4 trên DU đen trắng
    (~4 hình/s), quét xung 52-62 lần/s nhưng giật hơn.
20. [nhỏ] **Sạc nhanh hơn** (dpReader có vẻ ghi thanh ghi chip sạc) - hiện cấm ghi chip sạc ngoài ngoại lệ OTG; chỉ
    làm nếu chủ dự án đồng ý.

## E. Đọc sách (mọi máy trừ khi ghi chú)

21. [nhỏ] **Chữ đậm kiểu Kindle** (Mikeung `ttf_font.c`, MIT): tăng độ phủ + làm dày nét; giúp chữ đều màu trên Plus.
22. [nhỏ] **Vuốt phải (cả chéo) để lùi trang; 1/4 màn trái = chạm lùi** (dpReader).
23. [nhỏ] **Cử chỉ**: vuốt dài ở mép = nhảy 10 trang, giữ mép dưới = đánh dấu, giữ giữa trang = từ điển.
24. [nhỏ] **Tự sửa EPUB hỏng** (ZIP thiếu mục lục cuối, trùng id stylesheet) (mogo).
25. [nhỏ] **Nền trang** kẻ ô / chấm (mogo).
26. [nhỏ] **Tự lật trang; tìm kiếm không dấu** (metalio-home).
27. [nhỏ] **Huy hiệu tiến độ trên bìa** (mogo).
28. [vừa] **Chế độ đọc ban đêm** (chữ trắng nền đen, dạng sóng GL16 riêng, tắt khử răng cưa / ảnh / hiệu ứng) (mogo).
29. [vừa] **Highlight kèm ghi chú xuất ra `/notes/<tên>.md`; xuất `My Clippings.txt` kiểu Kindle** (inkdesk).
30. [vừa] **Ghi chú lưu từ Hỏi AI / trợ lý hiện trong Đánh dấu & Đoạn trích**; câu bị ngắt sang trang sau gửi AI bị cụt.
31. [vừa] **JPEG progressive trong EPUB; dựng trang kế trong lúc màn hình làm mới** (Mikeung, witchhunt).
32. [vừa] **Lưu sẵn danh sách Thư viện / Thư mục** để mở tức thì (dpReader).
33. [vừa] **Thống kê đọc**: thời gian còn lại của cuốn sách, biểu đồ 30 ngày.
34. [nhỏ] **Mục từ điển báo "chưa cài từ điển"** thay vì không làm gì.
35. [nhỏ] **Ghi chú chân trang dạng tấm trượt** (witchhunt).

## F. Âm thanh, AI, giọng nói (Plus trừ khi ghi chú)

36. [nhỏ] **Đổi tốc độ đọc to không méo giọng** (Sonic, eFlower `lib/sonic`, MIT).
37. [vừa] **Giọng tiếng Việt cho đọc to**; cách ngắt câu tiếng Việt (EchoPoint, eFlower).
38. [vừa/lớn] **Sách EPUB 3 có giọng đọc sẵn** (Media Overlay MP3/M4A, sáng câu đang đọc) (EchoPoint).
39. [vừa] **Đọc chương bằng giọng của nhà cung cấp AI**.
40. [vừa] **Nhắc việc và báo thức bằng giọng nói**, hẹn giờ thức dậy từ chế độ chờ, loa reo hoặc đèn nháy.
41. [nhỏ] **Ghi chú bằng giọng nói** ("ghi chú: …"), trong sách thành ghi chú của trang.
42. [vừa] **Phiên dịch trực tiếp Việt ⇄ Anh** trên màn trợ lý.
43. [vừa] **Plus làm loa Bluetooth** (mode 3 của chip: điện thoại phát qua Plus).
44. [vừa] **Sách nói**: đổi đầu ra ngay trong trình phát (giờ chỉ ở Cài đặt), tên chương ID3 ngoài tên file.

## G. Chế độ chờ, điều khiển, hệ thống

45. [nhỏ] **Màn hình chờ từ ảnh `.bmp` của người dùng, có đồng hồ, pin, % đã đọc** (Mikeung `sleepui.c`).
46. [nhỏ] **Từ của ngày / sách đang đọc trên màn hình chờ** (inkdesk).
47. [nhỏ] **Bấm nguồn 2 lần để khóa / mở; màn khóa trên pin thức mỗi 30 s** (mogo).
48. [nhỏ] **Tay bấm Bluetooth**: cài sẵn 5 mẫu của hãng (Free 2, Free3-R, Smart 1-E, HBTR002-X, HBTR003-X) và JX-11;
    thêm thao tác bật đèn, khóa, làm mới màn hình, chụp màn hình.
49. [nhỏ] **Phím chạm phía trước vẫn chạy khi khóa cảm ứng** (dpReader).
50. [nhỏ] **Chụp màn hình lưu vào thẻ** từ giao diện (mogo).
51. [nhỏ] **Đèn nền dịu hơn ở mức thấp** (dpReader).
52. [nhỏ] **Gửi phản hồi kèm log; trang Giới thiệu có QR tới web flasher** (dpReader).
53. [vừa/lớn] **Chọn kiểu màn hình chính** (Mikeung có 12 kiểu).
54. [vừa] **Desk**: trang ngang khi dựng máy nằm ngang (cảm biến gia tốc); dải "đang đọc và việc cần làm".

## H. Mạng và nội dung

55. [nhỏ] **ID sách kiểu KOReader** (MD5 từng phần) để đồng bộ tương thích (Mikeung `docmd5.c`).
56. [nhỏ] **Tải file từ thẻ qua Wi-Fi** (mogo).
57. [vừa] **OTA theo manifest JSON có SHA-256, `POST /ota` trên trang web** (Mikeung `otaupd.c`).
58. [vừa] **Chơi Lua hai máy qua ESP-NOW** (caro, cờ tướng, tiến lên) (inkdesk `peer_link`); Metalio đấu với Xteink.
59. [vừa] **Danh sách việc cần làm** (Markdown trên thẻ, sửa từ máy tính) và **lịch ICS** trên Desk.
60. [vừa] **Học tiếng Anh lặp lại ngắt quãng (FSRS)** từ các từ đã tra và câu trả lời Từ vựng / Nghĩa của Hỏi AI
    (thingsos-vocab, metalio-wordcard) - có thể là app Lua.
61. [lớn] **Đồng bộ OneDrive một chiều; đẩy sách qua cổng web; bot Telegram gửi sách** (Mikeung, inkdesk).

## I. Game Lua (chi tiết: [game-ideas.md](docs/development/game-ideas.md))

62. [vừa] **Thêm vào Logic Puzzles**: KenKen, Nurikabe, Masyu, Star Battle (X3 gần giới hạn ~64 KB).
63. [nhỏ] **Peg Solitaire** (bàn Anh và châu Âu).
64. [nhỏ] **Sau này**: cược gấp đôi cho Backgammon, Texas Hold'em, Cribbage, Gin Rummy, Cờ vây 9x9 nhanh.
65. **Cần dữ liệu trước**: Sokoban (bộ màn có giấy phép), trò chơi chữ (cần danh sách từ, bản tiếng Việt riêng).

## J. Bộ nhớ (chi tiết: [memory-optimization-plan.md](docs/development/memory-optimization-plan.md))

66. [vừa] **D** ngăn xếp render sang PSRAM, **E** RAM mất sau một vòng Wi-Fi (X4 Pro), **F/G** bảng glyph và bảng i18n
    nhỏ hơn. Flash hiện: X3 92,1%, X4 Pro 90,0%, Plus 89,8%.

## K. Chờ chủ dự án quyết

67. **Cơ chế dịch cho app Lua** (2026-12-04: tạm giữ tiếng Anh).
68. **Theme**: biến thể Inkdex, theme trên thẻ, bố cục riêng (2026-12-04: chưa cần).
69. **Kiểu cũ còn sót**: thanh trượt của trình đọc (giãn dòng, lề), thanh trạng thái trình đọc, vài khoảng cách trong
    [ui-audit-2026-12.md](docs/development/ui-audit-2026-12.md).
70. **Nhánh chưa gộp trên GitHub**: feat/pokemon-lazy-ram, feat/reader-speed-1, fix/x3-ota - giữ hay xóa.
71. **Màn chưa xem lại từ khi có Inkdex** (không vào được trên giả lập): Kiểm tra cập nhật, cài đặt trong game Game Boy.

## Nguồn tham khảo (firmware cho Metalio Plus, xem lại 2026-12-05)

| Repo | What it is | Licence | Last seen |
|---|---|---|---|
| CloudZao/Metalio-E-INK4-Plus | vendor firmware (v2.0.86 on 2026-12-01) | MIT, epdiy LGPL-3.0 | 2026-12-05 |
| thebitsworld/inkdesk-metalio | our own ESP-IDF firmware (WSL `~/inkdesk-metalio`, ROADMAP.md) | ours | 2026-12-01 |
| Mikeung/metalio-4plus-firmware | Vietnamese UI, 0.9.1 (`work-gd2/tiles_skel/`) | MIT (README) | 2026-12-05 |
| bartiprime/metalio-crosspoint-public | CrossPoint on the Plus | MIT | 2026-11-18 |
| hva-org/echopoint `feat/metalio-eink4-plus` | read aloud, audiobooks, headphones; release plus-2.2.0-echo.1 | MIT (notices) | 2026-12-05 |
| chopper1026/mogo-e4p | own reader, v1.2.8 | non-commercial since rc93: ideas only | 2026-12-05 |
| trungtypo-png/witchhunt-reader | reader for the Plus | MIT | 2026-11-30 |
| trungtypo-png/eFlower | read aloud (vtts + Sonic, server TTS) | MIT | 2026-12-02 |
| dephia31/dpReader31 | Vietnamese reader, v1.8.8, binaries only | own licence: ideas only | 2026-12-05 |
| wegooo-cell/Metalio-S31-kiikoread | kiikoread port (tarballs) | Apache-2.0 for SPDX-tagged files | 2026-10-21 |
| SuSd-1/thingsos-vocab, chenhanlin1985-cell/metalio-wordcard | vocabulary trainers with FSRS | Apache-2.0 / MIT | 2026-11 |
| duongdo-openclaw/metalio-home | Vietnamese UI, simulator only | none: ideas only | 2026-11-21 |
| TaoRone/Metalio-E-Ink4-Plus-TingQuS1 | vendor fork, Chinese online books | MIT | 2026-11-08 |
| Upstream PRs | CrossPoint #4277 (UI scaling + Plus), FreeInk SDK #166 (Plus board) | MIT | open 2026-12-03 |

Repo tên "Metalio E-INK4" khác (Doceink, weibaohui, MoJi, spinachx64) là cho máy E-INK4 3,97", không phải Plus.
Vị trí mã từng ý ở firmware gốc: [inkdesk-backlog.md](docs/development/inkdesk-backlog.md) và
[metalio-e-ink4-plus.md](docs/development/metalio-e-ink4-plus.md). mogo, dpReader, metalio-home chỉ lấy ý tưởng.

## Đã bỏ (quyết định của chủ dự án)

- 2026-12-05: 4G và camera trên Plus (nghiên cứu giữ trong metalio-e-ink4-plus.md); chế độ làm mới Rõ / Cân bằng /
  Nhanh; mã hóa TXT tiếng Việt cũ (TCVN3, VNI, Windows-1258); vẽ Lua nhanh hơn; tắt Plugins trên X3.
- 2026-12-05: nghe sách nói không tính giờ đọc cho Pokémon (có thể gian lận).

## Đã xong

- **2026-12-05 (main, chưa phát hành)**: sách nói MP3 trên Plus; trang pin chỉ đọc (thử trên máy: 100%, 1835 mAh, chai
  100%, hiện sạc / xả, tia sét ở thanh trạng thái); hiệu ứng lật trang (thử trên máy: ổn); tai nghe USB-C; công cụ trợ
  lý; Hỏi AI làm lại; nhãn tab "Sách", ngày kiểu Việt, danh sách không bị ép nhãn; site tiếng Việt là site chính + /en/,
  ảnh hai ngôn ngữ; web flasher sửa cho ROM S31; phát hành v2.3.1, v2.4.0 (tai nghe Bluetooth); xóa nhánh đã gộp;
  user-guide mục Thư viện.
- **2026-12-04**: Plus GL16V / GC16 (chữ đều, hết bóng); phím chạm phía trước; rung; tắt máy sau thời gian chờ; xoay
  tự động, nghiêng lật trang, chụm phóng chữ, Telex, ảnh EPUB, USB Drive cho điện thoại, trang bìa ảo; hiệu chỉnh VCOM;
  sửa RTC; Thư viện chỉ quét `/book(s)`; cắt font + font trên thẻ từ repo riêng; trang PC của Desk "+N ổ".
- Trước đó: xem CHANGELOG.md.
