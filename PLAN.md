# Kế hoạch dự án

Danh sách **duy nhất** mọi việc còn lại, việc cần thử trên máy, ý tưởng và quyết định của chủ dự án. Mỗi mục có số
cố định để gọi tên ("làm 12, 15"); mục xong thì chuyển xuống "Đã có / đã xong", không đánh số lại. Chi tiết kỹ thuật
nằm ở các file được dẫn link. Cập nhật lần cuối: 2026-12-17 (180 TTF đầy đủ mọi máy có PSRAM; 185 font giao diện Plus gọn lại, nén, giải nén lên PSRAM: đã làm; Hỏi AI bật lại trên Plus - 184). Trước đó 2026-12-16 (bỏ Hỏi AI mọi máy, Plus giữ trợ lý - 184; 178 hướng dẫn bắt đầu đã làm; phát hành v2.12.0; 177 cỡ chữ giao diện Nhỏ; 175-176 đồng bộ ngày giờ: thêm rồi bỏ, máy thật đã đồng bộ được; 157 sửa (Plus Hôm nay 1,45 -> 0,42 s), 158 làm (X3 bìa đi tiếp sau khi bị dừng); bỏ các nhãn "chưa phát hành" đã cũ). Trước đó 2026-12-15 (mục P 161-174: học từ CrossPoint 2.1.0; v2.11.1 sửa đồng bộ giờ). Trước đó cùng ngày (dọn tài liệu trước v2.11.0: việc còn mở trong CLAUDE.md chuyển vào đây thành 159-160; Thư viện quét tiếp, hiện sách dần, mở tệp theo vị trí đã nhớ - 153; mới 156-158). Trước đó 2026-12-14 (bìa sách một kích thước, tạo khi mở sách, log RAM 150). Đối chiếu từng mục với code lần cuối 2026-12-05: mục nào có sẵn thì
chuyển xuống "Đã có trong code", mục có một phần thì chỉ ghi phần còn thiếu.

Ký hiệu: **[nhỏ] / [vừa] / [lớn]** = khối lượng ước tính; **(máy)** = đã có code, chờ thử trên máy thật;
**(một phần)** = code đã có một phần, mục ghi phần còn thiếu.

## A. Lỗi đang mở

(1 - tai nghe Bluetooth không có tiếng - đã sửa 2026-12-05, xem "Đã xong".)

148. [nhỏ] **Smoke test X4 Pro dừng ở "Recently Opened built the missing Library index"** (thấy 2026-12-13): bước
     RecentLibrary của `SimulatorSmokeTest` mong chỉ mục Thư viện chưa được dựng, nhưng quét ngầm (`library_scan`,
     v2.9.1) dựng nó trong lúc chờ. Cần sửa bước kiểm tra cho hợp với quét ngầm (không phải lỗi của máy).
179. [nhỏ] **Smoke test X3 `--release-notes` và `--lua-apps` hỏng từ trước** (thấy 2026-12-16, đã hỏng ở v2.11.1 và
     v2.12.0, không do 178): release-notes - Xác nhận ở Cài đặt > Hệ thống > Cập nhật không mở "Có gì mới" trong
     smoke ("Expected current activity: ReleaseNotes"), dù làm bằng tay trên giả lập thì mở được; lua-apps - ô đầu
     của Ứng dụng giờ là Pokémon nên Xác nhận không mở Trình chiếu ("Expected current activity: Slideshow"). Cần sửa
     kịch bản test. Cùng ngày: v2.12.0 thiếu 1 chỗ trong `BASE_SETTINGS_CAPACITY` cho Cỡ chữ giao diện (smoke báo
     "Base settings allocation mismatch"; chỉ cấp phát lại, không hỏng gì trên máy) - đã sửa ở main. Còn: smoke
     X3 / X4 Pro tuyến cơ bản (không cờ) dừng ở "Full Library did not build its deferred index" (đã hỏng ở 53242d2ca,
     trước đợt 182, nên không do 182; phần Thư viện quét ngầm từ v2.11.0 - cần xem lại bài test).
180. [vừa] **Font TTF / OTF trên X4 Pro và Plus** (chủ hỏi 2026-12-16: "crossink trước đấy đã hỗ trợ ttf"). CrossInk gốc
     đọc .ttf/.otf trực tiếp trên máy có PSRAM (cờ `CROSSINK_SCALABLE_FONTS=1`, TTF Rendering, cỡ 8-22 pt); các env
     `pokemon-*` chưa từng bật (chỉ env CrossInk cũ có, bị xoá ở fb0dc1f54), nên mọi máy chỉ dùng .cpfont. Đề xuất:
     dựng thử X4 Pro / Plus có bật cờ để đo flash (đang 97,5% / 96,5%) và RAM, Plus chưa từng chạy phần này (tốc độ
     dựng trang ở 1216 px), giao diện cài đặt font cần đưa sang Inkdex. X3 / X4 không làm được (không PSRAM).
     **Chủ bảo bật nếu đủ chỗ (2026-12-16); đã gộp vào main và push (chưa phát hành).** Bật nguyên cờ như
     CrossInk thì mất Noto Sans bitmap (giao diện vẽ bằng nó) và nhúng Lexend/Bitter TTF (~660 KB), nên tách ra: cờ mới
     `CROSSINK_BITMAP_BUILTIN_FONTS=1` giữ Noto Sans, chỉ thêm phông .ttf/.otf trên thẻ (include/ScalableFontConfig.h).
     Đo: X4 Pro 97,5% -> 102,6% (FreeType +330 KB, thừa ~170 KB) -> **X4 Pro không bật** (muốn có phải đổi bảng phân
     vùng, không qua OTA được). Plus đủ mọi module 96,3% -> 100,3% (thừa 25 KB); **bỏ CFF** (.otf kiểu PostScript) ->
     98,9%, còn ~90 KB (99,1%, ~73 KB sau giao diện mới 181-183): .ttf và .otf dạng TrueType đọc được, có hinting, cỡ
     8-22 pt, mục Hiển thị TTF trong menu đọc.
     **Chủ chọn (2026-12-16): bỏ Game Boy và CBZ trên mọi máy; X4 Classic thêm MOBI / AZW3 và JPEG progressive.** Đo
     lại sau đó (1fd3b6c56): X4 Pro 95,2% (còn ~305 KB), X4 Classic 91,4% (còn ~552 KB), Plus 98,5% (còn ~121 KB, đã
     có TTF rút gọn). TTF đầy đủ cần ~337 KB trên S3: X4 Classic vừa (~96,6%); X4 Pro thiếu ~32 KB (bản không CFF
     ~227 KB thì vừa, còn ~78 KB); Plus thêm CFF (~110 KB) chỉ còn ~11 KB. Chờ chủ chọn bật TTF bản nào trên mỗi máy.
     Giả lập Plus: Lexend .ttf nạp đủ 4 kiểu, chữ Việt đúng, đổi cỡ 14 -> 17 pt dàn lại trang, .otf CFF bị bỏ qua (log
     "Unsupported static outline font"), không lỗi. Ảnh Plus: C:/Users/VuTQ/firmware-test/firmware-plus-ttf-c2c5f38cf
     (không có CROSSINK_SERIAL_INPUT). Còn: thử trên máy Plus (tốc độ dựng trang, RAM).
     **Sau khi bỏ Hỏi AI (184, 6fb1bb992):** X4 Pro 93,8% (6.145.480 B, còn ~399 KB) -> TTF đầy đủ (~337 KB) vừa,
     còn ~62 KB; Plus 98,0% (8.094.806 B, còn ~159 KB) -> thêm CFF (~110 KB) còn ~49 KB; X4 Classic 91,4% (còn ~552 KB)
     -> TTF đầy đủ còn ~215 KB. Chờ chủ chọn bật TTF bản nào trên mỗi máy.
     **Chủ chọn (2026-12-17): TTF đầy đủ (có CFF) trên mọi máy hỗ trợ. Đã làm** (main, 89b6dda0c, chưa push): X4
     Classic 96,5% (6.325.205 B), X4 Pro 98,9% (6.483.528 B, còn ~70 KB), Plus 90,8% sau 185. Cả giả lập X4 Pro cũng có
     TTF. Còn: thử trên máy (tốc độ dựng trang, RAM), nhất là X4 Pro gần đầy.
184. [vừa] **Bỏ Hỏi AI trên X4 Pro, Plus giữ Hỏi AI và trợ lý** (chủ chọn 2026-12-16: bỏ Hỏi AI mọi máy; 2026-12-17
     bật lại trên Plus vì Plus hỏi được bằng xiaozhi không cần key, từ v2.5.0). **Đã làm** (main, f2bffb509, 6fb1bb992,
     39a5127e3, chưa push): X4 Pro bỏ `CROSSINK_AI` (-96 KB, còn 93,8%). Phần Hỏi AI trong sách cần cờ mới
     `CROSSINK_ASK_AI`, chỉ Plus bật (Plus 98,5%, 8.133.098 B, còn ~121 KB; +38 KB so với không có). Máy có trợ lý mà không có Hỏi AI (hiện không máy nào): tab
     Công cụ có "Trợ lý AI", nút Hỏi AI trên thanh chọn chữ mở trợ lý với đoạn đó, Cài đặt > AI chỉ còn phần trợ lý.
185. [lớn] **Font giao diện Plus gọn lại, font giải nén lên PSRAM** (chủ chọn 2026-12-17). **Đã làm phần font trong
     máy** (main, c7608c9e2, 1e9c9a19e, a35ffd215, chưa push): bỏ 22 và 8 (tiêu đề 18 đậm, Lua small = 10); Plus đọc
     sách bằng `notoui` 14/16 (cache trang dựng lại một lần); `notoui` nén nguyên khối bằng
     lib/EpdFont/scripts/compress_whole.py (fontconvert chỉ nén được 2-bit) 467 -> 188 KB; `ResidentFont::inflate()`
     giải nén mọi font có sẵn lên PSRAM lúc khởi động (giả lập: Plus 458 KB / 10 ms, X4 Pro 1.046 KB / 32 ms; X4 Classic
     như X4 Pro; X3 giữ `FontDecompressor`). Plus 98,5% -> 90,8% (7.495.782 B, còn ~744 KB) dù đã thêm CFF. Ảnh giả lập
     tiêu đề 18 và chữ sách 1-bit đúng dấu. Font trên thẻ: TTF vốn đã đọc cả tệp vào PSRAM khi vừa
     (`HalScalableFont::openFile`), .cpfont vốn giữ tới 512 chữ mỗi kiểu trong PSRAM - nạp cả mặt chữ chỉ lợi cho CJK,
     chưa làm, đề xuất đo trên máy trước. Gạch chân liên kết mục lục che dấu nặng trên Plus (thước Noto). Đã nạp ảnh thử 2134a154f
     vào X4 Pro và Plus (2026-12-17): khởi động được, Hôm nay vẽ đúng. Còn: thử trên máy Plus (khởi động, Hôm nay,
     lật trang, PSRAM trống, quét epdiy). Ghi chép ban đầu: Plus đang có 7 cỡ
     giao diện 1-bit `notoui_*` (8, 10, 12, 14, 16 thường/đậm, 18 đậm, 22 đậm; 885 KB, không nén) cộng font đọc Noto
     Sans 14/16 2-bit (267 KB). Đo trên bản 6fb1bb992 (Plus 98,0%; 98,5% khi bật lại Hỏi AI, 39a5127e3). Chủ chọn:
     - **Bỏ cỡ 22 đậm** (162 KB): tiêu đề màn hình dùng 18 đậm (InkUi đã tự lùi xuống khi `size22` = 0); mức Nhỏ thì
       tiêu đề 16 đậm.
     - **Bỏ cỡ 8** (36 KB): Lua "small" trên Plus dùng `notoui_10` (LuaRunner `LUA_SMALL_FONT_ID`); thử lại các app
       Lua dùng chữ nhỏ (tràn chữ).
     - **Bỏ font đọc Noto Sans 14/16 trên Plus** (267 KB), đọc sách bằng chính font giao diện `notoui` 14/16 thường /
       đậm (1-bit, không khử răng cưa: chủ chấp nhận). Kiểm: `NOTOSANS_14/16_FONT_ID` trỏ sang `notoui`, cache trang
       dựng lại một lần, Lua "noto14/16", thanh trạng thái trong sách, mục Font ở menu đọc, smoke test Plus.
     - **Nén bộ `notoui`** (`--compress --zopfli` trong lib/EpdFont/scripts/convert-builtin-fonts.sh, như font đọc;
       ước 350-450 KB; kiểm fontconvert nén được 1-bit) và **giải nén cả font lên PSRAM** một lần (lúc khởi động hoặc
       lần đầu dùng font) thành bản không nén, để vẽ nhanh như từ flash và không còn giải nén lại theo nhóm
       (`FontDecompressor` chỉ giữ 24 nhóm). Ước ~550 KB PSRAM cho bộ còn lại.
     - **Giải nén lên PSRAM cho mọi font**, cả font trên thẻ (.cpfont) và TTF, trên các máy có PSRAM (X4 Classic, X4
       Pro, Plus; X3 không có PSRAM giữ như cũ). Cần đo trước: một họ font Plus trên thẻ 12-20 MB (cả họ không vừa
       16 MB PSRAM) nên chỉ nạp mặt chữ (cỡ + kiểu) đang dùng, có trần dung lượng và giải phóng khi đổi font; TTF: đọc
       cả tệp .ttf vào PSRAM (FreeType mở từ bộ nhớ) thay vì đọc dần từ thẻ, xem FreeInkFont đang đọc thế nào.
     Ước lấy lại trên Plus ~800 KB-1 MB flash (còn khoảng 1 MB trống, đủ bật CFF). Cần đo: thời gian khởi động / lần
     đầu mở font, vẽ Hôm nay (157) và lật trang trên Plus, PSRAM còn trống, quét màn epdiy có bị chậm khi đọc PSRAM.
     Chụp giả lập trước / sau (tiêu đề 18, chữ sách 1-bit) cho chủ xem trước khi chốt.
181. [nhỏ] **Tắt Pokémon trong Cài đặt nhưng icon Pokémon vẫn ở khay, bấm vào treo máy** (chủ báo 2026-12-16). Đúng: tắt
     game thì icon ẩn. Sửa cùng 182. **Đã làm 2026-12-16** (main, ccb65675d): tab ẩn, Home không mở game đang tắt;
     chưa thử trên máy.
182. [vừa] **Giao diện cập nhật: thoáng hơn, khay chỉ icon, icon Vạn Quyển, thông báo game** (chủ yêu cầu 2026-12-16,
     bản xem trước: https://claude.ai/artifact/S9Ho6zv3jq42HP8L3KeUEd, chờ chủ duyệt). Khay 6 icon không chữ (Hôm nay,
     Sách, Pokémon, Vạn Quyển, Ứng dụng, Cài đặt), game tắt thì icon ẩn; chấm số / "!" trên icon game; mục "Thông báo"
     ở Hôm nay (cả kiểu thẻ lẫn Carousel) chỉ hiện khi có tin, thay thẻ Pokémon / Vạn Quyển; bỏ khung các khối, lề
     2,6 -> 4 mm, khoảng cách gấp đôi.
     **Chủ chọn (2026-12-16):** Carousel chỉ còn bìa, tên sách, tác giả (chữ nhỏ), thanh tiến độ, căn giữa; máy phím dùng
     gợi ý nút nhẹ (hướng 2: chữ nhỏ, không khung, sát mép dưới, như CrossInk) và thanh icon chuyển xuống dưới (trên dòng
     gợi ý); Hôm nay kiểu thẻ bỏ mục Thông báo, thay bằng thanh thời tiết (Desk: nhiệt độ, trời, cao/thấp, AQI, giờ cập
     nhật); thông báo game chỉ còn là chấm trên icon game. Bảng đã chọn: X3H2, X3CarouselH2, Main, Carousel.
     Cùng ngày: kiểu thẻ lấp màn hình (bìa, biểu đồ tuần to hơn, các khối căn giữa theo chiều dọc); không có dữ liệu thời
     tiết thì ẩn thanh thời tiết, bìa và biểu đồ giãn ra (bảng MainNoWeather, X3H2NoWeather).
     **Khay chốt (2026-12-16, bảng TabsLabel, thay "chỉ icon"):** tab đang chọn là ô đen bo tròn có icon + tên đậm, các
     icon khác dồn lại chia đều phần còn lại; tối đa 7 icon: Hôm nay, Sách, Pokémon, Vạn Quyển, **Trình chiếu ảnh**, Ứng
     dụng, Cài đặt; tắt game / tắt Trình chiếu ảnh thì icon đó ẩn. Trình chiếu ảnh không phải trang (không có trạng thái
     đang chọn): bấm icon mở bảng cài đặt của `SlideshowActivity` - chưa chọn thư mục thì con trỏ ở **Thư mục ảnh**, đã
     chọn thì con trỏ ở **Bắt đầu** (bấm thêm một lần là chạy); bảng vẫn cho đổi thư mục / thời gian / kiểu / ngẫu nhiên.
     **Đã làm 2026-12-16** (main, ccb65675d..c791845b3): khay 7 tab, chấm số / "!", Hôm nay kiểu thẻ không khung có thanh
     thời tiết, Carousel rút gọn, máy phím khay dưới + gợi ý nút nhẹ. Đã xem trên giả lập X3, X4 Pro, Plus
     (`sim_ui_shots.sh`, có / không thời tiết, có / không sách); chưa thử trên máy. Ảnh thử: xem mục 2 nhóm B.
     **2026-12-17, sau khi chủ dùng thử ảnh 2134a154f:** Pokémon luôn hiện 9+ (đếm sức chứa hàng chờ thay vì số việc
     chờ) và Vạn Quyển không bao giờ hiện - đã sửa (60376b730, e2a2b9491); chủ chọn chỉ hiện **một chấm** trên icon game
     khi có việc chờ, không số, không "!" (8cf2e2c5a). Thoát sách về màn chính: khung đầu là lượt làm sạch trên mọi máy
     (trước chỉ Plus). Lưu chữ khi đọc trên X4 Pro (font đậm như Lobster 20): SSD1677 chỉ có làm mới nhanh (để vết) hoặc
     làm sạch (nháy), chủ chọn tạm không sửa. Chủ thấy icon khay dày: đề xuất nét icon 2 px trên Plus (viền giữ 3 px) và
     vẽ thoáng Pokéball / Vạn Quyển / Thư viện / Ứng dụng - chờ chủ. Chủ muốn tự chọn icon trên khay: **Cài đặt >
     Hiển thị > Thanh tab** (51603ded7) bật / tắt Pokémon, Vạn Quyển, Trình chiếu ảnh (vẫn mở được từ Ứng dụng) và Cài
     đặt (chỉ máy cảm ứng có đèn nền - X4 Pro, Plus - nơi bảng kéo xuống từ mép trên có nút Cài đặt); Hôm nay, Sách, Ứng
     dụng luôn hiện. Đã xem trên giả lập Plus.
     **Chuyển tab chậm (chủ báo 2026-12-17, ảnh 2134a154f):** đo qua serial (log `[ACT]` mới: onExit / onEnter mỗi màn,
     `[SET] Saved on tab change`): rời Cài đặt bằng thanh tab ghi lại cả tệp cài đặt mỗi lần, 927 ms (X4 Pro) / 416 ms
     (Plus). Sửa (f87373824): chỉ ghi khi có thay đổi (CRC như state.json) -> 25-29 ms; Cài đặt -> Hôm nay X4 Pro
     2,0 -> 1,1 s. Còn lại: vào Thư viện onEnter 753 ms (X4 Pro) / 461 ms (Plus) rồi lượt vẽ bìa thứ hai sau ~1,4 s;
     Hôm nay onEnter 334 ms trên X4 Pro (sách gần đây 179 ms, thống kê 117 ms) so với 157 ms trên Plus; Plus mỗi lần
     đổi màn ~0,9 s là lượt đẩy màn hình. Không thấy STALL trong các lần đo.
     **Chủ chọn làm 1-2-3 (2026-12-17), cả hai máy để Carousel, đã làm và đo trên máy (820b454b0):** (1-2) Thư viện vẽ
     trang sách ngay lượt đầu (trước: khung trống rồi lượt thứ hai ~1,3 s sau), log `[LIB] Enter ms`; (3) "đã đọc xong",
     % tiến độ, đường dẫn bìa và tuần đọc giữ trong RAM khi chỉ chuyển giữa các tab (`tab_screens::epoch`,
     src/util/TabScreensEpoch.h: vào màn khác - sách, đồng bộ, game - hoặc lưu thống kê / đổi tệp trên thẻ thì đọc lại).
     Từ chạm tới xong: Hôm nay X4 Pro 1,07 -> 0,76 s, Plus 1,3 -> 1,1 s; Thư viện (lần sau) X4 Pro 2,7 -> 0,95 s, Plus
     ~2,8 -> 1,15 s; Cài đặt -> Hôm nay X4 Pro 2,0 -> 0,82 s. Lần đầu vào Thư viện sau khởi động hoặc sau khi đọc sách
     vẫn đọc thẻ (X4 Pro onEnter ~1,3 s: "đang đọc" 744 ms cho 10 sách, trang 574 ms) - có thể giữ theo từng sách thay
     vì xoá cả bộ khi một sách lưu thống kê. X3 / X4 (không PSRAM): mỗi bộ nhớ đệm tối đa 16 mục, Thư viện dạng danh
     sách không tìm đường dẫn bìa (2e41d7855); ảnh thử X3 C:/Users/VuTQ/firmware-builds/test-2e41d7855, chưa thử trên
     máy (thoát sách giờ có một lượt làm sạch nháy trên X3; icon Ảnh mặc định tắt).
183. [vừa] **Carousel: dòng chữ dưới bìa (ghi chú / câu nói hay)** (chủ đề nghị và duyệt 2026-12-16, thiết kế trên canvas
     182: bảng CarouselNote, CarouselQuote, X3CarouselQuote, SettingsCarousel). Bật/tắt ở Cài đặt > Hiển thị >
     Kiểu Carousel; ghi chú ~120 ký tự (bàn phím trên máy hoặc web Chuyển tệp), tối đa 2 dòng X3 / 3 dòng Plus; chưa có
     ghi chú thì câu nói hay đổi mỗi ngày (hoặc Để trống). Câu nói từ tệp trên thẻ (bộ tải một lần qua Wi-Fi theo ngôn
     ngữ, hoặc /quotes.txt tự soạn, "câu — tác giả"), không có thì ~30 câu có sẵn; chỉ câu phạm vi công cộng; Hôm nay
     không bật Wi-Fi. X3: bìa 280×420 -> 260×390 khi có dòng chữ.
     **Chủ chọn (2026-12-16):** có tải bộ câu nói qua Wi-Fi (một tệp nhiều câu một lúc, theo ngôn ngữ máy, lưu
     /.crosspoint/quotes/); người dùng chép tệp **/quotes.txt ở gốc thẻ** để tự nhập (mỗi dòng "câu — tác giả", dùng
     trước bộ tải và trước ~30 câu có sẵn); **Đổi câu: Mỗi ngày / Không đổi** (giữ câu đang hiện) + nút Đổi sang câu khác.
     Bảng SettingsCarousel đã sửa theo đó. Làm cùng đợt 182.
     **Độ dài (chủ duyệt 2026-12-16), thay "tối đa 120 ký tự":** ghi chú nhập tối đa 200 ký tự; hiện tối đa 3 dòng X3 /
     4 dòng Plus, dài hơn thì chữ nhỏ một cỡ, vẫn không vừa thì cắt ở ranh giới từ + "…" (Cài đặt hiện toàn văn). Câu
     nói: khi chọn câu bỏ qua câu không vừa chỗ trên màn hình đó; không câu nào vừa thì câu ngắn nhất, chữ nhỏ một cỡ,
     cắt "…"; tác giả luôn đủ. Dòng > 500 ký tự hoặc sai dạng bị bỏ khi đọc tệp, Cài đặt ghi số dòng bị bỏ.
     **Đã làm 2026-12-16** (main, 5bf9e72a9..ffa1ad175): `src/util/Quotes.*`, `QuoteLine.h` (host test quote_line),
     `QuoteDownloadActivity`, Cài đặt > Hiển thị > Kiểu Carousel; bộ tải ở `assets/quotes/quotes-{vi,en}.txt` (~100
     câu mỗi bộ), đăng ở release `quotes-1` của thebitsworld/xteink-pokemon-fonts (máy tải
     `.../releases/download/quotes-1/quotes-<vi|en>.txt`). Mặc định: dòng chữ bật, chưa ghi chú thì câu nói đổi mỗi
     ngày. Giả lập: ghi chú dài (Plus chữ nhỏ 4 dòng, X3 3 dòng, cắt "…"), /quotes.txt tự soạn (2 câu, bỏ 1 dòng). Chưa
     thử tải qua Wi-Fi trên máy.
149. [nhỏ] **X3 tiếng Việt: chip "Đã xong" bị ẩn vì thiếu chỗ nhưng phím Lên/Xuống vẫn dừng ở nó** (con trỏ biến mất,
     Xác nhận chọn bộ lọc Đã xong). Có từ trước, thấy 2026-12-13.
156. [nhỏ] **Plus: USB Drive tự thoát ngay khi vừa vào** (2026-12-15, chủ báo khi dọn thẻ để thử lại quét sách;
     X4 Pro vào được bình thường). Nghi: điều kiện "rút cáp" (BQ27220 đọc dưới -15 mA trong 2 s) gặp lúc máy đang
     xả pin dù cáp còn cắm. Chưa xem log; lần sau đọc `[usb]` / boot-log trên máy rồi mới sửa.
157. (máy) **Plus: tab Hôm nay chậm hơn các tab khác**: **đã sửa 2026-12-16** (v2.12.0). Đo trên Plus
     (log `[HOME] Data ms` / `Render ms`): chạm tab -> bắt đầu làm mới ~1,45 s, gồm đọc thống kê tuần 360 ms
     (`summarize` + `secondsFor` từng ngày, mỗi lần đọc lại tệp tháng) và vẽ Carousel 975 ms (một phép chia 64-bit
     cho mỗi điểm ảnh của 5 bìa ~450x680; mở tệp ~65 ms, đọc dòng ~170 ms). Sửa: tuần đọc một lần
     (`secondsForDays`), cột tính trước mỗi bìa, và bìa đã vẽ giữ trong PSRAM (một bit mỗi điểm, tối đa 24 bìa /
     512 KB, `cover_cache` Drawn) để lần vẽ sau phát lại. Sau: ~0,42 s (dữ liệu ~0,3 s, vẽ 125 ms). Thư viện cũng dùng
     phần giữ bìa. X4 Pro chưa đo; còn ~0,1 s ở thống kê, có thể giảm thêm nếu cần.
158. (máy) **X3: bìa đang làm bị huỷ thì lần sau làm lại từ đầu**: **đã làm 2026-12-16** (v2.12.0, chưa
     thử trên X3; chủ bảo làm, không qua đề xuất). cover-ram-log X3 (803519f2d): "[12] Chiến Quốc Tung Hoành" thử 7 lần,
     mỗi lần 1,6-4,4 s (opf ~1 s, src tới 2,7 s) rồi `cancelled` vì phím. Giờ Epub ghi chỗ ảnh bìa nằm trong sách
     (`cover_at.bin` trong thư mục cache của sách: offset, độ dài, định dạng, href, cỡ tệp sách) khi tìm được, nên lần
     sau vào thẳng bước giải mã; xoá khi bìa làm xong. Thư viện chờ 1,5 s sau một bìa bị phím dừng. Thử trên X3 (8facac7ab, 2026-12-16): bìa nén
     trong ZIP ("[3] Biên Niên Sử ~ Khúc Hải Ca") vẫn bị dừng 3 lần lúc chép ra cover_src, mỗi lần đọc lại OPF 0,8-2,3 s
     và tìm mục ZIP 0,6-2,8 s: bản đầu chỉ nhớ bìa không nén. 881850960 / 186e151a3: `cover_at.bin` (CVA2) nhớ cả mục ZIP
     của bìa nén (`ZipFile::entryPlace` / `useEntryPlace`), ghi trước khi chép. Bìa bị dừng ngay trong bước đọc OPF
     ("[2] Biên Niên Sử", 2,9 s) chưa có gì để nhớ. Thử lại: cover-ram-log, lần thử lại cùng cuốn phải có opf=0.
     Log X3 2026-12-16 (bản 186e151a3 / ade05d5c4): chưa có lần thử lại nào sau một lần dừng nên chưa thấy opf=0.
     Sách không có ảnh nào ("1984", "2h"...) thử 2 lần rồi có `.nocover`, không thử nữa (đúng thiết kế). "48 giờ yêu
     nhau" có bìa nhưng OPF ghi `image\....jpg`: fca7dce1d đổi `\` thành `/` (giả lập: made); thẻ X3 đã có `.nocover`
     cho cuốn này (xoá `.crosspoint/epub_15929565191620794538` để làm lại).
     **Log X3 fca7dce1d (2026-12-16): lần thử lại sau khi dừng có opf=0** ("[3] Khúc Hải Ca": 0,87 s, trước 2-5,6 s);
     "48 giờ yêu nhau" made. Sách không có bìa mà OPF lớn ("Á Châu huyền bí", "Ác cảm"...) mất 2,5-5 s mỗi lần, hai lần
     mới có `.nocover`: 2734e4a5c đánh dấu ngay khi OPF đọc xong mà không có ảnh bìa (`Epub::lastThumbNoCover`).

## B. Phát hành

2. **Bản phát hành tiếp theo** (chỉ khi chủ bảo; tải lại `xteink-pokemon-vanquyen-art.zip` mỗi lần). Các bước phát hành: [release-checklist.md](docs/release-checklist.md) "Release steps". Đã phát hành: v2.12.0, 2026-12-16: Cỡ chữ giao diện Mặc định / Nhỏ (177), Hôm nay trên X4 Pro / Plus nhanh hơn (157, Plus 1,45 -> 0,42 s), bìa bị dừng làm tiếp, sách không bìa đánh dấu ngay, bìa có đường dẫn `\` (158). Trước đó v2.11.1, 2026-12-15: đồng bộ ngày giờ hỏi ba máy chủ NTP (chỉ thử trên Plus, xem 175). Trước đó v2.11.0, 2026-12-15: Thư viện quét tiếp từ chỗ dừng và hiện sách dần trên thẻ mới, mở tệp theo vị trí đã nhớ trong thư mục lớn, nút Dùng thông tin trong sách, Kiểu phím Cũ / Mới. Trước đó v2.10.0, 2026-12-14: Carousel ở Hôm nay, Thư viện dạng danh sách, phím mới trên máy nút (giữ phím cạnh đổi tab), bìa sách làm một lần giữ trên thẻ / nhận đúng định dạng / đọc OPF chỉ tới bìa / giải mã thẳng từ sách / phím dừng được / trang hiện trước, mất thẻ không lặp cảnh báo, khởi động không thẻ chờ thẻ, sửa treo Cài đặt (X3 của chủ chạy 40b61eb6a: "khá ổn"; X4 Pro, Plus chưa thử); v2.9.1, 2026-12-13: Thư viện quét ngầm, không quét lại khi khởi động, xóa sách không quét lại, lần quét đầu theo tên tệp trước (X3 của chủ chạy v2.9.1 2026-12-13: vào Thư viện không phải đợi nữa; Plus chưa thử); v2.8.2, 2026-12-11: ảnh xám và chữ giao diện nhanh hơn (đo trên máy); v2.8.1, 2026-12-10: Vạn Quyển nhanh hơn, thanh vuốt kiểu điện thoại, xoay 90° cho phím Plus; v2.8.0, 2026-12-10: Vạn Quyển linh điền, tông môn (3 giai đoạn), Tàng Kinh Các, công pháp cần linh căn, tiết khí và lễ, trận pháp, Trấn Yêu Tháp, đệ tử (save v17), bảng chuỗi 32-bit, sửa ảnh xám nhạt trên Plus, sửa ngôn ngữ SD tự đặt bị về tiếng Anh, đột phá cân bằng lại (140-141), site có mục Vạn Quyển; v2.7.0, 2026-12-09: Vạn Quyển đốn ngộ, đạo tâm, tâm ma, lò luyện đan, giao diện mới, tên tiếng Anh; v2.6.0, 2026-12-09: game Vạn Quyển, ảnh 16 mức xám trên Plus, sửa lẫn tiếng Anh, X4 Pro thoát ổ USB khi rút cáp; v2.5.6, 2026-12-09: 117 xóa trắng trước màn ngủ, 118 dòng học dung lượng pin; v2.5.5: 116 lịch sử pin + biểu đồ chu kỳ, sửa chữ "Không bao giờ"; v2.5.4: mốc tự tắt; đều chưa thử trên máy). Nhóm C vẫn chờ thử trên máy.
3. **Web flasher**: Plus có Update / Full / Restore / Backup (đã chạy Full và Update trên máy; Restore, Backup only
   chưa thử). Xteink chỉ có Cài đặt + Backup (chưa thử từ trình duyệt); [nhỏ] **thiếu Restore cho Xteink**.

## C. Plus: đã code, chờ thử trên máy

Máy Plus đã cài lại toàn bộ ngày 2026-12-05 (mất NVS): đo lại Panel VCOM (đang 1700 mặc định) và nhập lại Wi-Fi trước.

4. (máy) **Sách nói MP3** (Ứng dụng > Sách nói, `/audiobooks/<sách>/*.mp3`): phát, phát nền + màn khóa, hẹn giờ tắt,
   tốc độ, tiêu đề / bìa ID3, nhớ vị trí.
5. (máy) **Tai nghe / DAC USB-C** (Cài đặt > Đầu ra âm thanh): đã có tiếng trên máy 2026-12-06 (dongle UGREEN CM720:
   âm thử, đọc thành tiếng, sách nói; hết crash khi tắt phiên). Rè khi sách nói 1.5x/x2 + duyệt menu: đã sửa
   (50cf518c0, chủ máy nghe: hết rè); còn vấp nhẹ khi chuyển màn liên tục - chủ máy chấp nhận tạm, không đụng driver màn
   hình. Tự chọn đầu ra khi bắt đầu phát (USB-C, rồi tai Bluetooth đã lưu, rồi loa): chủ máy thử với tai USB-C: ổn
   (nhánh Bluetooth chưa thử).
   Chưa thử: tai nghe USB-C có micro, ngủ khi đang phát, pin tụt bao nhiêu khi phát. Trợ lý AI tự chọn
   đầu ra (câu trả lời đọc: USB-C rồi Bluetooth; trợ lý giọng nói: chỉ USB-C): đã build, chưa thử trên máy.
6. (máy) **Công cụ trợ lý giọng nói**: tra từ, Pomodoro, liệt kê / mở sách - với xiaozhi, Gemini Live, ChatGPT Realtime.
7. (máy) **Hỏi AI mới** (Plus; X4 Pro bỏ 2026-12-16): ôn lại truyện, hỏi về trang, dịch trang, từ vựng, ai/cái gì, nghĩa trong câu,
   lưu vào ghi chú - cần key AI thật.
8. (máy) **Tay bấm Bluetooth** (shim NimBLEIdf, đã bật trong env Plus): chưa thử với tay bấm thật.
9. (máy) **Nghe thử bằng tai**: đọc to có giật không, câu trả lời AI đọc to.
10. (máy) **Trang bìa ảo** của sách chưa mở, **tên ngôn ngữ trên phím cách**.
72. (máy) **Desk trên Plus khi chạy pin** (2026-12-05, trên main): bấm nguồn khi bật "Ngủ mở
    Desk" -> Desk tiết kiệm pin, mỗi phút chờ light-sleep rồi khởi động lại vẽ phút mới (chỉ đổi số); bấm ngắn = Desk
    đầy đủ, giữ = tắt máy. Cắm cáp khi pin đầy giờ được nhận (pha sạc của chip sạc). Thử: đồng hồ chạy đúng phút,
    không nháy cả màn, pin tụt bao nhiêu mỗi giờ (`/.crosspoint/desk-battery.csv`).
    2026-12-06: thời tiết tràn khung trên màn tiết kiệm pin (chủ máy) - đã sửa: lần khởi động mỗi phút không đặt tỉ lệ
    x1,35 của Plus; thử lại.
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
81. (máy) **44, 46, 48, 51, 52, 57** (2026-12-06, trên main): Plus - dòng "Âm thanh ra" trong trình phát sách nói
    mở màn Đầu ra âm thanh, đổi loa / tai nghe / USB-C khi đang phát; MP3 có chương ID3 CHAP (tên chương, chương
    trước/sau trong một file). Mọi máy - Cài đặt > Hiển thị > Màn hình chờ > "Từ của ngày" (tắt mặc định; từ đã
    tra trong sách, kèm nghĩa ngắn); Giới thiệu > Xuất > "Báo lỗi (mã QR)" quét ra trang GitHub điền sẵn; tải
    firmware qua trang web (thẻ "Firmware Update", máy hỏi xác nhận, file hỏng bị từ chối). X4 Pro - đèn 1-25% dịu
    hơn, bước nào cũng đổi; học 4 nút hành động trên tay bấm, khóa / mở khóa nhanh từ tay bấm. Plus: đèn thấp không
    đổi (trần 20% PWM, 1-5% cùng 1 mức - chỉ phần cứng PWM mịn hơn mới sửa được).
83. (máy) **48, 54, 69, 71** (2026-12-06, trên main): Plus - Desk xoay ngang theo Tự xoay (trang chính; chạm thanh
    dưới khi ngang, về dọc khi rời trang / mở Cài đặt), dải "Sách đang đọc" (Cài đặt > Ứng dụng & tính năng > Desk, bật mặc định)
    kèm nhắc việc kế tiếp; X3 - dải trên màn tiết kiệm pin, sau một lần thức dậy ngủ sâu. Tay bấm Free 2 / Free3-R /
    Smart 1-E lật trang không cần học. Thanh trạng thái trình đọc: pin kiểu Inkdex (mọi máy). X4 Pro - menu cài đặt
    Game Boy với ROM thật (nút "< Back"); Kiểm tra cập nhật khi cập nhật thật.
107. (máy) **Sắp xếp lại Settings và menu vuốt** (2026-12-06, đã push lên main; chi tiết
    [settings-regroup-2026-12.md](docs/development/settings-regroup-2026-12.md)): Settings 6 nhóm (thêm Kết nối, Ứng dụng &
    tính năng; Hệ thống chia Thiết bị / Ngày & giờ / Nguồn & pin / Cập nhật; Nghiêng & xoay thành trang con; hiện lại
    "Dải đang đọc" của Desk và "Phím AI mở trợ lý" của Plus). Quick panel: hàng ô Wi-Fi / Bluetooth / Chạm / Tối /
    Âm thanh (Plus) sáng đen khi bật, thanh dưới Thống kê / Đồng bộ & gửi / Cài đặt có chữ. Drawer trong sách: tab
    Đi tới + Công cụ thay Thêm + Vị trí. Cần xem trên X3, X4 Pro, Plus: chữ có vừa không, ô Bluetooth bật/tắt radio.
108. (máy, cần key thật) **105, 106 Hỏi AI tốn ít hạn mức** (2026-12-06, trên main): Cài đặt > Ứng dụng & tính năng > AI >
    "Giọng đọc câu trả lời" (Plus: Tự động / Trên máy / Dịch vụ AI) - Trên máy đọc bằng vtts, không gọi TTS; câu
    trả lời lưu trên thẻ (/.crosspoint/ai-cache), mở lại cùng trang + việc không tốn lượt, "Hỏi lại" để hỏi mới;
    hết hạn mức (429) báo rõ kèm nút "Hỏi <AI khác>"; dịch vụ kiểu OpenAI (Groq / OpenRouter / Cerebras, địa chỉ +
    model trên trang key); xiaozhi trả lời bằng chữ các việc Hỏi AI trong sách (trừ Ôn lại truyện).
109. (máy) **Màn điểm phát và màn sâu** (2026-12-06, v2.5.1): điểm phát tên Inkdex, http://inkdex.local/
    (Calibre cũng vậy; router thấy Inkdex-<MAC>); điểm phát / chuyển file, các màn Wi-Fi (đã nối, lưu, quên, đang nối),
    thống kê (sửa ngày, Máy này trên X3), gói gạch nối, Sync Books, đồng bộ gần dàn theo cỡ chữ. Xem trên X3, X4 Pro, Plus.
110. (máy) **Desk trên Plus tốn pin** (v2.5.3, 2026-12-08: giữ P5 bật khi chờ ~28 mA, tự tắt sửa xong; còn chờ chủ đo
    qua đêm với bản thường. Lịch sử: v2.5.1 tắt nguồn radio khi ngủ, Desk ngủ sâu, log mới;
    chưa thử trên máy): nhật ký pin 2026-12-06 cho ~55 mA trung bình (3%/giờ, ~31 giờ), ~45 mA lúc ngủ. Bản test tắt đường nguồn
    Bluetooth + loa + 4G khi ngủ (mọi chế độ chờ) và cho Desk ngủ sâu giữa các phút; nhật ký ghi số giây ngủ, đánh thức
    lạc, nhẹ/sâu, thời gian thức. Thử 1-2 giờ, gửi lại desk-battery.csv; xem màn hình sau mỗi lần thức, Power mở Desk,
    tai nghe / loa sau khi thức.
    2026-12-07: log v2.5.1 vẫn ~3,6%/giờ: ~3 lần đánh thức lạc mỗi giây (chân vào cổng 0 của bộ mở rộng thả nổi khi
    cắt nguồn). Bản 9c8628851 (chỉ giữ nút nguồn là đầu vào) hết thức lạc nhưng kéo RTC INT xuống thấp làm mỗi tick sau
    tick đầu reset nguồn (resume-r14) -> Desk vẽ clean, màn hình nháy mỗi phút. 9ad4f4135 làm như inkdesk/hãng (RTC INT
    và nút nguồn là đầu vào, phím âm lượng kéo cao, cổng 0 thấp), log thêm -g/-c/-k; đã flash lên máy của chủ, chờ
    log 1-2 giờ chạy pin. Tốt thì phát hành v2.5.3. Vẫn nháy (log: resume-r14 cả tick đầu): ngủ sâu quá ~30 giây
    thì reset sụt nguồn, nên 7a2d6b140 cho tick Desk ngủ nhẹ lại (giữ cắt radio + cấu hình chân mới); đã flash, chờ log.
    Chưa rõ: tuỳ chọn "ngủ sâu" của chế độ chờ (plusStandbyDeep) chắc cũng bị như vậy.
    Log 7a2d6b140 (2026-12-07, 2 giờ chạy pin): hết nháy, hết reset, hết thức lạc (y0, ngủ 56-57 s/phút, -g1-c0), nhưng
    pin vẫn ~3%/giờ (46% -> 40%, ~55 mA): lúc ngủ nhẹ máy vẫn ăn ~50 mA, cắt radio không đổi gì. Bản đo
    35ce5de1b (nhánh test/plus-sleep-probe, `CROSSINK_DESK_SLEEP_PROBE`, đã flash): mỗi 20 phút đổi ngủ nhẹ (d0) / thức
    với cùng cách tắt (d9) / ngủ sâu 20 s (d3); log thêm mAh còn lại và dòng trung bình. Chờ log 2 giờ để biết phần
    ăn pin là chip hay mạch.
    Kết quả (05:05-07:02, mAh của BQ27220): ngủ nhẹ 56,8 mA, ngủ sâu 20 s 56,8 mA, thức (cùng cách tắt) 101 mA. Chip
    ngủ sâu (vài µA) mà vẫn ~50 mA -> phần ăn pin là mạch, không phải chip; ngủ nhẹ đã tốt như ngủ sâu, khỏi cần tick
    ngủ sâu. Hãng mặc định tự tắt sau 30 phút chờ (vendor power-policy), có thể chính họ cũng chịu mức này. Tiếp: đo pin
    khi tắt hẳn máy 1 giờ (mAh trước/sau) để biết mức sàn của mạch, rồi dò từng đường nguồn nếu tắt máy thì ít hao.
    Lần đo tắt máy (2026-12-07, 862 -> 750 mAh) không đo được: máy chưa hề tắt. Log: chờ ngủ nhẹ 2396 s (4 lát, cài
    đặt tự tắt 30 phút), 09:03Z "enter-r14" (reset sụt nguồn ngay lúc lẽ ra powerOff() tắt máy?), Desk chạy pin
    09:03-09:50 (811 -> 751 mAh), "exit-off" = lại vào chế độ chờ; bật lên đọc 750. Cần hỏi chủ: 16:03 có tự mở Desk
    không. Nếu không: tự tắt sau chế độ chờ đang hỏng (reset thay vì tắt) - lỗi riêng, cần sửa.
    Chủ: không tự mở Desk -> tự tắt hỏng. Nghi: powerOff() bật lại đường radio + P5 rồi phát xung ngay (inkdesk thoát chờ,
    vẽ màn tắt rồi mới phát xung, chờ 3 s); "Sleep opens Desk" (deskOnSleep=1) có thể là lý do Desk mở sau reset. Bản thử
    e6ce7dd6a (nhánh fix/plus-power-off, `CROSSINK_PLUS_POWEROFF_TEST`: tự tắt sau 2 phút chờ, lát 60 s; mỗi lần khởi động
    ghi /.crosspoint/boot-log.csv: reset, kết quả chế độ chờ trước) đã flash, chờ chủ thử.
    Thử: lần 1 tắt thật (10:16Z r1); lần 2 tự bật lại (10:26Z r14, standby=1, result=0: reset lúc bật lại P5 +
    đường radio trước xung tắt). 9af08bf0a: hạn tắt để nguyên các đường nguồn đã cắt, boot-log thêm err=ff0 khi đã tới
    bước phát xung; đã flash, chờ chủ thử lại vài lần rồi mới đo hao pin khi tắt.
    Chủ thử 3 lần (10:43Z, 10:53Z, 11:02Z): cả 3 tắt thật (r1, không tự bật lại). Đã merge vào main. Tiếp: đo hao
    pin khi tắt hẳn (mAh trước/sau 1-2 giờ), rồi flash lại bản thường (bản thử tự tắt sau 2 phút).
    Đo tắt hẳn: 1203 mAh 11:08Z -> 1198 mAh 12:00Z (5 mAh / 52 phút, trong đó ~3 phút chờ ~3 mAh + lần bật đọc số):
    tắt hẳn hao <= ~2 mA. Vậy ~50 mA lúc chờ là thứ chạy trên đường nguồn hệ thống khi máy bật - firmware có thể tìm
    và tắt được. Qua đêm: 1198 mAh 12:00Z 2026-12-07 -> 1183 mAh 04:51Z 2026-12-08 (15 mAh / ~16 h 50 phút, trừ ~3
    mAh chờ trước khi tắt + lần bật đọc số): tắt hẳn ~0,7 mA (pin đầy để được ~3-4 tháng). Tiếp: bản dò tắt lần lượt
    từng phụ tải lúc chờ; flash lại bản thường.
    Bản dò 0e2f9dce8 (nhánh test/plus-standby-probe, `CROSSINK_STANDBY_PROBE`, đã flash 2026-12-08): chế độ chờ lát 60 s,
    mỗi lát đọc BQ27220 (dòng TB, mAh) vào vòng RTC, 3 lát một chế độ (0 gốc, 1 P1.2 thấp, 2 chân BT/I2S/4G thấp, 3 chân
    SD thả nổi, 4 ANA_SW thấp, 5 giữ P5, 6 giữ radio, 7 GPIO6/7 thấp, 8 gộp 1-4+7), không tự tắt; lần bật sau ghi
    /.crosspoint/standby-probe.csv.
    Vòng 1 (lát thật 600 s, 3 giờ, chỉ tới chế độ 5): gốc 52 mA, 1-4 không đổi (51-52), **giữ P5 bật 28 mA**: cắt P5
    lúc chờ (cách của hãng) lại tốn thêm ~24 mA. Vòng 2 ea689a057 (đã flash): gốc giữ P5 bật, lát 60 s; 0 gốc, 1 cắt P5,
    2 cảm ứng ngủ sâu, 3 gia tốc kế tắt, 4 P1.2 thấp, 5 chân BT/I2S/4G thấp, 6 SD thả nổi, 7 ANA_SW thấp, 8 GPIO6/7 thấp,
    9 giữ radio, 10 gộp 2+3+5-8.
    Vòng 2 (2,2 giờ, 4 vòng): gốc (P5 bật) 28-29 mA, cắt P5 52 mA (lặp lại cả 4 vòng), các chế độ khác 26-29 mA
    (giữ radio 26, ANA_SW thấp 27, gộp 27): ~28 mA còn lại firmware không chạm tới được. Sửa: 105135480 (nhánh
    fix/plus-standby-keep-p5, chưa merge) giữ P5 bật khi chờ, cả chờ ngủ sâu; bản thường đã flash lên máy của chủ
    (hết bản dò, tự tắt theo cài đặt). Chờ chủ xác nhận: chờ qua đêm ~28 mA (~1%/giờ), Power đánh thức, cảm ứng sau khi
    thức. Đã merge (f85eaf374) và phát hành trong v2.5.3 theo lời chủ, trước khi đo qua đêm.
113. (máy) **v2.5.1** (2026-12-06): Plus cập nhật lần này bằng tay (web flasher Cập nhật / thẻ nhớ), rồi kiểm tra
    "Kiểm tra cập nhật" thấy phiên bản đúng (không còn "dev"); tên Inkdex ở màn khởi động, chân trang Settings, trang
    web; "Có gì mới" tự hiện một lần; nút chạm to hơn trên Plus; câu đổi nút 2 dòng trên X3.
12. (máy) **Kiểm tra dài hạn**: PSRAM còn nguyên sau hàng trăm lần thức dậy từ chế độ chờ; lỗi SHA khi nối Wi-Fi WPA.

116. (máy) **Lịch sử pin kiểu Android** (2026-12-08, Plus): trang Pin có biểu đồ một chu kỳ pin từ lần sạc đầy cuối
    (>= 95%) tới nay (mức pin, vạch bật màn hình, vùng sạc - sạc dở không mở chu kỳ mới -, nét chấm khi tắt hẳn, nét
    chấm dự báo tới 0% theo thời gian còn lại của chip pin) và "Từ lần sạc đầy cuối" (thời gian, % / mAh đã dùng, bật
    màn hình / chờ / tắt).
    Ghi `/.crosspoint/battery-history.csv` lúc khởi động, mỗi 5 phút khi thức, trước khi ngủ (`src/platform/
    PlusBatteryHistory`, phép tính trong `lib/PlusBattery/BatteryHistory.h` + test). Đã xem trên simulator với dữ liệu
    giả; trên máy cần xem sau một ngày dùng: thời gian chờ / tắt có khớp không (tắt suy ra từ mốc "Chờ trước khi tắt").

117. (máy) **Màn hình ngủ còn bóng mờ** (2026-12-08, Plus): trước ảnh ngủ xóa trắng cả màn (epd_clear như lúc bật máy,
    nháy đen/trắng), vẽ ảnh từ nền trắng bằng GC16, chờ 1 giây rồi mới vào chờ / tắt (`epdiyLcdWhiteFirstNext`,
    `plus_clean::whiteBeforeNextClean` trong SleepActivity). Chờ chủ xem trên máy: hết bóng chưa, nháy có khó chịu không.

118. (máy) **Học dung lượng pin** (2026-12-08, Plus): trang Pin có dòng "Học dung lượng" đọc cờ VDQ / EDV2 / CFGUPDATE
    của OperationStatus (0x3A, chỉ đọc; TI SLUUBD4A 1.1.3, 2.27). Chip đang ở cấu hình mặc định TI (Tenor chỉ ghi
    Design / Learned FCC 1871 khi chip mang 3000 mặc định), EDV2 tự bù (mặc định 3501 mV cố định), nên lần xả chỉ được
    tính khi xả từ đầy tới EDV2 (~7%) không sạc, và dòng lúc chạm EDV2 >= 3C/32 ~176 mA (bật đèn nền / Wi-Fi lúc cuối).
    Chờ chủ thử một chu kỳ: dòng có giữ "Đủ chuẩn" tới cuối không, Tình trạng pin có đổi khỏi 1871/1871 không.

## D. Plus: phần cứng, độ bền

20. [nhỏ] **Sạc nhanh hơn** (dpReader có vẻ ghi chip sạc) - hiện cấm ghi chip sạc ngoài ngoại lệ OTG; chỉ làm nếu chủ
    dự án đồng ý.

## E. Đọc sách (mọi máy trừ khi ghi chú)

143. [nhỏ] **Thụt lề treo bị tràn lề trái** (thấy 2026-12-11 khi thử MOBI, có cả với EPUB): đoạn có `text-indent` âm
    và `margin-left` dương (`text-indent: -4em; margin: 1em 0 0 4em`, phần đầu sách Gutenberg) đặt dòng đầu ra ngoài lề
    trang, chữ bị cắt. CSS đọc đúng (`CssParser` có `margin` 4 giá trị); lỗi ở chỗ dàn dòng.

## F. Âm thanh, AI, giọng nói (Plus trừ khi ghi chú)

114. [nhỏ] **Đọc to: nhận mọi giọng trong /voices/** (Plus): bỏ danh sách 6 tên file cứng (ReadAloudService.cpp), đọc
    token set từ file `.vtts`; ngôn ngữ khác (Hàn, Trung...) cần bật front-end vtts tương ứng (tốn flash).
115. [lớn] **Giọng nam tiếng Việt**: upstream từng phát hành `nam-1` (v0.4.0, `vtts-vien-nam1-{s,m}-v0.4.q8.vtts`) nhưng
    GitHub và Hugging Face của tuanpmt đã gỡ; chưa tìm được bản công khai (chủ dự án thử Wayback trên trình duyệt / hỏi tác
    giả / EchoPoint). Không có thì tự huấn luyện bằng quy trình trong github.com/thebitsworld/vtts (VoxCPM2 ~98 h + GPU).


## G. Chế độ chờ, điều khiển, hệ thống

49. (máy) **Phím chạm phía trước khi tắt cảm ứng**: code chỉ chặn chúng khi Khóa nhanh / màn khóa sách nói, nên chắc
    vẫn chạy khi tắt cảm ứng - thử trên máy.
53. [vừa/lớn] **Chọn kiểu màn hình chính** (Mikeung có 12 kiểu; TSM Reader 5 kiểu và một kiểu tự chọn, xem N).
    **Bước đầu: kiểu Carousel: đã làm 2026-12-13** (chủ duyệt bản vẽ, xem "Đã xong"). Còn lại: các kiểu khác nếu chủ
    muốn. **(máy)** Carousel chưa thử trên máy thật.
(175-176 đồng bộ ngày giờ: bỏ 2026-12-16, xem "Đã bỏ".)
177. [vừa] **Cỡ chữ giao diện** (chủ hỏi 2026-12-16; CrossInk có "Cỡ giao diện" Nhỏ / Lớn, `uiScale`, bỏ khỏi Cài đặt
     2026-12-01 khi còn một giao diện, fb0dc1f54). Thử trên giả lập (a7e41599f: `FontIds::step` dời 5 cỡ chữ của theme
     lên / xuống một bậc, `CROSSINK_UI_FONT_STEP`; ảnh bằng `scripts/dev/sim_ui_shots.sh`, X3 / X4 Pro / Plus):
     **Nhỏ hơn (-1)**: không vỡ gì trên cả ba máy (chữ nhỏ, thoáng hơn; X3/X4 không có 8 pt nên chú thích giữ 10 pt).
     **Lớn hơn (+1)** vỡ: thanh tab X4 Pro cắt chữ ("Hôm n...", "Pokém...", "Ứng d..."); chip "Đã xong" ở Thư viện mất
     trên X4 Pro và Plus (như 149 ở X3); ô sách chưa có bìa ở Thư viện X4 Pro chỉ còn "70 T..."; thẻ Pokémon ở Hôm nay
     chật chữ; Plus không có Noto 18 pt thường (chỉ đậm, main.cpp `inkUi18`) nên chữ thường lên 18 pt thành chữ đậm (hàng
     Cài đặt nửa đậm nửa thường). Chiều cao hàng, thanh tab, nút tính theo mm, không theo cỡ chữ. Màn hình vẽ bằng
     UI_10 / UI_12 / SMALL (màn cũ), app Lua và trình đọc không đổi theo. **Chủ chọn (2026-12-16): làm mức Nhỏ, chưa làm Lớn.**
     **Đã làm** (39e6886c1, f20301f6f; v2.12.0): Cài đặt > Hiển thị > **Cỡ chữ giao diện: Mặc định / Nhỏ**
     (`uiTextSize`, sau Kiểu Thư viện); theme dựng lại khi cài đặt đổi (`InkTheme.cpp` builtStep), màn kế tiếp lấy cỡ
     mới. Giả lập Plus: chạm Nhỏ, chính trang Hiển thị, Hôm nay, Thư viện, Cài đặt vẽ cỡ nhỏ ngay, lưu `"uiTextSize":1`;
     X3 với Nhỏ: không vỡ. (máy) Chưa thử trên máy thật. Mức Lớn: còn lại như trên (tab bar / chip / ô sách co theo
     chữ, Plus thêm 18 pt thường).
178. [vừa/lớn] **Hướng dẫn bắt đầu khi cài mới** (chủ duyệt 2026-12-16). Hiện một lần khi cài mới (thẻ chưa có tệp
     cài đặt / state), không hiện khi cập nhật (khi đó là "Có gì mới", đổi nội dung 2.5.0 -> 2.12.0); mở lại được ở Cài
     đặt > Hệ thống > Hướng dẫn bắt đầu; bước nào cũng bỏ qua được, có "Bỏ qua tất cả"; chữ Anh / Việt theo bước 1.
     Bước: 1 Ngôn ngữ (English / Tiếng Việt + Tải thêm ngôn ngữ); 2 Wi-Fi; 3 Phông chữ đọc + từ điển (tải qua mạng);
     4 Màn hình ngủ (chọn kiểu: bìa, thẻ sách, ảnh riêng, tối, sáng...); 5 Tính năng: bật/tắt Pokémon, Vạn Quyển, Ứng dụng,
     Trình chiếu ảnh, giới thiệu Desk, Sách nói (Plus), Hỏi AI (X4 Pro, Plus; nút Cài đặt AI), Game Boy (X4 Pro), tay
     bấm Bluetooth - chỉ những gì máy có; 6 Đưa sách vào máy (USB, Chuyển tệp qua Wi-Fi, Calibre, OPDS, KOReader
     Sync); 7 Mẹo (tab, lật trang chạm / phím, giữ phím đổi tab, Cài đặt). Các bước mở trang Cài đặt có sẵn.
     **Đã làm 2026-12-16** (8e354ff60 + sửa; main, chưa phát hành): `WelcomeActivity`, `APP_STATE.welcomeStep` (1-7 bước
     đang làm, 255 xong; tệp state không có khoá = máy cũ = xong), đẩy lên trên Hôm nay trước "Có gì mới" (xong thì
     đánh dấu "Có gì mới" đã xem). Từ điển không tải qua mạng được: bước 3 chỉ cách chép StarDict vào /dictionaries.
     Ngôn ngữ mở Cài đặt > Thiết bị với bảng chọn ngôn ngữ (`goToSettingsLanguagePicker`), quay về Hôm nay thì hướng dẫn
     hiện lại ở bước đó; tải phông / Chuyển tệp khởi động lại vào chế độ mạng rồi quay về. Thử giả lập Plus (chạm) và
     X3 (phím): đủ 7 bước, chọn màn hình ngủ lưu đúng, Bỏ qua tất cả về Hôm nay. Sửa trong lúc thử: phím Xuống của X3
     cũng là phím trang nên nhảy bước (chỉ Trái / Phải đổi bước). (máy) Chưa thử trên máy thật; "Có gì mới" vẫn là
     nội dung 2.5.0 (đã đổi sang ghi chú từ 2.5.0 tới 2.12, revision 4).
     **Chủ yêu cầu (2026-12-16): coi mọi người dùng là mới, giới thiệu chi tiết hơn.** 2e07a41c8: tệp state không có
     khoá cũng bắt đầu ở bước 1 (máy cập nhật cũng thấy một lần); tối đa 10 bước theo máy (`buildSteps`): thêm
     Pokémon, Vạn Quyển, Sách nói / đọc to / AI (X4 Pro chỉ Hỏi AI, X3 không có bước này), chỗ đặt phông /.fonts,
     ảnh ngủ /.sleep, gói ảnh pokemon / vanquyen, gói giọng voices, ROM Game Boy, thống kê đọc. Ghi chú chữ nhỏ hơn và
     dòng "Vuốt lên / Bấm Xuống để xem thêm" khi trang dài. Thử giả lập Plus (10 bước) và X3 (9 bước).
     `scripts/dev/serial_reset_welcome.py <COM>` cho hướng dẫn hiện lại trên máy.

## H. Mạng và nội dung

59. [vừa] **Danh sách việc cần làm trên Desk; lịch ICS** (app Lua Notes là checklist riêng, không trên Desk).
60. [vừa] (một phần) **Ôn từ vựng kiểu FSRS** từ các từ đã tra (danh sách từ đã tra đã có) - có thể là app Lua.
61. [lớn] (một phần) **OneDrive, bot Telegram, cổng web đẩy sách** (đã có OPDS, Calibre Wireless, tải lên qua web,
    WebDAV, gửi sách giữa hai máy).

## I. Game Lua (chi tiết: [game-ideas.md](docs/development/game-ideas.md))

Không còn việc (62-64 bỏ, 2026-12-06).


## J. Bộ nhớ (chi tiết: [memory-optimization-plan.md](docs/development/memory-optimization-plan.md))

66. [vừa] **D** ngăn xếp render sang PSRAM, **E** RAM mất sau một vòng Wi-Fi (X4 Pro), **F/G** bảng glyph và bảng i18n
    nhỏ hơn. Flash hiện (2026-12-06, e9ea9d04c): X3 93,5%, X4 Pro 91,6%, Plus 91,9%.
    Chủ dự án 2026-12-06: chưa làm. Rủi ro: F font vẽ sai / font trên thẻ, sách dàn trang lại một lần; G ngôn ngữ
    cài từ thẻ phải cài lại; B giao diện Plus chậm hơn chút ở lần vẽ đầu.
150. **(máy)** [nhỏ] **Đọc log RAM của bìa sách trên X3 rồi chỉnh tiếp** (2026-12-14, chủ chọn A+B): nạp bản main lên
     X3, dùng vài ngày (Hôm nay, Thư viện lưới, mở vài sách), gửi `/.crosspoint/cover-ram-log.txt` (CSV: ms, phiên
     bản, máy, màn, sự kiện, heap trống, khối lớn nhất, khối PSRAM, ms giải mã, sách). Từ đó chỉnh: ngưỡng 64 KB
     (`cover_cache::MIN_BLOCK_FOR_DECODE`), có nên tạo bìa ở chỗ khác (sau khởi động - cách C), hay giải mã nhỏ hơn.
     **Log đầu tiên (2026-12-14, 120 dòng):** RAM không phải lỗi chính - X3 thường còn khối 90-114 KB, nhưng gần như
     mọi bìa "failed": sách của chủ đặt ảnh PNG tên `cover.jpg` (một cuốn JPEG tên `cover.png`), bộ giải mã chọn theo
     đuôi. Đã sửa (421c386f3): chọn theo byte đầu, bìa hỏng khi còn dư RAM ghi `.nocover` để không màn nào thử lại
     (Hôm nay / Carousel mất 2-3 s mỗi lần vào). Bản X3 421c386f3 đã chép vào thẻ của chủ. Còn xem ở log sau: sau
     một lần giải mã hỏng ở Hôm nay khối lớn nhất tụt 114 -> 51 KB và ở đó (phân mảnh hay rò bộ nhớ ở đường lỗi?);
     vài lần vào Hôm nay chỉ còn 86 KB trống.
     **Log thứ hai (bản 421c386f3, 2026-12-14):** bìa tạo được - 3 cuốn Carousel và 21 cuốn Thư viện "made", không
     còn thử lại bìa hỏng. Nhưng chậm: mỗi bìa PNG 2,3-6,2 s trên X3 (chỉ lần đầu, sau đó vẽ từ thẻ). Một lần ngay sau
     khởi động: bìa đầu tiên của Carousel "failed" và khối lớn nhất tụt 114 -> 49 KB, lần khởi động sau thì được. Có
     thể chỉnh: giải mã PNG nhanh hơn (bỏ dòng thừa khi thu nhỏ), chờ vài giây sau khởi động mới tạo bìa.
     **Đã làm cả hai (18365c020):** các màn (trừ lúc mở sách) chờ 10 s sau khởi động và chờ khi X3/X4 đang quét
     Thư viện; bìa hỏng 2 lần mới đánh dấu `.nocover` (lần đầu `.failed1`); PNG tính sẵn khoảng cột, tối đa 2 dòng
     nguồn cho một dòng đích. Log giờ có `opf= src= dec=` (ms đọc OPF / lấy ảnh ra khỏi sách / giải mã): log X3 sau
     sẽ cho biết 2-6 s nằm ở đâu (đoán: thẻ nhớ khi chép ảnh ra `cover_src`, hoặc đọc OPF sách 700+ chương). Bản X3
     ở C:/Users/VuTQ/firmware-test/firmware-x3-18365c020.bin.
     **Log thứ ba (bản 18365c020, 2026-12-14):** chậm nằm ở **đọc OPF** (`opf=` 164-5074 ms; sách truyện dịch
     nhiều chương 1,5-5 s), lấy ảnh ra 10-17 ms (một lần 685), giải mã 0,35-1,7 s. Hướng sửa tiếp: đọc OPF dừng ngay
     khi biết ảnh bìa (không đọc hết manifest hàng nghìn mục). Sau một bìa PNG khối lớn nhất còn tụt 98 -> 53 KB rồi
     hồi lại. Cùng lần đó chủ báo khởi động chậm và màn "Thẻ SD / Lỗi: lỗi chung" lặp lại (thẻ không ghi được lúc
     ngủ / khởi động lại: `queueStorageSaveAlert`, máy không ngủ được). Log dừng ở 13:08; chkdsk (chỉ đọc) thấy đúng
     một lỗi: `epub_8705137358581367715/cover_src.png.tmp` 512 byte, cluster đầu sai = đang ghi thì mất thẻ/khởi động
     lại. Trên PC thẻ ghi/đọc bình thường. Chưa rõ nguyên nhân (thẻ lỏng / rút khi máy chạy / thẻ yếu); chờ chủ kể
     thứ tự, sửa thẻ bằng `chkdsk D: /f`. Đề xuất (chưa làm): khi sync lỗi thì gắn lại thẻ, không lặp cảnh báo mãi.
     Đã chạy `chkdsk /f` (hết lỗi). Sau đó X3 vẫn báo lỗi thẻ cả khi đã sạc (54%) và với thẻ mới. Thẻ mới mang về
     `crash_report.txt` của bản **421c386f3** (ELF e3b1f8c65): chạy 43 phút rồi mất thẻ giữa chừng - đọc cũng hỏng
     (sách gần đây "missing", PokemonStore không mở được, duyệt thư mục lỗi READ_ERROR), sao lưu thống kê và sync trước
     khi ngủ hỏng - rồi treo ở `SettingsActivity::renderInk` dòng 2138-2142 (đọc `(*currentSettings)[i]` khi danh
     sách rỗng: MTVAL 0x124). Cùng lỗi mất thẻ ở bản cũ nên không do 18365c020; nghi khe thẻ / tiếp xúc của X3. Thẻ mới
     được X3 đọc ghi bình thường ít nhất một lần (library.idx, state.json, log bìa). Việc riêng: Cài đặt không được
     treo khi danh sách rỗng (kiểm tra bản hiện tại).
     Chủ (cùng ngày): máy mở lại được, đang lên bản mới nhất; nghi sụt nguồn khi pin yếu (số % pin của firmware trên
     X3 không đáng tin), chủ theo dõi thêm.
     **Log thứ tư (bản 18365c020, chủ: "bìa trong Thư viện vẫn chậm"):** 25 bìa, mỗi bìa 2-13 s; `opf=` 1,4-7,8 s
     (sách 2.400-4.400 chương: bìa nằm cuối manifest, mỗi mục bị ghi ra tệp tạm trên thẻ và so với mọi id trước),
     `src=` tới 6 s khi ảnh bìa lớn không nén (1,5 MB), `dec=` 0,4-3,9 s; "Bất Diệt Bá Thể Quyết" (4.377 mục)
     failed. **Đã làm (0e041e04f):** đọc OPF chế độ chỉ-tìm-bìa (không tệp tạm, không so id, dừng khi thấy bìa);
     simulator: đọc OPF nhanh 5-7 lần, cuốn 4.377 mục tạo được bìa. Bản X3 đã chép vào thẻ của chủ. Còn có thể làm:
     không chép ảnh bìa lớn ra `cover_src` mà giải mã thẳng từ sách (ảnh không nén).
     **Lỗi thẻ (chủ chọn làm cả 3, 17b9efbdc):** trước khi ngủ / khởi động lại thử lưu 3 lần rồi gắn lại thẻ
     (`SDCardManager::remount`); thẻ mất hay vẫn không ghi được thì máy **vẫn ngủ** (hết vòng cảnh báo); khởi động lại
     mà thẻ gắn được nhưng không ghi được thì hủy, cảnh báo "giữ nút nguồn để tắt rồi bật lại". Khởi động không thẻ:
     chỉ màn lỗi + "lắp thẻ, máy tự khởi động lại; giữ nguồn để tắt" (tìm thẻ mỗi 3 s / khi bấm phím), không vào
     Hôm nay. Cài đặt dựng lại danh sách dưới khóa vẽ. Thử trên simulator X3 (mất thẻ, không ghi được, không thẻ:
     Back đứng yên, giữ Power tắt); chưa thử "lắp thẻ thì tự khởi động lại" và chưa thử trên máy thật. Màn không thẻ
     hiện tiếng Anh (ngôn ngữ nằm trong cài đặt trên thẻ).
     **Log thứ năm (bản 0e041e04f):** `opf=` giờ 0,15-1,5 s (thường 0,4-0,8; trước 1,4-7,8), "Bất Diệt Bá Thể Quyết"
     có bìa (1,3 s); chậm còn lại là `src=` (tới 6,4 s: PNG 1,45 MB không nén) và `dec=` (0,2-4 s). Hai cuốn không
     bìa đúng là không làm được: "Đại phong thủy sư" không khai báo bìa, "Danh Sách Người Chơi" là WebP tên cover.png.
     **Đã làm:** bìa không nén giải mã thẳng từ sách (`ZipFile::storedEntryRange`, PNG đọc từ vị trí trong sách, JPEG
     qua `JpegToBmpConverter::setInputWindow`), không chép ra `cover_src`; simulator: ảnh bìa giống từng byte, cả
     JPEG baseline/progressive không nén. Còn lại: thời gian giải mã ảnh lớn; WebP chưa đọc được.
     **Log thứ sáu (bản e4dcae8e2):** `src=` 40-100 ms với bìa không nén; giải mã chiếm gần hết (PNG 300x400 ~1 s,
     1024x1536 5,6 s, 2048x3072 6,2 MB 17,4 s). Chủ: trong lúc làm bìa máy không nhận phím. **Đã làm:** mọi phím /
     chạm dừng bìa đang làm ngay (`cover_cache::setCancelCheck` -> JPEG, PNG mới có `setCancelCheck`, đọc OPF chỉ-bìa)
     ở Thư viện, Carousel, Hôm nay; Hôm nay/Carousel làm bìa ở cuối lượt, sau phím. Simulator: dừng trong 3-14 ms.
     **Log thứ bảy (bản e68764fef):** phím đã dừng được bìa ("cancelled" rồi làm lại sau). Chủ: sang trang Thư viện
     thì trang trắng, chờ bìa xong mới hiện. **Đã làm (915925d7e):** vẽ trang (tên sách, bìa có sẵn) trước, xong mới
     làm bìa thiếu. Kèm (40b61eb6a): phím lúc đọc OPF bị tính "failed" (đọc ZIP coi dừng là đọc xong) - giờ là
     "cancelled"; chép bìa nén ra thẻ cũng dừng được (4,3 s một cuốn). Bản X3 40b61eb6a đã chép vào thẻ.

151. **BỎ (2026-12-15, chủ: đổi lại cách dùng phím cũ; 8dc5f17bc hoàn tác f8a68f614; bce2a3233 giữ kiểu mới sau
     Cài đặt > Điều khiển > Kiểu phím, mặc định Cũ)** [nhỏ] **Thử phím mới trên X3** (2026-12-14, chủ chọn): máy không cảm ứng (X3, X4, X4 Classic) bấm phím
     trước = lên/xuống (giữ = lật trang), phím cạnh = lật trang danh sách / bước ngang, **giữ phím cạnh = đổi tab**
     (cứ 0,8 s thêm một tab); menu và Cài đặt theo lại CrossInk gốc (phím trước lên/xuống, phím cạnh đổi nhóm/giá trị).
     Thử trên simulator X3; bản X3 f8a68f614 ở C:/Users/VuTQ/firmware-test (thẻ đã rút, chưa chép). Xem trên máy: menu
     trong sách, Pokémon/Vạn Quyển, ngang màn hình. X4 thường không có máy để thử.
152. [nhỏ] **Smoke test X3 hỏng ở "Full Library did not build its deferred index"** (có từ khi Thư viện quét ngầm,
     2026-12-13; thấy 2026-12-14 trên main sạch): base, --home-navigation, --lua-apps dừng ở đó nên không chạy tới các
     bước sau. Đã thử chờ library_scan xong trong bước đó: chỉ mục dựng xong (needsRefresh=0) nhưng LibraryActivity vẫn
     0 dòng - xem lại dữ liệu mẫu của bước "Recent Library" (simulatorSetView(1)) với cách quét mới.
153. **(máy)** [nhỏ] **X4 Pro chậm từ lúc bật máy sau khi lên v2.10.0** (2026-12-14, một người dùng, thẻ 11k sách):
     Thư viện ghi "1/951 Đang cập nhật..." = việc quét ngầm đang chạy. Trên S3 nó chạy ở lõi riêng nhưng dùng chung thẻ
     và không dừng khi bấm/chạm, nên mọi lần đọc thẻ của Hôm nay/Thư viện phải chờ. Sửa (4587dbc39, chưa push): sau mỗi
     phím hoặc chạm việc quét nhường thẻ 2 s. Ảnh build: C:/Users/VuTQ/firmware-test/firmware-x4-pro-4587dbc39. Chưa
     biết vì sao máy quét lại sau khi bật (chỉ mục mới có tên file, sách thêm qua USB/web, hay chỉ mục hỏng): xin
     /.crosspoint/cover-ram-log.txt. Ảnh bìa làm lại (2.10 lưu một cỡ ở chỗ mới) và bìa làm khi mở sách (không ngắt
     được) cũng có thể góp phần. Cách quay về 2.9.0: firmware-x4-pro.bin của release v2.9.0 + Cài đặt > Cập nhật
     chương trình cơ sở thẻ SD.
     **Log chẩn đoán (8d7d5240f, 2026-12-15, chưa push)**: `/.crosspoint/library-scan-log.txt` (và serial `[LIBSCAN]`):
     mỗi lần khởi động một dòng "boot:" (giữ chỉ mục / không có file / chỉ mục dựng không có metadata nên quét lại /
     quét lại khi khởi động), mỗi lần quét "start reason=<ai làm chỉ mục cũ>", "progress" mỗi 10 s, "end" với số sách,
     thư mục, số EPUB đọc metadata, thời gian chờ phím/chạm, và độ trễ vòng lặp chính (loop_max, slow200, slow1000) lúc
     quét và 30 s sau đó để so. Giả thuyết cần log xác nhận: lần quét đầu theo tên file ghi chỉ mục metadata=0; lượt
     đọc metadata 11k EPUB (OPF 0,2-5 s/cuốn trên X3) chưa xong thì mỗi lần bật máy chỉ mục không được giữ ("boot_metadata_pass")
     và quét lại toàn bộ. Bản thử X4 Pro (có CROSSINK_SERIAL_INPUT): C:/Users/VuTQ/firmware-test/firmware-x4-pro-8d7d5240f.
     **Đo trên X4 Pro của chủ (2026-12-15, thẻ 285 sách, bản 3cb9a1a5f):** mục lục chỉ có 8 cuốn trong khi thẻ có 285
     (sách chép từ máy tính không làm chỉ mục cũ; máy không tự biết). Đọc metadata 298 EPUB lần đầu: 74 s (~0,25 s/cuốn;
     11k cuốn ~45 phút). Quét lại khi metadata đã có: 3,5-23 s cho 285 cuốn (12-80 ms/cuốn; 11k cuốn ~2-15 phút). Chỗ
     giật thật: Thư viện **làm bìa trên vòng lặp chính** (2,5 s/cuốn khi không quét, 4,5-5,8 s khi đang quét: quét
     và làm bìa tranh nhau thẻ), vòng lặp bị chặn tới 5,6-6,2 s, lệnh chạm qua serial không được nhận kịp. Sau khi
     quét xong vòng lặp tối đa 57-92 ms. Hướng sửa (chờ chủ chọn): (a) quét dừng hẳn khi bìa đang làm; (b) làm bìa
     trên một task riêng ở S3; (c) phát hiện sách chép từ máy tính (thời gian sửa thư mục) để khỏi phải Quét lại tay.
     **Chủ chọn (2026-12-15): danh sách sách ưu tiên, bìa làm ngầm ở tiến trình ưu tiên thấp, chỉ cho trang đang xem.**
     Đã làm (8af81e663, `src/util/CoverWorker`): X4 Pro / Plus làm bìa trên task ưu tiên thấp nhất ở lõi 0, chờ khi
     đang quét, 2 s sau phím/chạm, ngoài các tab; lật trang thì bỏ bìa dở và làm bìa trang mới. Đo trên X4 Pro của chủ:
     vòng lặp tối đa 55-77 ms lúc quét lại (trước 5,6-6,2 s), lật trang được nhận ngay lúc bìa đang làm, bìa nền
     3,6-5 s/cuốn. X3/X4 giữ cách cũ (làm bìa trên vòng lặp sau khi quét xong). Còn lại: (c); thử trên Plus; người
     dùng 11k sách thử bản mới.
     **Thẻ 10k sách (2026-12-15, X4 Pro + Plus của chủ):** cả hai giữ chỉ mục cũ (285 / 4 cuốn) tới khi bấm Quét lại;
     quét đọc metadata ~2 cuốn/s (X4 Pro) - 2,5 cuốn/s (Plus) => 10k cuốn ~1-1,5 giờ trước khi Thư viện thấy cuốn nào.
     Mở sách giữa lúc quét: sách mở ngay, quét dừng ("paused: screen") tới khi ra. Vòng lặp tối đa ~75-160 ms; một
     lần X4 Pro đứng 14,4 s trước khi mở sách, chưa rõ chủ bấm gì. **Chủ chọn (A):** mỗi lần quét đọc tối đa 150 sách
     mới, còn lại vào chỉ mục theo tên file, lượt quét sau đọc nốt (3115a7bf1, `metadataParseLimit`,
     `/.crosspoint/library-meta-pending` để bật máy lại vẫn quét tiếp). Để sau (B): X4 Pro / Plus quét chậm cả lúc
     đang đọc thay vì dừng.
     **Đo bản (A) (3115a7bf1, thẻ 10k):** Thư viện có đủ 10292 cuốn sau 494 s trên X4 Pro, 10016 sau 395 s trên Plus
     (150 cuốn đọc metadata ~2 phút, ~8250 theo tên file ~30-100 cuốn/s, **sắp xếp + ghi chỉ mục ~2,7 phút** - nên
     sắp trong PSRAM trên S3, chưa làm). Lượt đọc tên thật sau đó ~1 cuốn/s (~1-2 giờ), bị huỷ khi máy tự ngủ (đi
     tiếp nhờ library.meta). Mở một cuốn chưa mở lúc đang quét: X4 Pro đứng 13 s, Plus 52 s (book.bin 15,6 s + làm
     bìa 25,8 s trên vòng lặp). Đã sửa (chưa đo): quét dừng trước khi màn sách mở (da0b0aca8), Thư viện "Đang cập
     nhật... N cuốn" (db62f8c0b), X4 Pro / Plus không làm bìa lúc mở sách (a1c371f35), bìa của trang đang xem đi trước
     việc quét (dd9d82726; trước đó bìa chờ hết lượt quét 1 giờ). Chủ bỏ lệnh serial CMD:LIBRESET (xoá tay
     library.idx/.bak/.meta/.metd/-meta-pending trong /.crosspoint để quét lại từ đầu).
     2026-12-15 (e06acfcf1): quét nhường thẻ 10 s sau phím/chạm (lúc đứng còn ~2-4 s do quét). Đo: đọc tên ~25
     cuốn/phút (~2,4 s/cuốn, phần lớn là dò thư mục 10k mục ~2 MB mỗi lần mở) -> ~4 giờ máy thức cho 6k cuốn còn lại.
     51626d1ed: Thư viện > Thêm "Dùng thông tin trong sách" Bật/Tắt (công tắc libraryUseMetadata của CrossInk, bị ẩn từ
     giao diện Inkdex); Tắt = chỉ tên tệp, không mở sách. Chưa làm (chờ chủ): script chia /books thành thư mục con,
     mở tệp theo vị trí trong thư mục, tách tác giả từ " - Tác giả" khi Tắt, "Xoá ảnh bìa" trong Tệp & Bộ nhớ đệm.
     Đo với Tắt (34fb2b2f8): X4 Pro 10292 cuốn 390 s, Plus 10016 cuốn 289 s. f3066d389: cài đặt Thư viện của màn tìm
     kiếm (Hiển thị tệp, Sách đã đọc xong) áp dụng cả tab Thư viện; nhãn "EPUB, MOBI, AZW3" / "XTC, XTCH, CBZ".
     X3 (log trên thẻ, đọc qua X4 Pro 2026-12-15, bản e06acfcf1): mỗi lượt quét 10242 mục chạy 22-25 phút rồi hỏng
     (failure=1) gần cuốn ~9870-9880, 60 s sau quét lại, nhiều vòng; chỉ mục giữ 234 cuốn, X3 không làm bìa nào. Cùng
     lúc máy tính báo lỗi đọc khối trên thẻ đó (Explorer treo; X3 vẫn đọc được). b7ffa8ce9: dừng sau 2 lượt hỏng liền
     (tới Quét lại sách / thay đổi trên thẻ / khởi động lại), log ghi "error: <lỗi cuối của builder>". Chưa biết lỗi cụ
     thể; thẻ nghi hỏng. Chủ chấp nhận thẻ cũ hỏng, làm thẻ mới (chép từ thẻ Plus, đã dọn chỉ mục + bìa, b7ffa8ce9 trên
     thẻ). **Chủ bỏ (2026-12-15):** chia /books thành thư mục con, tách tác giả từ tên tệp, "Xoá ảnh bìa".
     364e1c414: X4 Pro / Plus giữ CPU ở xung tối đa khi task bìa làm việc (`cover_worker::holdsFullClock`, chờ 300 ms
     sau khi đổi xung). 097e6fb9c: bước sắp xếp đọc một bản sao gọn của stage trong PSRAM (X4 Pro / Plus; 144 byte +
     chữ mỗi cuốn thay vì đọc thẻ ngẫu nhiên ~10 lần/cuốn); host test so từng byte với bản dựng từ thẻ. Chưa đo trên
     máy (lượt đọc thông tin trên X4 Pro 8dd7d5a60 đang chạy: ~5000 cuốn đầu trong 100 s, sau đó ~0,3 cuốn/s).
     **Chủ yêu cầu (2026-12-15): X3 quét tiếp từ chỗ dừng như Pro.** 9ff79dce3: lượt quét bị huỷ (X3/X4 khi mở
     sách; mọi máy khi ngủ / USB Drive) giữ stage + `/.crosspoint/library.resume` (vị trí trong từng cấp thư mục, khoá
     trùng, sách cũ đã khớp, bộ đếm); lượt sau đi tiếp từ đó, hoặc chỉ sắp xếp lại nếu đã duyệt xong. Thay đổi trên
     thẻ (chép/xoá/USB/Quét lại sách...) bỏ điểm dừng. Bước sắp xếp không chia nhỏ được: dừng giữa nó thì sắp lại
     từ đầu (không duyệt lại). Host test: dừng ở mọi nhịp rồi quét tiếp ra đúng từng byte như quét một mạch. Chưa
     thử trên máy; log "end ... resumed=<1 duyệt|2 sắp xếp>@<số sách>".
     **Log thẻ X3 mới (b7ffa8ce9, Tắt đọc thông tin, ~10k cuốn):** duyệt ~900 cuốn đầu ~50 cuốn/s rồi ~7-8 cuốn/s (10k
     ~20 phút); 2 lượt bị huỷ khi mở sách (mất 149 s và 1114 s), 1 lượt **hỏng ở ~9197 cuốn** (failure=1) - thẻ cũ
     hỏng ở ~9870: nhiều khả năng lỗi firmware hoặc một tệp, không phải thẻ. Log chỉ có câu tóm tắt "staging failed".
     **Chủ chọn (2026-12-15): Thư viện có sách dần trong lúc quét, mốc 100 → 500 → 2000 → 5000, mọi máy.**
     e9dd05158: thẻ chưa có chỉ mục thì tới mỗi mốc lượt duyệt dừng như khi huỷ, dựng + cài chỉ mục các cuốn đã có,
     rồi duyệt tiếp (không làm khi đã có chỉ mục cũ: nó sẽ giấu sách chưa duyệt tới). Bật máy còn library.resume thì
     quét tiếp ("boot: a stopped scan goes on"). Log giữ lỗi ĐẦU TIÊN của builder (trước đó giữ lỗi cuối), câu tóm tắt
     nói bước nào hỏng; log end có "partial=<số chỉ mục giữa chừng>". Chưa thử trên máy.
     **Chủ báo (2026-12-15): Pro và Plus không hiện số sách đã quét.** Thấy trong mô phỏng X4 Pro: quét đứng hẳn ở
     100 cuốn (wait_covers mãi). `backgroundHoldsClock()` (main.cpp) dừng ở `library_scan::running()` nên
     `cover_worker::holdsFullClock()` không được gọi, bìa không bao giờ bắt đầu, lượt quét chờ bìa của trang đang
     hiện. Từ e9dd05158 Thư viện có sách trong lúc quét nên lộ ra. Sửa ecbbfe46c (gọi đủ cả ba); mô phỏng: 3600
     sách quét xong 15 s + 5 s đọc thông tin. Mô phỏng lại dựng được (ca5d9dc49). Chưa thử trên máy.
     **X3 (6c51f8de5, thẻ 10.016 sách một thư mục, tắt đọc thông tin, 2026-12-15): quét trọn không lỗi** (lỗi ở ~9200
     không lặp lại). Mốc 100 sau 4 s, 500 sau 23 s, 2000 sau 123 s, 5000 sau 868 s; duyệt xong 1746 s, sắp xếp ~440 s,
     tổng 36 phút. Cùng ngày: ab4c12b33 (chỉ mục dở dang của lượt bị cắt ngang không còn là chỉ mục cũ: Plus hiện 100
     cuốn tới hết lượt), c17d3d2db (tắt Đọc thông tin dừng được lượt quét: tick() ghi đè stopFlag), 8439f200f (Hôm
     nay/Thư viện tra sách gần đây 1 lần, nhớ theo libraryPathRevision: X4 Pro 10.293 tệp trong /books, tra 1 tên
     giữa thư mục 1,5 s; vào Hôm nay 1,9 s -> 0,2 s). Còn: làm bìa băng chuyền mở EPUB trong thư mục lớn ~1,7 s và
     giữ thẻ (đề xuất: nhớ vị trí tệp trong thư mục để mở thẳng).
     **803519f2d (chủ yêu cầu, 2026-12-15): HalStorage nhớ vị trí trong thư mục (dirIndex) của tệp tra chậm >= 20 ms,
     64 ô, mở thẳng bằng FsFile::open(dir, index) rồi so tên; lưu /.crosspoint/path-places.bin trước khi ngủ.** X4 Pro
     sau khi nạp: không còn dòng STALL khi chuyển tab; Hôm nay có danh sách sau 0,2 s, vẽ xong ~1,8 s; Thư viện lần
     làm mới đầu ~1,4 s (phần còn lại là vẽ + e-ink). Plus đã nạp, chưa đo. X3: bản 803519f2d chưa lên thẻ.
154. **(máy)** [?] **Metalio Plus thấy tay cầm Bluetooth nhưng không kết nối được** (2026-12-14, chủ báo, ghi lại để
     làm sau): Cài đặt > Hệ thống > Bluetooth quét ra tay cầm, ghép không xong. Tay cầm ShanWan Q36, chế độ HID, đã
     ghép được với các máy Xteink (X4 Pro chạy NimBLE-Arduino): lỗi nằm ở phía Plus. Chưa biết màn hình báo gì. Plus dùng lớp NimBLEIdf của mình trên host NimBLE của IDF (chỉ UUID 16-bit, một
     client, chưa thử ghép thật trên S31 - xem bullet Bluetooth trên Metalio Plus trong CLAUDE.md). Bắt đầu bằng một
     bản thử có CROSSINK_SERIAL_INPUT + FREEINK_BLE_HID_REPORT_DEBUG=1, đọc log serial lúc ghép.
155. **(máy)** [nhỏ] **Thử Carousel bìa nghiêng trên máy** (làm 2026-12-15, chủ yêu cầu 2026-12-14 "bìa hai bên phải
     nghiêng như CrossInk"; main, chưa push): xem "Đã xong" 2026-12-15. Chỉ mới xem trong trình giả lập X3. Cần xem: thời
     gian vẽ Hôm nay trên X3 (đọc bìa lưu trên thẻ 5 lần thay vì 3), bìa nghiêng trên X4 Pro / Plus, máy xoay ngang.
## K. Chờ chủ dự án quyết

Không còn việc (119 và 142 đã duyệt 2026-12-11, xem nhóm N).

## L. Ý tưởng AI cho Plus (đề xuất 2026-12-06, chờ chủ dự án chọn)

Đã có: Hỏi AI (ôn truyện, hỏi trang, dịch, từ vựng, giải thích đoạn chọn, lưu ghi chú), trợ lý giọng nói (tra từ,
Pomodoro, sách, nhắc việc, ghi chú, giờ, thời tiết, phiên dịch). Mỗi câu hỏi hiện là một lượt, không hỏi tiếp được;
chưa gửi ảnh cho AI.

84. [nhỏ] **Điều khiển máy bằng giọng nói**: thêm công cụ cho trợ lý - lật trang, sang chương N, đánh dấu trang, chỉnh
    đèn / âm lượng, bắt đầu / dừng đọc to, mở sách nói.
85. [vừa] **Hỏi tiếp** trên màn câu trả lời Hỏi AI (giữ vài lượt hội thoại, cùng ngữ cảnh trang / sách).
86. [nhỏ] **Nhân vật đến trang này** (không tiết lộ): ai là ai, quan hệ - cùng cách lấy chữ như Ôn lại truyện.
87. [nhỏ] **Câu hỏi ôn tập** cuối chương (trắc nghiệm / tự luận ngắn, chấm bằng AI) - cho sách học, sách ngoại ngữ.
88. [vừa] **Thẻ từ vựng từ AI** + ôn kiểu FSRS (gộp với 60): từ đã tra + nghĩa trong câu do AI viết.
89. [vừa] **Đọc song ngữ**: dịch cả chương ở nền, lưu ra thẻ, hiện câu dịch dưới từng đoạn hoặc đọc to bản dịch.
90. [nhỏ] **Tóm tắt ghi chú của sách**: AI gom đoạn trích / ghi chú trong `/notes/<sách>.md` thành bản tóm tắt.
91. [nhỏ] **Gợi ý sách tiếp theo** từ Thư viện và lịch sử đọc (chỉ gửi tên sách / tác giả).
92. [vừa] **Giải thích hình trong sách** (sơ đồ, bảng, công thức): gửi ảnh cho Claude / Gemini / ChatGPT - cần thêm
    phần gửi ảnh vào lib/AiCore.
93. [nhỏ] **Bản tin buổi sáng** khi báo thức kêu: thời tiết, nhắc việc trong ngày, mục tiêu đọc - trợ lý đọc to.
94. [vừa] **Luyện nói tiếng Anh**: chế độ hội thoại (như Phiên dịch) - trợ lý sửa câu, gợi ý cách nói.
95. [lớn] **Bài báo thành sách**: gửi link từ điện thoại (trang Wi-Fi của máy), AI lọc nội dung, lưu EPUB vào Thư viện.

Ứng dụng xoay quanh AI (ô riêng trong Ứng dụng; Plus, phần chữ cũng chạy trên X4 Pro):

96. [vừa] **Trò chuyện với Pokémon của bạn**: trợ lý đóng vai Pokémon đang theo bạn (tên, hệ, cấp, sách vừa đọc) -
    khen chuỗi ngày đọc, hỏi về sách, nhắc mục tiêu. Gắn trò chơi với việc đọc.
97. [vừa] **Ghi âm bài giảng / cuộc họp**: micro của Plus ghi, AI chép lời và tóm tắt vào `/notes/` (chép lời theo đoạn
    khi có Wi-Fi; giới hạn độ dài do RAM / mạng).
98. [vừa] **Nhật ký bằng giọng nói**: mỗi tối nói vài câu, AI viết thành nhật ký ngày, cuối tuần tóm tắt.
99. [vừa] **Truyện tương tác**: AI kể, người đọc chọn hướng đi (bàn phím hoặc giọng nói); truyện trước giờ ngủ cho trẻ,
    đọc to bằng giọng có sẵn.
100. [vừa] **Gia sư ngoại ngữ**: bài học ngắn mỗi ngày từ chính sách đang đọc, hội thoại, thẻ từ (gộp 88 / 94).
101. [nhỏ] **Trò chơi với AI**: 20 câu hỏi, nối từ, đố vui theo chủ đề - bằng giọng nói.
102. [vừa] **Tin tức đọc to**: lấy RSS / trang tin, AI tóm tắt, đọc to như bản tin.
103. [vừa] **Trò chuyện bằng chữ** với lịch sử lưu trên thẻ (bàn phím, như ChatGPT) - cho khi không tiện nói.
104. [lớn] **AI cho app Lua** (`smudge.ai_ask()`): app trong App Store tự gọi AI qua key của máy - app AI mới không cần
    bản firmware mới. Chỉ X4 Pro / Plus; cần giới hạn số lần gọi và hỏi người dùng trước khi gửi.

## M. Vạn Quyển (chi tiết và thứ tự: [vanquyen-handover.md](docs/development/vanquyen-handover.md) "Start here")

Mọi ý đã duyệt đều đã làm (xem "Đã xong", 2026-12-10); ý mới cần đề xuất trước khi làm. Không còn việc mở. Chưa thử trên máy thật nào
từ tông môn trở đi; chưa thử trên X3/X4/X4 Classic. Gói ảnh trên thẻ cần tạo lại cùng v2.8.0 (mục 2).

## N. Ý tưởng từ TSM Reader (xem 2026-12-10, chờ chủ dự án chọn)

[TSM Reader](https://anhnm.github.io/tsm-reader/index.html) 1.3.9 (2026-12-09): firmware tiếng Việt chỉ cho Metalio
E-Ink 4 Plus, nhánh của KiikoRead. Giấy phép riêng "LicenseRef-Kiikoread-Personal-Study-1.0" (học và chia sẻ phi thương
mại), không thấy repo mã nguồn: **chỉ lấy ý tưởng, không chép mã**. Phần đã có ở ta: Telex, đọc to tiếng Việt / Việt +
Anh, Đồng bộ KOReader, OPDS, Pomodoro, thời tiết Open-Meteo và lịch âm (Desk), thống kê đọc, ghi chú, thao tác nhanh,
nạp firmware trên web có sao lưu, cập nhật qua Wi-Fi và thẻ SD. Phần chưa có:

119. [vừa] **Truyện tranh CBZ** (Plus trước): mở `.cbz`, tương phản "Đậm" / "Đậm hơn", chạm đúp phóng một khung tranh,
    trang đôi tự xoay ngang. **Đã duyệt 2026-12-11, làm sau 142:** chỉ X4 Pro / Plus (PSRAM), phóng lưới 2x2, trang đôi tự
    xoay ngang ([cbz-mobi-proposal.md](docs/development/cbz-mobi-proposal.md)). **Đã làm 2026-12-11** (v2.9.0; thử
    trên X4 Pro và Plus): `.cbz` mở bằng trình đọc XTC, giải mã sẵn trang sau (lật 1,5 s X4 Pro / 2,9 s Plus; trang chưa
    giải 4,6 / 5,9 s), Phóng to 2x2 (menu hoặc chạm giữ; ô đầu 5,6 / 9 s, các ô sau 1,7 / 3,6 s), Tương phản 3 mức,
    Đọc phải sang trái (lưu theo truyện), trang đôi vẽ xoay ngang. Chạm đúp như đề xuất không làm: mỗi lần chạm đã lật
    trang, nên dùng chạm giữ. Chưa có: tên ComicInfo trong Thư viện (đang là tên tệp), trang WebP.
144. [vừa] **CBZ: lật trang nhanh như XTC**. **Đã làm 2026-12-11** (chủ máy: "làm phần 2-3"; có từ v2.9.0, chỉ thử
    trên simulator): bộ đệm cả trang giữ lâu dài trong `pages_c<tương phản>/<trang / 100>/` (không xoá sau 4 trang),
    rảnh 5 s thì luồng vẽ giải thêm một trang, cắm sạc thì không tự ngủ tới khi xong, menu "Chuẩn bị cả truyện" (số
    trang đã xong, bấm để chạy liền / dừng). Chưa làm: nén / gói 4 bit (Plus vẫn 830 KB một trang), kiểm tra chỗ trống
    trên thẻ (3 lần lỗi liền thì dừng). Cần đo trên máy: lật trang đã chuẩn bị, thời gian chuẩn bị, pin khi chạy nền.
    **2026-12-12 thử trên máy:** sửa tệp 2.176 trang treo Plus (hết RAM trong vì tên trang), lật trang / Back bị mất khi
    đang giải nền (nay mọi đầu vào dừng phần giải nền), một lần Plus tự khởi động lại khi chuẩn bị nền (giữ xung CPU);
    số đo và phần còn thấy trong cbz-mobi-proposal.md "Tiến độ CBZ". Đính chính: bộ đệm trang vốn đã ở cỡ màn hình và giữ trong PSRAM từ v2.8.2; ~1,3 s của mỗi lần lật là màn hình tự
    làm mới mức xám (XTCH cũng chịu), nên cái chậm thật là trang chưa giải. Đề xuất ban đầu: Vì sao chậm hơn XTC:
    XTC / XTCH là trang màn hình dựng sẵn (1 bit / 2 bit, không có bản 16 mức), máy chỉ đọc 100-200 KB; bộ đệm CBZ hiện
    là 1 byte / điểm ở cỡ ảnh gốc (~1,9 MB một trang 1209x1612), phải đọc lại rồi co, nên trang đã giải sẵn vẫn 1,5 s
    X4 Pro / 2,9 s Plus. CBZ đúng cỡ màn hình vẫn phải giải JPEG (ước 0,5-1 s). Cách làm:
    1. Đo trước trên Plus: đọc + vẽ một trang dựng sẵn 4 bit 684x1216 (416 KB) mất bao lâu (cần máy).
    2. Máy tự chuyển như MOBI nhưng **dần dần**: mỗi trang giải mã một lần, dựng đúng cỡ màn hình, dither sẵn (Plus
       16 mức 4 bit, X4 Pro 4 mức 2 bit), ghi vào tệp trang của truyện; lật trang đọc thẳng tệp đó. Chuyển các trang phía
       trước khi đang đọc, chuyển tiếp khi rảnh / đang sạc; trang chưa chuyển mở như hiện nay. ~3,5 s một trang: 17 trang
       ~1 phút, tệp 611 MB (2.176 trang) ~2 giờ. Thẻ: ~416 KB / trang Plus (~900 MB cho tệp 611 MB khi chưa nén), ~96 KB
       / trang X4 Pro; thử nén (nền trắng); có mục xoá bản đã chuyển. Phóng to vẫn lấy ảnh gốc.
145. [lớn] **CBZ: xem từng khung tranh**. **Đã làm 2026-12-11** (v2.9.0, chỉ thử trên simulator X4 Pro và trên
    trang quét thật bằng host): `comic::findPanels` (X-Y cut, khe hẹp cần viền khung hai bên, lượt nới khi nét vẽ tràn
    khe), menu "Xem từng khung" (lưu theo truyện), một lần giải mã mỗi trang ở mức phóng chung (tối đa 1,8x), quanh khung
    tô trắng, giải sẵn trang sau. Vòng 2 (cùng ngày, thử trên 80 trang quét): khe xám 1 px giữa hai viền khung
    cũng tách; trang mà phần lớn mảnh không có viền (bìa, tranh minh hoạ, trang chữ) hiện cả trang. Còn sai: bố cục
    chéo và tranh tràn lề hiện cả trang, vài hàng còn dính nhau. Vòng 3: phần lớn không có khe thẳng thì tách theo "đảo
    mực" (ý từ ccSplit của Banana, MIT) khi mỗi đảo có viền ít nhất 3 cạnh: 4 trang khe xiên tách tốt hơn (40, 62, 63, 77),
    không trang nào kém đi; tranh nối liền nhau ở 480 px (trang 13) vẫn cả trang. Đã so với bản web trên 80 trang: web
    tốt hơn ở khe xiên, kém hơn ở bìa/trang chữ (cắt vụn) và trang nhiều khung nhỏ (gộp hàng). Vòng 4: tách trên ảnh xám
    trước khi rải chấm (dither), lưu `k<n>.pnl` cạnh trang: khoảng 50/80 trang tốt hơn (trang 13, 19, 21, 32, 60, 62, 63...);
    ảnh gốc to hơn không thêm gì. Truyện đã chuẩn bị trước đó giải mã lại mỗi trang một lần khi xem từng khung. Ngoài ra khung không viền đôi khi bị chia, trang nền tối không tách. Simulator Plus
    không có bộ giải JPEG progressive nên không ghi được bộ đệm 16 mức (chỉ ở simulator). Cần thử trên máy. Đề xuất: chuyển thuật toán "smart panels" của
    [Banana Comic Converter](https://github.com/seethroughme/Banana-Comic-Converter) (MIT, ghi nguồn) sang C++: tìm
    khoảng trắng giữa khung, chia theo thứ tự đọc (cả manga phải sang trái) trên ảnh thu nhỏ (ước < 0,3 s / trang); mỗi
    khung phóng vừa màn hình, dựng sẵn vào tệp trang của 144.
146. [vừa] **Banana Comic Converter trên site** (`site/convert.html`, đề xuất 2026-12-11; chủ máy trả lời "ko", để sau):
    giữ nguyên tệp gốc + script Inkdex riêng, nhóm cấu hình Inkdex (bản gốc đã có Plus 684x1216), CBZ ảnh xám một kênh
    đúng cỡ màn hình, 16 mức cho Plus. Bản gốc xuất JPEG màu 3 kênh từ canvas; đã ghi `<Manga>YesAndRightToLeft`, máy
    ta đọc được.
147. [lớn] **CBZ: máy tự chuyển thành sách khung (XTCH)**. **Xong, phát hành v2.9.0 (2026-12-12)**, thử trên Plus của
    chủ máy (One Piece 01, 1032 trang, 16 màu). Sửa sau khi thử trên Plus: giữ nguyên xung nhịp khi còn truyện trong
    hàng chờ (đổi xung nhịp đổi tốc độ MSPI dưới task chuyển, ghi đè bộ nhớ: con trỏ I2C hỏng); đóng gói 8 hàng một
    lần, nội suy số nguyên (double trên S31 là phần mềm: watchdog ở trang 46), hook nhường CPU 200 ms trong các vòng
    lặp lớn, ghi thẻ từng khúc 32 KB (nhả khoá thẻ cho giao diện; ghi nhanh gấp ~3). Chủ máy đổi: chạy ngay khi bấm
    Bắt đầu, không chờ máy rảnh, bấm phím không dừng trang (vẫn chờ khi mở truyện CBZ, khi ngủ, khi USB Drive).
    Màn cấu hình nhớ lựa chọn trước (của truyện đó, không có thì lần gần nhất). Bấm giữ truyện trong Thư viện -> "Chuyển thành khung" -> chọn Màu (4 / 16 màu, 16 chỉ hiện
    trên máy có 16 mức: Plus), Chiều đọc (phải sang trái / trái sang phải), Dựng trang (mix: trang đôi xoay ngang;
    dọc toàn bộ: trang đôi chia hai nửa theo chiều đọc; ngang toàn bộ: mọi màn xoay) -> "Bắt đầu chuyển"; mặc định
    4 màu, phải sang trái, mix. Máy làm ngầm (`src/comic/ComicConversion`, task riêng, ngăn xếp PSRAM) ngay khi bấm
    Bắt đầu (ban đầu chờ 5 s không bấm; bỏ theo chủ máy), không làm khi mở truyện CBZ; cắm sạc thì không tự ngủ tới khi xong; tiến độ
    giữ qua giấc ngủ (`<cache>/convert/job.bin`). Mỗi trang giải mã một lần thành ảnh xám (`RenderConfig::grayOnly`),
    tìm khung như 145, mỗi khung một màn (phóng tối đa 2x ảnh gốc), trang không khung một màn cả trang. Xong thì
    `<cache>/panels.xtch` + `panels.map` (màn đầu của mỗi trang CBZ); mở CBZ là mở sách khung (vị trí đọc
    `progress_panels.bin`, vẫn ghi trang CBZ vào `progress.bin`), chương theo thư mục trong CBZ. 16 màu: sau bit XTH
    của mỗi màn là 16 mức (4 bit / điểm), trình đọc XTC trải lên ở lượt MSB (`putGray16`). Menu vuốt xuống: tên truyện,
    trang đã xong / tổng, Tạm dừng / Tiếp tục, Dừng. Menu bấm giữ: Dừng chuyển khung, Xoá bản đã chuyển khung. Giữ
    tệp CBZ gốc. Lõi (`lib/Comic/ComicConvert`) có host test; cần thử trên máy (tốc độ, nhiệt, thẻ đầy).
    Thêm (chủ máy 2026-12-12): **trình đọc XTC/XTCH có zoom 2x2 như CBZ** (mọi máy): giữ trang 0,5 s hoặc menu
    "Phóng to", lật trang đi qua 4 góc (thứ tự theo chiều đọc trong đầu tệp: phải sang trái thì góc trên phải trước),
    Back về cả trang. Simulator X4 Pro: 14 trang One Piece -> 66 màn trong ~6 s; Plus 16 màu: 62 màn, 38 MB (~620 KB /
    màn), lớp 16 mức ra đúng (`CROSSPOINT_SIM_GRAY16_DIR`).
142. [lớn] **Sách MOBI / AZW3** (tệp không có DRM; không gỡ DRM). **Đã duyệt 2026-12-11, đang làm (trước 119):** máy tự đọc
    từ thẻ, X4 Pro / Plus: lần mở đầu chuyển thành `<tên>.epub` cạnh sách rồi cất tệp gốc vào `/.converted/<đường dẫn>`
    (chủ máy chốt 2026-12-11; trùng tên chỉ chuyển một tệp, AZW3 trước, rồi cất cả hai). Xong bước 1 (bản mẫu Python),
    bước 2 (`lib/Mobi` C++ + host test), bước 3 (gắn vào máy, `CROSSINK_MOBI`) và bước 4 (đo trên X4 Pro / Plus
    2026-12-11: sách thường 2-8 s, Pride 26 MB nhiều ảnh 25 s Plus / 46 s X4 Pro; số liệu ở cbz-mobi-proposal.md).
    Thêm theo chủ máy (2026-12-11, thử trên Plus): thanh tiến độ dưới "Đang chuẩn bị sách..." (mỗi 10% và cách
    nhau >= 4 s: Pride 25 -> 28 s; vẽ mỗi giây thì 36 s), Thư viện một ô cho các tệp Kindle cùng tên. Lệnh đổi tên /
    chuyển tệp qua USB serial giữ tiến độ đọc như đổi tên trên web (để sắp xếp thẻ X4 Pro của chủ máy).
    **Câu hỏi mở cho chủ máy (2026-12-11):** MOBI trên X3? Cách hiện tại không chạy được (giữ cả chữ sách trong RAM,
    tới 12 MB; X3 không có PSRAM, ~90 KB trống). Muốn có thì viết lại bộ chuyển kiểu đọc từng khối qua tệp tạm trên
    thẻ (~1-2 buổi, chuyển trên X3 vài phút một cuốn); hoặc để X3 đọc EPUB đã chuyển sẵn (Calibre, hoặc mở một lần
    trên X4 Pro / Plus). Chưa chọn.
120. [vừa] **Màn chờ kiểu thẻ** thêm vào Book card: thẻ tên / thẻ ID, ghi chú ghim, cuống vé, ghép bìa giá sách, bìa
    sách toàn màn hình; tùy chọn **mã PIN 4 số** khi mở máy.
121. [nhỏ] **Khối lễ hội trên Hôm nay**: 13 dịp theo âm lịch và dương lịch, đếm ngược ngày (đã có lịch âm của Desk
    và lễ của Vạn Quyển để dùng lại).
122. [vừa] **Thói quen và Việc cần làm** (habit tracker, to-do): app Lua trong App Store; gộp phần việc cần làm của 59.
123. [nhỏ] **OPDS "Kho Sách"** (khosach.mnd.vn) làm mục có sẵn cho người Việt - xem trang và điều khoản trước.
124. [vừa] **Tải từ điển và giọng đọc qua Wi-Fi từ máy** (TSM: gói giọng `tsm-voices.zip` 4,3 MB; từ điển Việt-Việt,
    Anh-Việt). Hôm nay giọng đọc và từ điển phải chép vào thẻ.
125. [nhỏ] **Đồng bộ KOReader tự động** khi mở / đóng sách, báo khi cả máy và server cùng đổi - xem phần nào đã có.
126. [nhỏ] **Trang web của máy** thêm tab Giao diện, Màn chờ, Cài đặt đọc (chỉnh từ điện thoại thay vì trên máy).
127. [nhỏ] **Site nạp firmware**: mục khắc phục ngay trên trang (cổng USB không hiện: giữ BOOT / "khôi phục cổng";
    đừng mở Serial Monitor khi đang chạy), ghi chú phát hành và SHA-256 đọc từ một manifest.
128. [vừa] **Ghi âm** (Plus, micro sẵn có) không cần AI: lưu vào thẻ, nghe lại qua loa hoặc tai nghe Bluetooth (97
    là bản có AI chép lời).
129. [nhỏ] **Kiểu trang "mép giấy"**: góc trang gấp, tên chương và % ở chân trang, như một kiểu thanh trạng thái;
    và kiểm tra menu đọc sách có làm xô chữ không (TSM ghi "menu không làm xô chữ").
130. [nhỏ] **Đồng hồ nhiều mặt** cho Desk (TSM có 7 mặt đồng hồ).

Thêm vào 53 (kiểu màn hình chính): TSM có 5 kiểu (Giá sách gỗ, Bàn đọc, Đơn giản, Tạp chí, Cổ điển) và "Tự chọn" 8 bố
cục với 40+ khối.

## O. Giao diện còn sót và công cụ (rà soát toàn repo 2026-12-10)

134. [nhỏ] **Phần còn lại của đợt rà soát giao diện 2026-12**
     ([ui-audit-2026-12.md](docs/development/ui-audit-2026-12.md)): để sau có chủ ý - tiêu đề Chọn chương, Thống kê
     đọc, Có gì mới thấp hơn Settings một chút; màn đánh Pokémon có tiêu đề "Pokémon"; lưới huy hiệu Trainer Card
     rộng hơn lề ~10 px; khoảng cách tiêu đề File Transfer; các app Lua ngoài menu dùng chung và 2048 có thể cần
     `get_metrics().safe_*`. Chưa xem tới: bảng nhanh / đèn (không vuốt được qua serial), cuối danh sách Settings dài
     trên máy cảm ứng, Mạng Wi-Fi và Kiểm tra cập nhật trong simulator (treo ở WifiSelection), trận Pokémon hoang dã /
     bắt / tiến hóa, màn chờ Book card, cài đặt đọc to.
160. [nhỏ] **Phần sót từ khi đổi sang giao diện Inkdex** (chuyển từ CLAUDE.md 2026-12-15):
     `scripts/run_simulator_smoke_test.py` còn `--theme`, `--home-themes`, `--theme-calibration` (vô nghĩa từ khi
     chỉ còn một giao diện, nên bỏ); thanh trượt của trình đọc (giãn dòng, lề) vẫn kiểu chấm của FreeInkUI; thanh
     trạng thái riêng của trình đọc chưa đổi theo Inkdex.

## P. Học từ CrossPoint 2.1.0 (đọc 2026-12-15, chờ chủ dự án chọn)

Release 2.1.0 của crosspoint-reader/crosspoint-reader (2026-12-15, ~160 PR: sửa lỗi sau 2.0.0, nhanh hơn trên S3, hai
máy DIY). Đã đối chiếu với code fork (đọc code, chưa đo). Lấy ý tưởng và port bằng tay: SDK và driver của fork đã khác
nhiều, không merge thẳng được. Link PR: `https://github.com/crosspoint-reader/crosspoint-reader/pull/<số>`.

Liên quan trực tiếp tới việc đang làm:

161. [nhỏ] **Quét Thư viện không mở lại thư mục theo đường dẫn** (#4603, port từ fork của jpirnay). `walk()` trong
     `lib/LibraryIndex/LibraryBuilder.cpp` đóng thư mục cha, `Storage.open(path)` thư mục con, rồi `Storage.open(path)`
     thư mục cha lại + `seekSet`: mỗi lần mở theo đường dẫn FAT đọc thư mục cha từ entry đầu, nên công việc tăng theo
     bình phương số thư mục con (CrossPoint: 1.500 thư mục ~1,1 triệu entry). Cách của họ: giữ handle thư mục cha, đi
     vào thư mục con bằng handle `openNextFile()` đã trả về. Fork cần giữ phần quét tiếp (`WalkFrame.position`) và
     xem số file mở cùng lúc trên X3 (lý do có thể của việc đóng thư mục cha). Hợp với 153 (thẻ 10k sách); đo trên
     thẻ nhiều thư mục con trước và sau.
162. [nhỏ] **% tiến độ sách không cần mở EPUB** (#4634). Họ thấy trên X3: chỉ để hiện % đã đọc mà dựng `Epub` +
     `load()` (siêu dữ liệu, CSS, giải nén cần khối liền) và hết RAM. Sửa: đọc kích thước các chương từ `book.bin`
     đã cache rồi tính với vị trí đã lưu. Kiểm tra Hôm nay / Thư viện / Carousel / thẻ sách khi ngủ của fork lấy %
     theo đường nào.
163. [nhỏ] **Giữ file EPUB mở khi dựng cache sách** (#4619): không mở/đóng ZIP mỗi bước, nhớ vị trí file trong ZIP
     sau lần dò kích thước (`restartMemberSearch()`), mở sách lần đầu nhanh ~13% (Sticky). Fork chưa có.
164. [nhỏ] **Lật trang nhanh không mất phím: hàng chờ tới 4 lượt** (#4428, `QueuedTurns.h` + host test). Fork chỉ có
     `QueuedTurnRenderingState` (một lượt chờ). Gộp các lượt bấm trong lúc màn hình đang làm mới, vẽ một lần ở trang
     cuối, dừng ở mép chương chờ chương sau dựng xong.
165. [nhỏ] **Phím Nguồn: bấm ngắn hay giữ khi đánh thức** (#4765): họ chỉ xét phím 10 ms nên một cú chạm cũng làm máy
     thức; nay phải giữ 400 ms trừ khi bấm ngắn được đặt là Ngủ. Kiểm tra HalGPIO / đánh thức của fork (X3/X4/X4 Pro).
166. [nhỏ] **Lưu từ đã tra từ điển** (#4294, cài đặt "Save Vocabulary Lookups", mặc định tắt): ghi `/Vocabulary.txt`
     dạng JSON Lines (từ, nghĩa, thời điểm, sách, tác giả, chương, trang) để làm flashcard / nhập Anki. Có thể nối với
     Ask AI "Vocabulary" của fork.

Để sau / tham khảo:

167. [nhỏ] **Giải phóng cache font sau khi dựng chương** (#4469): ZIP cần khối liền 32 KB, có lúc chỉ còn 32.756 B
     vì cache font chia nhỏ heap. Họ xả cache font sau khi dựng chương, giữ tốc độ CPU khi chuẩn bị trang sau, xả bản
     chụp màn hình 48 KB của thanh công cụ trước khi dựng chương khác. Đáng xem cho X3.
168. [vừa] **Vẽ trang nhanh hơn trên máy có PSRAM** (#4601): ít lượt vẽ viền xám chữ hơn (giữ dữ liệu màn hình trong
     PSRAM), đọc các glyph gần nhau trên thẻ một lần, gửi dữ liệu theo khối lớn; EEGO A4 nhanh ~100 ms mỗi trang. Cho
     X4 Pro / Plus; đụng GfxRenderer và SdCardFont.
169. [vừa] **Làm mới màn hình theo vùng cho cập nhật nhỏ** (#4799): `GfxRenderer::displayWindow` -> partial window
     trên UC8279 (X4), UC8179 (X3), EEGO; dùng cho thanh tiến độ tải. Fork đã có cửa sổ thay đổi cho Game Boy
     (`setFastRefreshDiffWindow`): có thể dùng chung cho thanh tiến độ, đồng hồ Desk.
170. [vừa] **Ít bóng mờ hơn trên mọi panel, chế độ tối giữ đen ít khung hơn** (#4362, SDK). Đọc diff, xem phần nào
     áp được cho driver X3/X4/X4 Pro của fork (Plus dùng epdiy riêng).
171. [nhỏ] **Các tuỳ chọn nhỏ**: ô nhập số cho "Go to %" thay thanh trượt (#4717); tab Gần đây chỉ hiện sách đã mở
     (#4509); ẩn đuôi file trong Duyệt tệp (#4450); About hiện dung lượng thẻ SD (#4331); không ngắt từ trong tiêu đề
     (#4442); bỏ gạch nối mềm trong tiêu đề mục lục (#4659); sửa UTF-8 hỏng khi đổi TXT sang XHTML (#4643).
172. [vừa] **Đồng bộ dấu trang, phiên đọc và "Sync On Sleep"** (#4531, #4768): Sync Progress đồng bộ cả dấu trang
     và gửi phiên đọc lên server CrossPoint / Other; tuỳ chọn đồng bộ sách đang đọc khi cho máy ngủ (cần Wi-Fi đã lưu,
     pin >= 20%, mặc định tắt). Chỉ đáng làm nếu chủ dùng server đồng bộ.
173. [vừa] **Chọn font giao diện từ thẻ SD** (#4563, #4681): Settings > Display > UI Font, mọi họ `.cpfont` có 8/10/12
     pt (TTF trên máy hỗ trợ). Fork dùng Noto cố định; cân nhắc cùng chuyện theme Inkdex.
174. [lớn] **Chữ Ấn Độ (Indic) không cần HarfBuzz** (#3787) và font Nhật / Trung trong Manage Fonts (#4405, #4662,
     #4674): chỉ khi có người dùng cần. Phông SD riêng của fork là thebitsworld/xteink-pokemon-fonts.

Đã có trong fork, không cần làm: `-DHAVE_MAX_FRAGMENT` (#4296), bảng font dựng sẵn dùng chung
(`share_builtin_tables.py`, #4609), bỏ qua thư mục đặc biệt khi quét (#4373: `isLibraryResourceDirectory`, quét
`/books` nếu có), xoá DNS cache trong ngữ cảnh TCP/IP (#4562: `TrustedTime` đã gọi `dns_clear_cache` qua
`esp_netif_tcpip_exec`), lệnh serial bấm phím / chạm (#4678: `CROSSINK_SERIAL_INPUT`).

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
- 27. Tiến độ trong Thư viện: sách đang chọn trên lưới bìa hiện %, sách đã đọc xong có dấu hoàn thành, có tùy chọn
  ẩn sách đã xong (chủ dự án 2026-12-06: đủ dùng).
- 37. Ngắt câu khi đọc to: bộ đọc vtts tự tách câu và chuẩn hóa tiếng Việt (giờ, số, dấu câu) trước khi đọc
  (`third_party/vtts/include/vtts_text.h`; chủ dự án 2026-12-06).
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
| anhnm.github.io/tsm-reader | TSM Reader VI 1.3.9, KiikoRead fork for the Plus, no source repo seen | LicenseRef-Kiikoread-Personal-Study-1.0: ideas only | 2026-12-10 |
| Upstream PRs | CrossPoint #4277 (UI scaling + Plus), FreeInk SDK #166 (Plus board) | MIT | open 2026-12-03 |

Repo tên "Metalio E-INK4" khác (Doceink, weibaohui, MoJi, spinachx64) là cho máy E-INK4 3,97", không phải Plus.
Vị trí mã từng ý ở firmware gốc: [inkdesk-backlog.md](docs/development/inkdesk-backlog.md) và
[metalio-e-ink4-plus.md](docs/development/metalio-e-ink4-plus.md). mogo, dpReader, metalio-home chỉ lấy ý tưởng.

## Đã bỏ (quyết định của chủ dự án)

- 2026-12-16: **Hỏi AI trên X4 Pro bị gỡ** (184; X4 Pro không có xiaozhi nên luôn cần key hãng). Plus giữ Hỏi AI
  (chủ bật lại 2026-12-17) và trợ lý giọng nói.

- 2026-12-16: **Game Boy (X4 Pro) và truyện tranh CBZ (mọi máy) bị gỡ khỏi firmware** để lấy flash cho TTF (180):
  bỏ cờ `CROSSINK_GAMEBOY` / `CROSSINK_COMIC` (mã vẫn còn trong repo). Kéo theo: 19 Game Boy trên Plus, 159 phần CBZ
  còn lại. Đọc XTC / XTCH vẫn có.
- 2026-12-16: làm bìa trên Plus / X4 Pro nhanh hơn (đề xuất: chờ yên sau phím 2 s -> 0,7 s trong `cover_worker`,
  bìa đầu tiên hiện ngay, vẽ lại mỗi 1 s thay vì 2 s): chủ "thôi, không làm nữa".
- 2026-12-16: 175 thử đồng bộ ngày giờ v2.11.1 trên X3 / X4 Pro và 176 ghi lý do lỗi lên màn hình: chủ báo máy thật đã
  đồng bộ bình thường. Nhánh local `ntp-diagnostics-042821a` (042821a58) giữ phần lý do lỗi nếu cần lại.
- 2026-12-11: đọc PDF trên máy (đề xuất: PDF quét chép ảnh JPEG thành `.cbz` như MOBI; PDF chữ ghép lại thành EPUB).
  Chủ máy: bỏ qua. PDF chữ nếu cần thì chuyển trên máy tính (xem 146).
- 2026-12-06: 11 thử các game Lua còn lại trên Plus; 58 chơi Lua hai máy qua ESP-NOW (bỏ việc về game Lua).
- 2026-12-06: 48 tay bấm HBTR002-X / HBTR003-X (cử chỉ vuốt) và JX-11 (không có mã); Free 2 / Free2-R / Free3-R /
  Smart 1-E đã có.
- 2026-12-06: 62 Logic Puzzles thêm (KenKen, Nurikabe, Masyu, Star Battle); 63 Peg Solitaire; 64 cược gấp đôi
  Backgammon, Hold'em, Cribbage, Gin Rummy, cờ vây nhanh; 68 theme (biến thể Inkdex, theme trên thẻ, bố cục riêng).
- 2026-12-06: 23 cử chỉ thêm (nhảy 10 trang, đánh dấu bằng vuốt mép); 45 vẽ đồng hồ / pin lên ảnh chờ tự chọn;
  47 bấm nguồn 2 lần để khóa; 38 EPUB 3 có giọng đọc sẵn (ít gặp); 43 Plus làm loa Bluetooth (không đáng).
- 2026-12-06: nhắc việc và báo thức trên X3/X4, X4 Pro, X4 Classic (chỉ giữ trên Plus).
- 2026-12-05: 4G và camera trên Plus (nghiên cứu giữ trong metalio-e-ink4-plus.md); chế độ làm mới Rõ / Cân bằng /
  Nhanh; mã hóa TXT tiếng Việt cũ (TCVN3, VNI, Windows-1258); vẽ Lua nhanh hơn; tắt Plugins trên X3.
- 2026-12-05: nghe sách nói không tính giờ đọc cho Pokémon (có thể gian lận).
- 2026-12-05: 39 đọc chương bằng giọng của nhà cung cấp AI.
- 2026-12-05: 65 Sokoban và trò chơi chữ; 67 dịch chữ trong app Lua (giữ tiếng Anh); 70 xóa ba nhánh chưa gộp
  (feat/pokemon-lazy-ram bec14e9a3, feat/reader-speed-1 59bf66ab8, fix/x3-ota 8a7f6e9ee - khôi phục được bằng SHA).

## Đã xong

- **2026-12-15 (v2.11.1)**: máy không đồng bộ được ngày giờ (chủ báo sau khi lên v2.11.0, mọi máy).
  Không do v2.11.0: firmware chỉ hỏi `pool.ntp.org`, và các IP nó trả về ở Việt Nam phần lớn không trả lời (log Plus:
  `NTP sync failed: sync=ESP_ERR_TIMEOUT DNS=ESP_OK` sau 5 s, Wi-Fi đã lên; từ PC 4/5 lần timeout, còn
  time.google.com / time.cloudflare.com / time.windows.com / vn.pool.ntp.org trả lời ngay). Sửa: `TrustedTime`
  hỏi cùng lúc time.google.com, time.cloudflare.com, pool.ntp.org (cả SNTP nền lẫn `syncNow`), `HalClock` chờ 10 s.
  Thử trên Plus của chủ (COM9, test build aea608de5, cùng Wi-Fi): "RTC set to 2026-12-15 15:45:51 UTC" sau ~4,8 s.
  Chưa thử trên X3 / X4 / X4 Pro.

- **2026-12-15 (v2.11.0)**: Carousel ở Hôm nay vẽ bìa hai bên nghiêng như Carousel của CrossInk (155):
  mỗi bên hai cuốn (gần rộng 26% bìa giữa, cao 90% / 82% ở cạnh ngoài / trong; xa 21%, 84% / 74%), cuốn sau nằm dưới
  cuốn trước. `cover_cache::drawTilted` co bìa lưu theo từng cột bằng trung bình vùng + Bayer 4x4 (hàm
  `drawPerspectiveBitmap` của CrossInk biến mọi điểm xám thành đen). Bìa chưa có: hình thang xám. Bìa hai cuốn xa
  được làm sau hai cuốn gần. Cùng ngày: bỏ "Kiểu giao diện" (Gọn / Thoáng / Vuông) vừa làm, vì chủ muốn theme cho
  Carousel chứ không phải kiểu menu (revert 8fce877f6).

- **2026-12-14 (v2.10.0)**: phím máy không cảm ứng theo ý chủ (151): `deviceUsesHorizontalSideButtonsForMenus()`
  đúng lại trên X3/X4/X4 Classic (như CrossInk gốc; từ 2026-12-01 nó sai ở mọi máy), các tab Inkdex đọc phím qua
  `inkKeys()` (InkTheme): phím trước di chuyển / giữ lật trang, phím cạnh lật trang / giữ đổi tab, gợi ý phím ▲ ▼
  (f8a68f614). Máy cảm ứng giữ như cũ.

- **2026-12-14 (v2.10.0)**: bìa sách (chủ chọn A+B trong 3 cách đề xuất): **B** một kích thước lưu
  trên thẻ cho Thư viện / Hôm nay / Carousel (`src/util/CoverCache`, rộng = 55% cạnh ngắn màn hình, 2:3: X3 290x435,
  X4 264x396), vẽ nhỏ hơn bằng trung bình vùng + Bayer 4x4 (thu nhỏ của GfxRenderer chỉ giữ điểm đen nên bìa tối
  đi); bìa cỡ cũ đúng ô vẫn được dùng. **A** EPUB/XTC tạo bìa lúc mở sách (sau màn "Đang mở", trước khi dàn trang).
  Log `/.crosspoint/cover-ram-log.txt` mỗi lần vào Hôm nay / Thư viện / mở sách và mỗi lần tạo hoặc bỏ qua bìa
  (150). Thử trên simulator X3 và X4 Pro. **(máy)** Chưa thử trên máy thật.
  Cùng ngày, sau log X3 đầu tiên: Cài đặt > Hiển thị có "Kiểu màn Hôm nay" và "Kiểu Thư viện" (trước đó không trang
  nào hiện, 4c406fdf6); bìa giải mã theo nội dung thay vì đuôi tên, bìa hỏng ghi `.nocover` cho mọi màn (421c386f3).

- **2026-12-13 (v2.10.0)**: chủ duyệt bản vẽ (https://claude.ai/artifact/LA2Qdb7LcspvBbGc6zVgwF) và
  chọn: Thư viện **dạng danh sách** (tên sách cắt bằng "...", bên phải %/Mới/Đã xong), mặc định danh sách trên máy
  nút, lưới trên máy cảm ứng (`libraryView` 0 tự động / 1 lưới / 2 danh sách; Thêm > Kiểu Thư viện, nút lưới/danh
  sách cạnh nút Thư mục trên máy chạm, Cài đặt > Hiển thị). **Carousel** trên tab Hôm nay (53; `homeStyle` 1,
  Cài đặt > Hiển thị > Kiểu màn Hôm nay): tối đa 8 sách gần đây, bìa giữa lớn, hai bên nhỏ (luôn trong màn hình),
  chấm, tên/tác giả/tiến độ/phút hôm nay. Máy nào cũng cố vẽ bìa (một bìa mỗi lượt, khi khối RAM trống >= 64 KB),
  không được thì hiện tên sách (chủ chọn). Máy nút đổi sách bằng phím bên Lên/Xuống (Trái/Phải vẫn đổi tab như mọi
  tab), máy chạm vuốt ngang hoặc chạm bìa bên. Sửa kèm: trang Thư viện không tải/lọc/vẽ khi con trỏ ở hàng chip.
  Thử trên simulator X3 và X4 Pro. **(máy)** Chưa thử trên máy thật.

- **2026-12-13 (v2.9.1)**: Thư viện trên X3/X4/X4C không còn quét lại cả thẻ mỗi lần vào,
  phím Về không thoát Thư viện. Quét chạy ngầm (`src/library/LibraryScan`, mọi máy; C3 dừng khi mở sách và làm lại
  lần sau, S3 tạm dừng rồi chạy tiếp); xóa sách chỉ bỏ dòng đó khỏi chỉ mục (`stageLibraryIndexWithout`); khởi động
  lại không quét (Thêm > Quét lại sách khi khởi động, mặc định tắt; chép sách bằng máy tính cần Thêm > Quét lại
  sách); lần quét đầu theo tên tệp trước, đọc tên sách/tác giả EPUB ở lượt ngầm thứ hai. Thử trên simulator X3
  (12k TXT, 3000 EPUB). **(máy)** Chưa thử trên máy thật: bản X3 đã chép vào thẻ của chủ
  (`xteink-pokemon-x3-library-23358c0.bin`), Plus chưa nạp. Phát hành v2.9.1 (chủ bảo 2026-12-13) trước khi chủ thử trên máy. Chủ nạp v2.9.1 lên X3 (2026-12-13): vào Thư viện dùng được ngay, không phải đợi quét nữa.

- **2026-12-11 (v2.8.2)**: ảnh xám nhanh hơn trên X4 Pro và Plus. Đo trên máy (bản thử có đồng hồ,
  màn chính Vạn Quyển): mỗi lần hiện ảnh xám đọc thẻ + dither lại cả ảnh 4 lượt (Plus ~600 ms/lượt, trong đó đọc thẻ
  ~315 ms) và vẽ lại cả trang lần thứ 4 chỉ để giữ trang trắng đen. Sửa: hàng đã giải mã giữ trong PSRAM cho các lượt
  sau (`GfxRenderer::beginBitmapRowCache`), trang trắng đen giữ bằng `storeBwBuffer`. Plus 5,3 -> 3,2 s (vẫn 16 mức,
  chủ dự án chọn), X4 Pro 4,2 -> 3,3 s; ~1,3 s còn lại là làm tươi xám của tấm e-ink. Plus 4 mức xám đo được 4,5 s
  trước sửa (nhanh hơn 0,76 s) - không chọn. Sau đó: chữ giao diện X4 Pro giải nén 200 nhóm glyph mỗi khung
  (959 ms, bộ đệm một nhóm) -> giữ 24 nhóm khi có PSRAM (8 lần, 45 ms); lượt MSB 16 mức Plus 708 -> 583 ms.
  Kết quả: X4 Pro 2,37 s, Plus 3,0 s. Còn lại ở Plus: lượt đầu đọc + giải mã ảnh ~0,9 s (đọc thẻ từng hàng ~315 ms).
  Dùng PSRAM (chủ dự án duyệt 2026-12-11): giữ ảnh đã giải mã suốt phiên (6 ảnh / 3 MB): quay lại Động phủ Plus
  3,04 -> 2,39 s, X4 Pro 2,40 -> 2,18 s. Dựng sẵn trang sau KHÔNG làm: đo lật trang X4 Pro ~0,98 s (phông 15 ms, vẽ
  ~42 ms, hiển thị ~895 ms), Plus ~1,14 s (vẽ ~58 ms, hiển thị ~1050 ms) - dựng sẵn chỉ bớt ~5%. PSRAM còn trống:
  X4 Pro ~7,6 / 8 MB, Plus ~13,5 MB.
- **2026-12-10 (v2.8.1)**: Vạn Quyển nhanh hơn (nhớ kết quả dò ảnh, giữ tệp ảnh mở; X3
  quét thư mục 13 lần mỗi khung hình trước đây). Thanh vuốt xuống kiểu điện thoại cho X4 Pro và Plus (chủ dự án duyệt
  2026-12-10: ô lớn bốn ô một hàng, thêm Tự xoay, Xoay màn, Đèn nền; thanh bar dày; Cài đặt > Điều khiển > Ô trên
  thanh vuốt để ẩn/hiện từng ô; X3 giữ Thao tác nhanh). Phím chạm trước của Plus và nút nguồn có thêm xoay 90°.
  Chỉ thử trên simulator, chưa thử trên máy.
- **2026-12-10 (v2.8.0)**: 140 lôi kiếp theo từng cảnh giới (`BOSS_PERCENT`), sát thương trận thiên
  kiếp 75-125%: người đọc 60 phút/ngày thắng 44-63% lần đầu ở mọi cảnh giới (30 phút/ngày: 46-61% tới Hợp Thể, rồi
  81-99%). 141 tâm ma đánh bằng chiêu mạnh nhất của người tu luyện, 125% ở đạo tâm 0 tới 110% ở 100 (có linh thú:
  27-48% / 58-70% / 83-95%). Số đo: [vanquyen-plan.md](docs/development/vanquyen-plan.md) "Boss simulation".
- **2026-12-10 (v2.8.0)**: 132 xem lại màn Vạn Quyển ở màn ngang (X3, X4 Pro, Plus), ngày lễ, dòng Chiêu
  khóa, chuyển thế, thiên kiếp; sửa chữ bị cắt ở màn ngang và trang Tu luyện chật
  ([vanquyen-ui-review.md](docs/development/vanquyen-ui-review.md) phần H); sau đó nhãn phím chuyển thế thành "Tái sinh" (X3 cắt "Chuyển t..."),
  màn đột phá thành công đã xem và tiêu đề trận thắng sửa (ghi cảnh giới kế tiếp nữa). 133 yêu vương 256 px trong trận trên Plus (cần gói ảnh mới). 135 simulator chụp đúng cỡ màn và chụp đủ màn
  ngang (fork thebitsworld/crossink-simulator ea3eac2, 97d9114; pin trong platformio.ini). 136
  `scripts/vanquyen_smoke.py`: các trang, một trận, bản đồ trên X3, X4 Pro, Plus.

- **2026-12-10 (v2.8.0, chưa thử trên máy thật)**: Vạn Quyển tông môn (3 giai đoạn), Tàng Kinh Các, linh
  căn cho công pháp, tiết khí và lễ, linh điền, trận pháp (save v15), Trấn Yêu Tháp (save v16, +1,1% mỗi tầng), đệ tử
  (save v17); 13 mục ảnh bổ sung đã vẽ và có trong game; 131 làm đẹp màn hình trên X3, X4 Pro, Plus (19 mục,
  [vanquyen-ui-review.md](docs/development/vanquyen-ui-review.md)). Rà soát toàn repo: xóa 8 nhánh cục bộ đã gộp; theo lời chủ: 137 xóa
  `feat/vanquyen`, `feat/vanquyen-ui-polish` trên GitHub (đã gộp), 138 xóa `test/plus-sleep-probe` 35ce5de1b và
  `test/plus-standby-probe` ea689a057 (khôi phục được bằng SHA), 139 xóa `crash_report.txt` và `serial_drive.log`.

- **2026-12-06: phát hành v2.5.2**: KOSync - bấm "Tải lên tiến độ cục bộ" lùi được vị trí trên CrossPoint Sync (máy chủ
  bỏ qua vị trí lùi khi tải lên thường mà vẫn trả 200; nay dùng PUT /api/v1/progress). ID sách hai máy trùng nhau:
  không phải lỗi MD5.
- **2026-12-06: phát hành v2.5.1** (bản sửa nhanh): pin Plus khi ngủ (tắt nguồn radio, Desk ngủ sâu), ID sách ở màn KOSync, Plus mang đúng số phiên bản (cập nhật qua Wi-Fi được), tên
  Inkdex trên màn hình, điểm phát Inkdex / inkdex.local, rà và sửa bố cục các màn sâu, "Có gì mới" 2.5, nút chạm
  to hơn trên Plus, câu đổi nút 2 dòng, log pin Desk trên Plus.
- **2026-12-06: phát hành v2.5.0** (mọi thứ trong CHANGELOG [2.5.0]; tài liệu, README và trang web cập nhật theo
  Settings mới).
- **2026-12-06 (đã push, chưa thử trên máy - xem C 108)**: 105 xiaozhi trả lời Hỏi AI bằng chữ; 106 chọn giọng
  đọc câu trả lời (trên máy / dịch vụ AI), lưu câu trả lời, báo hết hạn mức + hỏi AI khác, dịch vụ kiểu OpenAI
  (Groq, OpenRouter, Cerebras).
- **2026-12-06 (đã push, chưa thử trên máy - xem C 83)**: 48 tay bấm Free 2 / Free2-R / Free3-R / Smart 1-E theo tên;
  54 Desk ngang theo Tự xoay + dải sách đang đọc; 69 thanh trạng thái trình đọc kiểu Inkdex; 71 Kiểm tra cập nhật và
  menu Game Boy kiểu Inkdex.
- **2026-12-06 (đã push, chưa thử trên máy - xem C 81)**: 44 trình phát sách nói đổi đầu ra + chương ID3;
  46 từ của ngày trên màn chờ; 48 (một phần) hồ sơ tay bấm theo tên + nút hành động; 51 đèn dịu ở mức thấp;
  52 mã QR báo lỗi trên GitHub (không gửi log); 57 tải firmware qua trang web. Flash: X3 93,2%, X4 Pro 91,1%,
  Plus 91,1%; 2945 host test qua.
  82: bảng chuỗi giao diện nâng từ 2048 lên 4096 khóa (giới hạn của CrossInk gốc; 512 byte ngăn xếp, vùng cài
  ngôn ngữ 5,25 KB); lấy lại chú thích dưới mã QR báo lỗi và dòng hướng dẫn học nút.
- **2026-12-06 (đã push, chưa thử trên máy - xem C 72-80)**: Desk chạy pin trên Plus (nút nguồn không còn
  ngủ); phần cứng Plus 14-17 (Ngủ sâu, Tiết kiệm điện CPU, bảng tra điểm ảnh, hạ xung màn khi lỗi quét); đọc sách 24,
  26, 34, 35 (tìm trong sách, chú thích dạng tấm, tra từ khi chưa có từ điển, sửa EPUB hỏng ZIP); ghi chú và thống kê
  29, 30, 33 (`/notes/*.md`, nhập Kindle, 30 ngày); hiển thị 21, 25, 31 (chữ đậm nét, nền trang, JPEG progressive,
  đọc trước trang); trợ lý và thời gian 40-42; 77 thanh trạng thái Plus, 78 điều khiển sách nói trong menu kéo xuống,
  79 nút AI mở trợ lý. Kiểm tra: X3, X4 Pro, Plus build được, 2930 host test qua.
- **2026-12-05 tối (đã push)**: sửa tai nghe Bluetooth trên Plus (lỗi mở 1 của v2.4.0): theo đúng cách của EchoPoint,
  chủ dự án đã nghe sách nói qua tai nghe.
- **2026-12-05 (đã phát hành)**: sách nói MP3 trên Plus; trang pin chỉ đọc (thử trên máy: 100%, 1835 mAh, chai
  100%, hiện sạc / xả, tia sét ở thanh trạng thái); hiệu ứng lật trang (thử trên máy: ổn); tai nghe USB-C; công cụ trợ
  lý; Hỏi AI làm lại; nhãn tab "Sách", ngày kiểu Việt, danh sách không bị ép nhãn; site tiếng Việt là site chính + /en/,
  ảnh hai ngôn ngữ; web flasher sửa cho ROM S31; phát hành v2.3.1, v2.4.0 (tai nghe Bluetooth); xóa nhánh đã gộp;
  user-guide mục Thư viện.
- **2026-12-04**: Plus GL16V / GC16 (chữ đều, hết bóng); phím chạm phía trước; rung; tắt máy sau thời gian chờ; xoay
  tự động, nghiêng lật trang, chụm phóng chữ, Telex, ảnh EPUB, USB Drive cho điện thoại, trang bìa ảo; hiệu chỉnh VCOM;
  sửa RTC; Thư viện chỉ quét `/book(s)`; cắt font + font trên thẻ từ repo riêng; trang PC của Desk "+N ổ".
- Trước đó: xem CHANGELOG.md.
