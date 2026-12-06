# Kế hoạch dự án

Danh sách **duy nhất** mọi việc còn lại, việc cần thử trên máy, ý tưởng và quyết định của chủ dự án. Mỗi mục có số
cố định để gọi tên ("làm 12, 15"); mục xong thì chuyển xuống "Đã có / đã xong", không đánh số lại. Chi tiết kỹ thuật
nằm ở các file được dẫn link. Cập nhật lần cuối: 2026-12-06 (main, chưa push: 14-17, 21, 24-26, 29-31, 33-35,
40-42, 77-79 đã gộp; nhắc việc chỉ còn trên Plus). Đối chiếu từng mục với code lần cuối 2026-12-05: mục nào có sẵn thì
chuyển xuống "Đã có trong code", mục có một phần thì chỉ ghi phần còn thiếu.

Ký hiệu: **[nhỏ] / [vừa] / [lớn]** = khối lượng ước tính; **(máy)** = đã có code, chờ thử trên máy thật;
**(một phần)** = code đã có một phần, mục ghi phần còn thiếu.

## A. Lỗi đang mở

Không có lỗi đang mở. (1 - tai nghe Bluetooth không có tiếng - đã sửa 2026-12-05, xem "Đã xong".)

## B. Phát hành

2. **Bản phát hành tiếp theo**: main đã có sách nói MP3, trang pin, hiệu ứng lật trang, tai nghe USB-C, sửa tai nghe
   Bluetooth, công cụ trợ lý, Hỏi AI mới, Desk chạy pin trên Plus, các mục 14-17, 21, 24-26, 29-31, 33-35, 40-42,
   77-79, sửa giao diện (CHANGELOG [Unreleased]). Main chưa push. Chỉ tag khi chủ dự án bảo, nên thử nhóm C trước.
3. **Web flasher**: Plus có Update / Full / Restore / Backup (đã chạy Full và Update trên máy; Restore, Backup only
   chưa thử). Xteink chỉ có Cài đặt + Backup (chưa thử từ trình duyệt); [nhỏ] **thiếu Restore cho Xteink**.

## C. Plus: đã code, chờ thử trên máy

Máy Plus đã cài lại toàn bộ ngày 2026-12-05 (mất NVS): đo lại Panel VCOM (đang 1700 mặc định) và nhập lại Wi-Fi trước.

4. (máy) **Sách nói MP3** (Ứng dụng > Sách nói, `/audiobooks/<sách>/*.mp3`): phát, phát nền + màn khóa, hẹn giờ tắt,
   tốc độ, tiêu đề / bìa ID3, nhớ vị trí.
5. (máy) **Tai nghe / DAC USB-C** (Cài đặt > Đầu ra âm thanh): đo 5 V ở cổng, máy nhận thiết bị, có tiếng.
6. (máy) **Công cụ trợ lý giọng nói**: tra từ, Pomodoro, liệt kê / mở sách - với xiaozhi, Gemini Live, ChatGPT Realtime.
7. (máy) **Hỏi AI mới** (cả X4 Pro): ôn lại truyện, hỏi về trang, dịch trang, từ vựng, ai/cái gì, nghĩa trong câu,
   lưu vào ghi chú - cần key AI thật.
8. (máy) **Tay bấm Bluetooth** (shim NimBLEIdf, đã bật trong env Plus): chưa thử với tay bấm thật.
9. (máy) **Nghe thử bằng tai**: đọc to có giật không, câu trả lời AI đọc to.
10. (máy) **Trang bìa ảo** của sách chưa mở, **tên ngôn ngữ trên phím cách**.
11. (máy) **Game Lua** ngoài 2048, Cờ vua, Dò mìn, Solitaire, Sudoku, Wordle chưa mở trên Plus.
72. (máy) **Desk trên Plus khi chạy pin** (2026-12-05, trên main): bấm nguồn khi bật "Ngủ mở
    Desk" -> Desk tiết kiệm pin, mỗi phút chờ light-sleep rồi khởi động lại vẽ phút mới (chỉ đổi số); bấm ngắn = Desk
    đầy đủ, giữ = tắt máy. Cắm cáp khi pin đầy giờ được nhận (pha sạc của chip sạc). Thử: đồng hồ chạy đúng phút,
    không nháy cả màn, pin tụt bao nhiêu mỗi giờ (`/.crosspoint/desk-battery.csv`).
73. (máy) **Phần cứng Plus 14-17** (2026-12-05, trên main, chưa chạy trên máy): Cài đặt > Hệ thống > Thiết bị >
    "Kiểu chờ" Ngủ nhẹ / **Ngủ sâu** (thức dậy, sáng màn, mở lại sách, hao pin qua đêm so với ngủ nhẹ) và "Tiết kiệm
    điện CPU" (tắt mặc định; 80 MHz khi rảnh, đổi tốc độ PSRAM cùng lúc - xem có treo / hỏng trang không khi đọc,
    quét thư viện, đọc to, USB Drive). Hai cờ build: `FREEINK_EPDIY_S31_PAIR_LUT` (bảng tra nhanh của PR #166, tốn
    64 KB RAM trong) và `FREEINK_EPDIY_PCLK_BACKOFF` (hạ xung 20 -> 10 MHz khi thiếu dữ liệu quét). So sánh PR #166 /
    #4277: metalio-e-ink4-plus.md "Pixel lookup, pixel clock, deep sleep, CPU clock".
74. (máy) **Đọc sách 24, 26, 34, 35** (2026-12-06, trên main): Tìm trong sách (menu > Thêm > Tìm trong sách, không
    dấu, tối đa 50 kết quả - thử trên X3 với sách lớn: bộ nhớ, tốc độ, nhảy đúng trang); chú thích hiện dạng tấm trượt
    (trang còn thấy phía trên, chế độ tối); Tra từ khi chưa có từ điển báo cách cài / chọn (chạm, nút, menu); EPUB bị
    cắt ZIP mở được (danh sách file dựng lại, lưu ở `/.crosspoint/zip-repair/`).
75. (máy) **Ghi chú và thống kê 29, 30, 33** (2026-12-06, trên main): `/notes/<tên sách>.md` tự ghi lại sau mỗi
    lần thêm / xóa đoạn trích, đánh dấu (xem độ trễ trên X3 với sách nhiều đoạn trích); Đánh dấu & Đoạn trích > "Xuất
    tất cả ra /notes", "Nhập đoạn trích Kindle" (thử một My Clippings.txt thật); ghi chú từ Hỏi AI / trợ lý hiện trong
    danh sách và nhảy đúng trang; Thống kê đọc > "30 ngày qua". Còn mở: câu bị ngắt sang trang sau gửi AI bị cụt.
76. (máy) **Hiển thị 21, 25, 31** (2026-12-06, trên main): Độ đậm chữ thêm **Đậm nét / Đậm nét hơn** (làm dày nét,
    không đổi dàn trang - xem chữ có dính nhau không); "Dòng kẻ" thành **Nền trang**: dòng / ô / chấm, 3 mức; ảnh JPEG
    progressive đủ nét trên X4 Pro và Plus (ảnh lớn có thể mất vài giây); đọc trước trang kế khi rảnh (X4 Pro, Plus).
    Chưa làm được: dựng trang kế ngay trong lúc màn hình làm mới (khóa SPI giữ suốt lần làm mới). Lưu ý: firmware cũ
    hơn không đọc được cài đặt sách có giá trị mới (hạ cấp thì mất cài đặt của sách đó).
77-79. (máy) **Việc mới 2026-12-06** (trên main): thanh trạng thái trình đọc trên Plus nằm gọn trong màn (chỗ dành
    cho chữ theo cỡ font 34 px, X3/X4 không đổi); menu kéo xuống có điều khiển sách nói khi sách đang mở (tên + trạng
    thái - chạm mở trình phát; chương trước, -30 s, phát/dừng, +30 s, chương sau); nút AI (BOOT) mở trợ lý từ mọi màn,
    trong sách kèm trang (Cài đặt > Điều khiển > "Nút AI mở trợ lý", bật mặc định; trên màn trợ lý vẫn là Chọn).
80. (máy) **Trợ lý và thời gian 40-42** (2026-12-06, trên main): **Nhắc việc và báo thức, chỉ trên Plus** (chủ dự
    án 2026-12-06: X3/X4 không loa, ngủ là mất nguồn; cờ `CROSSINK_REMINDERS`). Tạo ở Cài đặt > Hệ thống > Desk >
    "Nhắc việc và báo thức", sửa `/.crosspoint/reminders.txt` từ máy tính, hoặc nói với trợ lý; Desk hiện cái kế tiếp;
    đến giờ hiện cả màn với Hoãn 10 phút / Tắt, kêu loa + rung, đèn nháy; thức dậy từ chờ nhẹ, ngủ sâu và Desk tiết
    kiệm pin. Trợ lý: đặt / liệt kê / hủy báo thức bằng giọng; ghi chú giọng nói khi không mở sách vào
    `/notes/voice-notes.md`; chế độ "Phiên dịch (Việt – English)". Thử: chuông, rung, đèn; thức dậy đúng giờ; dịch.
12. (máy) **Kiểm tra dài hạn**: PSRAM còn nguyên sau hàng trăm lần thức dậy từ chế độ chờ; lỗi SHA khi nối Wi-Fi WPA.

## D. Plus: phần cứng, độ bền

19. [lớn] **Game Boy trên Plus**: quét xung từng điểm ảnh (~30 lần/s ước tính).
20. [nhỏ] **Sạc nhanh hơn** (dpReader có vẻ ghi chip sạc) - hiện cấm ghi chip sạc ngoài ngoại lệ OTG; chỉ làm nếu chủ
    dự án đồng ý.

## E. Đọc sách (mọi máy trừ khi ghi chú)

23. [nhỏ] (một phần) **Cử chỉ**: đã có giữ giữa trang = chọn từ / từ điển và hành động cho vuốt mép; thiếu hành động
    "nhảy 10 trang", "đánh dấu" cho vuốt mép, giữ mép dưới = đánh dấu.
27. [nhỏ] (một phần) **Tiến độ trên từng bìa** ở lưới Thư viện: hiện chỉ sách đang chọn hiện %, danh sách có dấu
    hoàn thành.

## F. Âm thanh, AI, giọng nói (Plus trừ khi ghi chú)

37. [nhỏ] (một phần) **Ngắt câu riêng cho tiếng Việt** khi đọc to (giọng Việt S/M và tự nhận tiếng Việt đã có).
38. [vừa/lớn] **Sách EPUB 3 có giọng đọc sẵn** (Media Overlay MP3/M4A, sáng câu đang đọc) (EchoPoint).
43. [vừa] **Plus làm loa Bluetooth** (mode 3 của chip: điện thoại phát qua Plus).
44. [nhỏ] (một phần) **Sách nói**: dòng "Âm thanh ra" trong trình phát mới chỉ hiển thị - cho đổi ngay tại đó (cả
    USB-C); tên chương từ khung ID3 CHAP/CTOC.

## G. Chế độ chờ, điều khiển, hệ thống

45. [nhỏ] (một phần) **Vẽ đồng hồ, pin, % đã đọc lên ảnh chờ tự chọn**: ảnh `.bmp` tự chọn đã có (Tùy chỉnh).
46. [nhỏ] **Từ của ngày trên màn hình chờ** (thẻ sách đang đọc kèm % đã có ở các kiểu Tối giản / Thống kê).
47. [nhỏ] (một phần) **Bấm nguồn 2 lần để khóa / mở**: đã có Khóa nhanh (gán cho bấm nguồn ngắn hoặc Nguồn+Lên).
48. [nhỏ] (một phần) **Tay bấm Bluetooth**: đã có học nút cho 8 điều khiển; thiếu mẫu cài sẵn (Free 2, Free3-R,
    Smart 1-E, HBTR002-X, HBTR003-X, JX-11) và gán nút cho hành động (đèn, khóa, làm mới, chụp màn hình).
49. (máy) **Phím chạm phía trước khi tắt cảm ứng**: code chỉ chặn chúng khi Khóa nhanh / màn khóa sách nói, nên chắc
    vẫn chạy khi tắt cảm ứng - thử trên máy.
51. [nhỏ] (một phần) **Đèn nền dịu hơn ở mức thấp**: đã có đường cong gamma cố định; thiếu tinh chỉnh vùng thấp.
52. [nhỏ] (một phần) **Gửi phản hồi kèm log lên mạng; QR trên trang Giới thiệu**: "Xuất" thông tin hỗ trợ ra thẻ đã có.
53. [vừa/lớn] **Chọn kiểu màn hình chính** (Mikeung có 12 kiểu).
54. [vừa] **Desk**: trang ngang khi dựng máy nằm ngang; dải "đang đọc và việc cần làm".

## H. Mạng và nội dung

57. [nhỏ] (một phần) **Tải firmware lên qua trang web** (`POST /ota`): Kiểm tra cập nhật từ GitHub có SHA-256 và cập
    nhật từ thẻ đã có.
58. [vừa] **Chơi Lua hai máy qua ESP-NOW** (`smudge.link_*`; ESP-NOW hiện chỉ dùng cho Gửi sách gần đây).
59. [vừa] **Danh sách việc cần làm trên Desk; lịch ICS** (app Lua Notes là checklist riêng, không trên Desk).
60. [vừa] (một phần) **Ôn từ vựng kiểu FSRS** từ các từ đã tra (danh sách từ đã tra đã có) - có thể là app Lua.
61. [lớn] (một phần) **OneDrive, bot Telegram, cổng web đẩy sách** (đã có OPDS, Calibre Wireless, tải lên qua web,
    WebDAV, gửi sách giữa hai máy).

## I. Game Lua (chi tiết: [game-ideas.md](docs/development/game-ideas.md))

62. [vừa] **Thêm vào Logic Puzzles**: KenKen, Nurikabe, Masyu, Star Battle (X3 gần giới hạn ~64 KB).
63. [nhỏ] **Peg Solitaire** (bàn Anh và châu Âu).
64. [nhỏ] **Cược gấp đôi cho Backgammon, Texas Hold'em, Cribbage, Gin Rummy**; Cờ vây đã có cỡ 9x9, thiếu chế độ nhanh.

## J. Bộ nhớ (chi tiết: [memory-optimization-plan.md](docs/development/memory-optimization-plan.md))

66. [vừa] **D** ngăn xếp render sang PSRAM, **E** RAM mất sau một vòng Wi-Fi (X4 Pro), **F/G** bảng glyph và bảng i18n
    nhỏ hơn. Flash hiện (2026-12-06): X3 93,1%, X4 Pro 91,0%, Plus 91,1%.

## K. Chờ chủ dự án quyết

68. **Theme**: biến thể Inkdex, theme trên thẻ, bố cục riêng (2026-12-04: chưa cần).
69. **Thanh trạng thái trình đọc** vẫn kiểu cũ (BaseTheme); vài khoảng cách trong
    [ui-audit-2026-12.md](docs/development/ui-audit-2026-12.md). (Thanh trượt giãn dòng / lề đã sang kiểu Ink.)
71. **Hai màn chưa theo kiểu Inkdex**: Kiểm tra cập nhật (dùng giao diện chung) và menu cài đặt trong game Game Boy
    (vẽ tay) - chưa xem lại.

## Đã có trong code (đối chiếu 2026-12-05, bỏ khỏi danh sách việc)

- 13. Cấp nguồn màn hình an toàn: chờ sau WAKEUP, chờ PWR_GOOD 200 ms, thử lại 3 lần có tắt nguồn
  (`BoardMetalioPlus.cpp` `panelPowerOn`, có host test).
- 22. Vuốt phải để lùi trang, chạm 1/3 trái để lùi (Cài đặt "Trang sau / Trang trước": Chạm và vuốt...).
- 26. Tự lật trang (theo từng sách); tìm sách trong Thư viện không phân biệt dấu.
- 28. Chế độ tối (chữ trắng nền đen) - Cài đặt và Thao tác nhanh.
- 32. Lưu sẵn danh sách Thư viện (`/.crosspoint/library.idx`, có Quét lại).
- 36. Đổi tốc độ đọc to giữ cao độ (Sonic, 0,75x - 2x).
- 37. Giọng đọc tiếng Việt và Việt + Anh (S / M), tự nhận tiếng Việt.
- 50. Chụp màn hình lưu vào `/screenshots/` (gán nút Nguồn hoặc Nguồn+Xuống).
- 55. ID sách kiểu KOReader (MD5 từng phần) trong Đồng bộ KOReader.
- 56. Tải file từ thẻ qua Wi-Fi (trang quản lý file, WebDAV).
- 18. Lắc / hất cổ tay để lật trang: "Lật trang bằng cách nghiêng" bắt cú hất nhanh (từ 270°/s, HalTiltSensor), trên Plus
  dùng SC7A20H (chủ dự án xác nhận 2026-12-05).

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

- 2026-12-06: nhắc việc và báo thức trên X3/X4, X4 Pro, X4 Classic (chỉ giữ trên Plus).
- 2026-12-05: 4G và camera trên Plus (nghiên cứu giữ trong metalio-e-ink4-plus.md); chế độ làm mới Rõ / Cân bằng /
  Nhanh; mã hóa TXT tiếng Việt cũ (TCVN3, VNI, Windows-1258); vẽ Lua nhanh hơn; tắt Plugins trên X3.
- 2026-12-05: nghe sách nói không tính giờ đọc cho Pokémon (có thể gian lận).
- 2026-12-05: 39 đọc chương bằng giọng của nhà cung cấp AI.
- 2026-12-05: 65 Sokoban và trò chơi chữ; 67 dịch chữ trong app Lua (giữ tiếng Anh); 70 xóa ba nhánh chưa gộp
  (feat/pokemon-lazy-ram bec14e9a3, feat/reader-speed-1 59bf66ab8, fix/x3-ota 8a7f6e9ee - khôi phục được bằng SHA).

## Đã xong

- **2026-12-06 (main, chưa push, chưa thử trên máy - xem C 72-80)**: Desk chạy pin trên Plus (nút nguồn không còn
  ngủ); phần cứng Plus 14-17 (Ngủ sâu, Tiết kiệm điện CPU, bảng tra điểm ảnh, hạ xung màn khi lỗi quét); đọc sách 24,
  26, 34, 35 (tìm trong sách, chú thích dạng tấm, tra từ khi chưa có từ điển, sửa EPUB hỏng ZIP); ghi chú và thống kê
  29, 30, 33 (`/notes/*.md`, nhập Kindle, 30 ngày); hiển thị 21, 25, 31 (chữ đậm nét, nền trang, JPEG progressive,
  đọc trước trang); trợ lý và thời gian 40-42; 77 thanh trạng thái Plus, 78 điều khiển sách nói trong menu kéo xuống,
  79 nút AI mở trợ lý. Kiểm tra: X3, X4 Pro, Plus build được, 2930 host test qua.
- **2026-12-05 tối (đã push)**: sửa tai nghe Bluetooth trên Plus (lỗi mở 1 của v2.4.0): theo đúng cách của EchoPoint,
  chủ dự án đã nghe sách nói qua tai nghe.
- **2026-12-05 (main, chưa phát hành)**: sách nói MP3 trên Plus; trang pin chỉ đọc (thử trên máy: 100%, 1835 mAh, chai
  100%, hiện sạc / xả, tia sét ở thanh trạng thái); hiệu ứng lật trang (thử trên máy: ổn); tai nghe USB-C; công cụ trợ
  lý; Hỏi AI làm lại; nhãn tab "Sách", ngày kiểu Việt, danh sách không bị ép nhãn; site tiếng Việt là site chính + /en/,
  ảnh hai ngôn ngữ; web flasher sửa cho ROM S31; phát hành v2.3.1, v2.4.0 (tai nghe Bluetooth); xóa nhánh đã gộp;
  user-guide mục Thư viện.
- **2026-12-04**: Plus GL16V / GC16 (chữ đều, hết bóng); phím chạm phía trước; rung; tắt máy sau thời gian chờ; xoay
  tự động, nghiêng lật trang, chụm phóng chữ, Telex, ảnh EPUB, USB Drive cho điện thoại, trang bìa ảo; hiệu chỉnh VCOM;
  sửa RTC; Thư viện chỉ quét `/book(s)`; cắt font + font trên thẻ từ repo riêng; trang PC của Desk "+N ổ".
- Trước đó: xem CHANGELOG.md.
