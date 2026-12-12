# Đề xuất: đọc truyện tranh CBZ và sách MOBI / AZW3

Trạng thái: **đã duyệt** (chủ dự án, 2026-12-11), xem "Quyết định" ở cuối. PLAN mục 119 (CBZ) và 142 (MOBI / AZW3).

Hiện firmware đọc trực tiếp EPUB, TXT và XTC. Sách MOBI / AZW3 phải chuyển sang EPUB bằng Calibre trên máy tính;
truyện CBZ chưa có cách nào tốt (Calibre chuyển CBZ sang EPUB được, nhưng mỗi trang thành một ảnh trong sách: không
phóng khung, X3 chậm).

Những gì firmware đã có và dùng lại được:

- Giải nén ZIP: `lib/ZipFile` (đọc thư mục trung tâm, giải nén từng tệp theo luồng), miniz, uzlib.
- Giải mã ảnh ra bộ đệm màn hình: `lib/Epub/Epub/converters` (JPEG, PNG, GIF; JPEG progressive đủ độ phân giải trong
  PSRAM trên X4 Pro và Plus - `CROSSINK_PROGRESSIVE_JPEG`), ảnh xám 4 mức, 16 mức trên Plus, bộ đệm ảnh đã giải mã
  trong PSRAM (v2.8.2).
- Trình đọc XTC (`XtcReaderActivity`, `lib/Xtc`): đọc theo trang ảnh dựng sẵn, có tiến độ, thanh trạng thái, tính
  giờ đọc - khung tốt cho trình đọc truyện tranh.
- Thư viện, tiến độ, thống kê, tính giờ đọc cho Pokémon / Vạn Quyển, ảnh bìa: dùng chung cho mọi loại sách.

Bộ nhớ flash còn trống (v2.8.2): X3 96,8% (~205 KB trống), X4 Pro 95,0% (~330 KB), Plus 94,3% (~470 KB).

---

## 1. Truyện tranh CBZ (PLAN 119)

CBZ là một tệp ZIP chứa ảnh (JPEG, PNG, đôi khi WebP), mỗi ảnh một trang, xếp theo tên.

### Người dùng thấy gì

- Chép `.cbz` vào thẻ (cùng chỗ với sách). Thư viện liệt kê truyện như sách, ảnh bìa là trang đầu.
- Mở truyện: mỗi trang vừa màn hình, ảnh xám (4 mức; 16 mức trên Plus). Chạm phải / trái hoặc phím để lật trang,
  tiến độ được nhớ như sách.
- **Phóng:** chạm đúp để phóng x2 vào phần trên của trang, chạm đúp tiếp đi qua các phần (trên trái, trên phải,
  dưới trái, dưới phải theo thứ tự đọc), vuốt để dịch; chạm đúp ở phần cuối trở về cả trang. Máy dùng nút: phím Chọn
  thay chạm đúp.
- **Chế độ manga:** đọc phải sang trái (đảo chiều lật trang và thứ tự các phần khi phóng), bật cho từng truyện.
- **Tương phản:** Bình thường / Đậm / Đậm hơn (tranh nét mảnh trên e-ink hay nhạt).
- **Trang đôi:** trang ngang (rộng hơn cao) tự xoay màn ngang, hoặc chia đôi thành hai trang dọc (tùy chọn).
- Thời gian đọc truyện được tính như đọc sách (thống kê, chuỗi ngày, Pokémon, Vạn Quyển).

### Cách làm

- `ComicReaderActivity` mới, theo khung của `XtcReaderActivity`: trang = ảnh thứ n trong ZIP, đã sắp theo tên kiểu tự
  nhiên (`p2` trước `p10`). Bỏ qua tệp không phải ảnh và thư mục `__MACOSX`.
- Giải mã: lấy ảnh từ ZIP vào PSRAM (một trang manga JPEG thường 200 KB - 1 MB), giải mã bằng các bộ JPEG / PNG đang
  dùng cho EPUB, thu nhỏ vừa màn hình, rồi vẽ ảnh xám như ảnh bìa.
- **Lật trang nhanh:** khi đang xem trang n, giải mã sẵn trang n+1 (và giữ trang n-1) trong PSRAM - đây là chỗ PSRAM
  đang dư phát huy tác dụng: lật trang chỉ còn thời gian làm tươi màn hình. Với truyện tranh phần giải mã lớn (ước
  0,5-2 s một trang JPEG cỡ 1500x2000 trên S3), khác hẳn sách chữ.
- Phóng: giải mã lại vùng cần phóng ở độ phân giải cao hơn (JPEG giải mã theo vùng nếu bộ giải mã cho phép, nếu không
  thì giữ ảnh đầy đủ trong PSRAM rồi cắt).
- Thư viện: thêm `.cbz` vào danh sách đuôi tệp; ảnh bìa từ trang đầu (dùng đường ảnh bìa hiện có).
- Flash: ước 15-30 KB (bộ giải mã đã có sẵn).

### Máy nào

- **Plus và X4 Pro trước** (PSRAM cho ảnh lớn và giải mã sẵn trang sau).
- **X3:** khả thi nhưng chậm và giới hạn (không có PSRAM: không giải mã sẵn được, ảnh quá lớn có thể không mở được).
  Đề xuất: X3 đọc được truyện nhưng không giải mã sẵn và không phóng; hoặc để X3 sau.

### Không làm (đề xuất)

- **CBR** (RAR): giải nén RAR không có thư viện nhỏ với giấy phép phù hợp. Người dùng đổi CBR sang CBZ trên máy tính.
- **Tự dò khung tranh** (phóng theo từng ô tranh như Kindle): phức tạp, tốn CPU; lưới 2x2 theo thứ tự đọc là đủ dùng.
- WebP: chưa có bộ giải mã trong firmware; thêm libwebp tốn ~60-100 KB flash. Để sau nếu gặp nhiều.

### Thử

Truyện tranh phạm vi công cộng (Digital Comic Museum, Comic Book Plus) ở dạng CBZ, thử trên simulator rồi trên máy:
mở, lật, phóng, manga, trang đôi, X3 với tệp lớn.

### Câu hỏi cho chủ dự án

1. Làm cho X3 luôn (bản giới hạn) hay chỉ Plus và X4 Pro trước?
2. Kiểu phóng: lưới 2x2 theo thứ tự đọc như trên được chưa, hay muốn phóng tự do (kéo, véo hai ngón trên Plus)?
3. Trang đôi: tự xoay ngang hay chia đôi làm mặc định?

---

## 2. Sách MOBI / AZW3 (PLAN 142)

MOBI (Mobipocket, KF7) và AZW3 (KF8) là định dạng sách của Amazon: một tệp PDB gồm nhiều bản ghi, chữ nén PalmDOC
(LZ77 riêng), ảnh và phông là bản ghi riêng. MOBI cũ là HTML kiểu Mobipocket với liên kết theo vị trí byte; AZW3 là
XHTML + CSS bị cắt thành "khung" và "mảnh", ráp lại nhờ các bảng chỉ mục (FDST, SKEL, FRAG, INDX). Nhiều tệp là
"MOBI kết hợp" chứa cả hai phần.

**Sách mua từ cửa hàng Kindle có DRM: không đọc được và sẽ không làm việc gỡ DRM.** Chỉ áp dụng cho tệp không khóa
(sách tự tạo, sách miễn phí, sách tải từ nơi cho phép).

### Phương án

**A. Chuyển ngay trên trang web, không đổi firmware (đề xuất làm trước).**
Một trang `convert.html` trên site của dự án (và một nút trong trang Chuyển tệp của máy dẫn tới đó): người dùng chọn
tệp MOBI / AZW3, trình duyệt chuyển sang EPUB ngay trên máy tính / điện thoại (không gửi tệp đi đâu), rồi tải về
hoặc gửi thẳng lên máy đọc qua trang Chuyển tệp. Bộ đọc MOBI / KF8 bằng JavaScript có sẵn với giấy phép MIT
(`foliate-js`, phần `mobi.js`) - cần kiểm tra giấy phép và thử với nhiều tệp trước khi dùng.
- Lợi: không tốn flash, dùng được cho mọi máy (cả X3), toàn bộ tính năng EPUB (mục lục, dàn trang, đồng bộ).
- Hạn chế: phải qua trình duyệt; không mở được tệp chép thẳng vào thẻ.

**B. Máy tự chuyển MOBI / AZW3 sang EPUB lúc mở lần đầu.**
Đọc PDB, giải nén PalmDOC, ráp lại XHTML (AZW3) hoặc chuyển HTML Mobipocket (MOBI), ghi ra một EPUB trong bộ đệm trên
thẻ, rồi mở bằng trình đọc EPUB hiện có. Lần đầu mở mất vài giây đến vài chục giây tùy cuốn; các lần sau như EPUB.
- Lợi: chép tệp vào thẻ là đọc được.
- Hạn chế: nhiều việc (ước 2-4 buổi làm, nhiều trường hợp lạ của định dạng), ~40-80 KB flash - **X3 khó đủ chỗ**
  (còn ~205 KB, các tính năng sau cũng cần chỗ); cần bộ sưu tập tệp mẫu để thử.

**C. Trình đọc MOBI riêng đọc trực tiếp không chuyển.** Không đề xuất: phải làm lại toàn bộ phần dàn trang và mục
lục mà EPUB đã có, nhiều việc hơn B mà không lợi hơn.

### Đề xuất

Làm **A** trước (nhanh, không rủi ro cho firmware, mọi máy). Nếu sau đó vẫn cần chép thẳng vào thẻ, làm **B** cho
X4 Pro và Plus (không cho X3 vì flash).

### Câu hỏi cho chủ dự án

1. Đồng ý A trước? Có muốn B luôn cho X4 Pro / Plus không?
2. Với A: trang chuyển đặt trên site công khai (GitHub Pages) và một nút từ trang Chuyển tệp của máy - được chưa?

---

## Quyết định (chủ dự án, 2026-12-11)

- **CBZ:** chỉ máy có PSRAM (X4 Pro, Metalio Plus); X3 không làm lúc này. Phóng theo lưới 2x2 (ô chồng nhau ~10%,
  thứ tự đọc; manga đảo chiều). Trang đôi (rộng hơn cao) tự xoay ngang.
- **MOBI / AZW3:** máy tự đọc thẳng từ thẻ (phương án B: chuyển sang EPUB trong bộ đệm lúc mở lần đầu, rồi đọc bằng
  trình đọc EPUB). Theo cùng giới hạn: máy có PSRAM (X3 thiếu flash). Phương án A (trang chuyển trên web) không làm.
- Thứ tự: **MOBI / AZW3 trước, CBZ sau** (chủ dự án đổi, 2026-12-11).
- MOBI / AZW3 làm theo **B** (chuyển ngầm sang EPUB trong bộ đệm, chủ dự án 2026-12-11). Biến thể **B'** ("EPUB ảo":
  trình đọc EPUB lấy nội dung thẳng từ tệp MOBI, không ghi EPUB) để sau, nếu lần mở đầu chậm hoặc tốn thẻ; phần đọc
  định dạng MOBI (PDB, PalmDOC, ráp KF8) viết cho B dùng lại được cho B'.

## Tiến độ MOBI / AZW3

- 2026-12-11, bước 1 (bản mẫu Python, `scripts/dev/mobi2epub.py`): đọc PDB, đầu PalmDOC / MOBI / EXTH, bỏ dữ liệu thừa
  cuối khối, giải nén PalmDOC và HUFF/CDIC (HUFF chưa có tệp mẫu để thử), bảng INDX (TAGX, CNCX); KF7: neo `filepos`,
  tách chương theo `mbp:pagebreak`, làm sạch HTML thành XHTML; KF8: ráp khung SKEL + mảnh FRAG, luồng FDST (CSS), liên
  kết `kindle:pos` / `kindle:embed` / `kindle:flow`, `aid` dùng làm neo thì thêm `id`; mục lục từ bảng NCX; ghi EPUB2
  không nén. Thử với hai sách Gutenberg (không đưa vào git): Alice (KF7, 241 KB) 19 chương, 16 mục lục; Pride and
  Prejudice (KF8, 26 MB) 77 phần, 165 ảnh, 63 mục lục; mọi tệp XML hợp lệ, 0 liên kết gãy; cả hai mở được trên
  simulator X4 Pro (Thư viện có ảnh bìa, chữ và CSS đúng).
- 2026-12-11, bước 2 (`lib/Mobi`, C++): cùng cách làm với bản mẫu, đọc tệp qua `mobi::Source` và ghi EPUB qua
  `mobi::Sink` (ZIP không nén, CRC32 riêng, ảnh chép từng khối). Chữ giải nén nằm trong RAM (PSRAM trên máy), giới
  hạn 12 MB. Khác bản mẫu: sách cp1252 đặt neo trên byte gốc rồi mới đổi sang UTF-8 (bản mẫu lệch vị trí khi có chữ
  ngoài ASCII), thực thể HTML (`&nbsp;`, `&mdash;`...) thành ký tự vì expat không nhận thực thể lạ, chữ trong
  `<style>` / `<script>` / `<title>` không lọt vào trang, KF7 làm sạch hai lượt thay vì giữ mọi trang trong RAM, KF8
  tìm mọi đích liên kết trước rồi ghi từng phần. Sách có DRM trả `Result::Drm`, không ghi gì. Host test
  `test/mobi` (14 test): PalmDOC, dữ liệu thừa cuối khối, decint, cp1252, làm sạch HTML, sách KF7 tự tạo (neo,
  ảnh, cp1252), DRM; hai sách mẫu nếu có trong `~/mobi-samples` (hoặc `$MOBI_SAMPLES`): cùng số phần / ảnh / mục
  lục với bản mẫu, mọi XHTML / OPF / NCX qua expat, 0 liên kết gãy (bỏ qua `<link rel="icon">` Kindle để lại).
- 2026-12-11, bước 3, cách đầu (đã bỏ cùng ngày, commit 8ac82bb91 rồi revert 80d533cf8; cờ `CROSSINK_MOBI`: X4 Pro,
  Plus và simulator của chúng; X4 Classic có PSRAM nhưng chưa bật vì không có máy thử): đường dẫn sách vẫn là tệp `.mobi` (tiến độ, gần đây, thống kê, Pokémon / Vạn
  Quyển), lớp `Epub` mở ZIP từ `<bộ đệm sách>/mobi.epub` (`Epub::getArchivePath`, `lib/Epub/Epub/MobiArchive.*`).
  `ReaderActivity::loadEpub` chuyển khi bản chuyển thiếu hoặc cũ (dấu `mobi.src`: kích thước, giờ sửa, phiên bản bộ
  chuyển), hiện "Đang chuẩn bị sách...", tệp đổi thì xoá bộ đệm nhưng giữ tiến độ / cài đặt sách. Lỗi: DRM và không
  chuyển được có thông báo riêng. `FsHelpers::isEpubReaderBook` thay `hasEpubExtension` ở các chỗ "sách đọc bằng
  trình đọc EPUB" (Thư viện, gần đây, bìa, tiến độ, thống kê, xoá bộ đệm, đổi tên / chuyển chỗ); các chỗ đọc thẳng
  tệp như ZIP hoặc đồng bộ KOReader, gửi sang máy gần, khoá DRM của plugin, kiểu MIME trên web giữ EPUB. Thư viện lấy
  tên / tác giả từ đầu tệp MOBI trước lần mở đầu, không thử bìa trước khi có bản chuyển (dấu "không có bìa" sẽ ở lại
  sau khi chuyển). Thử trên simulator X4 Pro: Alice (KF7), Pride (KF8), một sách tiếng Việt cả `.azw3` (KF8) và `.mobi`
  (KF7): chuyển 43-236 ms trên PC, chữ tiếng Việt, ảnh, mục lục đúng; mở lại dùng bản chuyển; sách DRM tự tạo bị từ
  chối đúng thông báo; tệp đổi giờ sửa thì chuyển lại. Chưa thử được: vị trí đọc giữ sau khi tệp đổi (simulator thoát
  trước khi lưu tiến độ, cả với EPUB). Thấy thêm: thụt lề treo tràn lề trái (PLAN 143, không do bộ chuyển).
- 2026-12-11, bước 3 làm lại theo chủ máy ("tệp gốc vào thư mục ẩn .converted; trùng tên thì chỉ convert 1 file, sau
  đó di chuyển cả 2 đi chỗ khác"): bản chuyển là một EPUB thật `<thư mục>/<tên>.epub` cạnh sách, nên mọi thứ còn lại
  (tiến độ, gần đây, bìa, KOReader, gửi sang máy gần) là của EPUB, không cần ~50 chỗ `isEpubReaderBook`.
  `src/util/KindleBooks.cpp` (`kindlebooks::prepare`): tìm mọi tệp Kindle cùng tên (`.azw3`, `.azw`, `.mobi`, `.prc`),
  nếu chưa có `<tên>.epub` thì chuyển lần lượt theo thứ tự đó tới khi được (`lib/Mobi/MobiFile.*`: ghi `.tmp`, xong mới
  đổi tên), rồi cất mọi tệp đó vào `/.converted` + đường dẫn cũ (trùng thì thêm " (2)"), báo Thư viện quét lại. Đã có
  `<tên>.epub` thì không chuyển, chỉ cất. DRM hay lỗi: không cất gì, báo như trước. `ReaderActivity::onEnter` gọi nó
  trước mọi thứ khác rồi mở EPUB như thường. Thư viện (`LibraryBuilder`) ẩn tệp Kindle khi cạnh nó có `<tên>.epub`, lấy
  tên / tác giả từ đầu tệp MOBI (`mobifile::readInfo`); Folders và biểu tượng sách nhận tệp Kindle (`FsHelpers::isKindleBook`,
  chỉ true khi có `CROSSINK_MOBI`). Thử trên simulator X4 Pro: cặp `70-thoi-quen.azw3` + `.mobi` -> chuyển azw3 (KF8,
  45 ms trên PC), cả hai sang `/.converted/books/`, `state.json` nhớ đường dẫn `.epub`; Alice KF7 -> 80 ms; sách DRM bị
  từ chối và ở nguyên chỗ; Thư viện còn một mục cho mỗi sách.
- 2026-12-11, bước 4 (bản thử của 876202ed4 trên máy của chủ máy, sách chép qua serial vào `books/mobi-test`):

  | Sách | Cỡ | Plus | X4 Pro |
  | --- | --- | --- | --- |
  | Alice (KF7, 2 ảnh) | 0,24 MB | - | 1,9 s |
  | 70 Thói Quen (cặp `.azw3` + `.mobi`, chuyển KF8, 33 ảnh) | 4,2 MB | 4,4 s | 7,9 s |
  | Pride and Prejudice (KF8, 165 ảnh) | 26 MB | 25,1 s | 46,0 s |
  | Sách DRM tự tạo | 0,24 MB | 29 ms, báo DRM | - |

  Thời gian theo cỡ tệp (~1 MB/s trên X4 Pro, ~2 MB/s trên Plus, đọc rồi ghi lại cùng chừng ấy): ảnh đã đọc và ghi
  nguyên khối, nên phần lớn là tốc độ thẻ. Đúng trên cả hai máy: tên / tác giả trước khi mở, cặp cùng tên chuyển
  bản AZW3 rồi cất cả hai, bìa và "Đọc tiếp" sau lần mở đầu, chữ tiếng Việt, thông báo DRM. Thấy thêm: Thư viện
  hiện hai ô cho cặp cùng tên trước khi chuyển; 46 s chỉ có một popup đứng yên; thụt lề treo (PLAN 143) thấy trên
  đầu sách Gutenberg ở Plus.
- 2026-12-11, theo chủ máy: (A) thanh tiến độ dưới "Đang chuẩn bị sách..." (`mobifile::Progress`: phần trăm byte
  đã đọc của tệp, 0-99; `ReaderActivity` vẽ bằng `fillPopupProgress` mỗi 10% và cách nhau >= 4 s, vì mỗi lần làm mới
  giữ việc chuyển lại ~0,6 s trên Plus: vẽ mỗi giây làm Pride 25 -> 36 s, nay 28 s với 5 lần vẽ). (B) Thư viện chỉ
  liệt kê tệp Kindle sẽ được chuyển trong các tệp cùng tên (`hasPreferredTwin` trong `LibraryBuilder`: .epub, .azw3,
  .azw, .mobi, .prc). Đã thử trên Plus: cặp `70b.azw3` + `.mobi` một ô AZW3. Hai bản thử còn trên máy (Plus và X4 Pro chạy bản `CROSSINK_SERIAL_INPUT`); X4 Pro
  không có `/books`, nên sách thử để ở `/mobi-test`.

## Tiến độ CBZ

- 2026-12-11, bước 1 (`lib/Comic`, host test ComicTest): danh sách trang theo thứ tự tự nhiên (bỏ `__MACOSX/`, tệp ẩn;
  đếm webp/bmp/avif không đọc được), ComicInfo.xml (Series #Number, Writer, Manga = YesAndRightToLeft), khung vừa màn
  hình, ô phóng 2x2 chồng 10%.
- 2026-12-11, bước 2-3 (cờ `CROSSINK_COMIC`, cùng 5 môi trường với MOBI): lớp `Xtc` mở `.cbz` (`FsHelpers::isComicBook`,
  `hasXtcExtension` nhận `.cbz`, Thư viện xếp vào loại XTC), nên Thư viện, gần đây, thống kê, Pokémon / Vạn Quyển, màn
  hình ngủ đi đường XTC sẵn có. Chương = các trang cùng thư mục khi có >= 2 thư mục. Bìa và ảnh nhỏ từ trang đầu
  (`cover_src.jpg` trong cache sách). `XtcReaderActivity::renderComicPage` vẽ trang qua `ImageBlock` (nguồn = số trang;
  ảnh đọc thẳng từ ZIP vào PSRAM), lớp đen trắng rồi hai lớp xám từ bộ đệm điểm ảnh (.pxc); giữ bộ đệm của 4 trang
  gần nhất, lúc mở xoá bộ đệm cũ trừ trang đang đọc. JPEG progressive giải đầy đủ trong PSRAM (log "DC coefficients only"
  in trước khi thử bộ giải đầy đủ, không có nghĩa là chất lượng thấp).
- Đo trên máy (`dragonball-test-17p.cbz`, trang JPEG progressive 1209x1612): X4 Pro trang mới 4,6 s (giải mã 3,2 s),
  trang đã xem 1,5 s; Plus (16 mức xám) trang mới 5,9 s (giải mã 3,6 s), trang đã xem 2,8 s. Bìa trong Thư viện đúng
  trên cả hai. Tệp thử còn ở `/books` của cả hai máy.
- 2026-12-11, bước 4: `RenderConfig::cacheOnly` (JPEG, PNG: giải cả ảnh vào .pxc, không cắt theo màn hình, không vẽ)
  và `ImageBlock::decodeToCache`. Giải mã sẵn trang sau theo hướng đang lật ngay sau khi trang hiện tại lên màn hình.
  Phóng: menu "Phóng to" / "Xem cả trang" hoặc chạm giữ >= 0,5 s (chạm đúp không dùng được: chạm đơn đã lật trang);
  trang được giải một lần ở cỡ phóng (ô 55% vừa màn hình), bốn ô vẽ từ cùng bộ đệm, lệch ra ngoài màn hình; lật = ô
  kế, qua ô cuối sang trang sau cả trang, Back về cả trang. Tương phản: `RenderConfig::toneCurve` (đường mũ 1,6 / 2,4,
  xám >= 235 thành trắng), bộ đệm riêng "_c1"/"_c2". Manga: chiều chạm / vuốt (`detectTouchPageTurn` rtl) và thứ tự ô;
  mặc định theo ComicInfo; lưu `comic.bin` trong cache truyện. Trang đôi: renderer xoay `LandscapeClockwise` trong lúc
  vẽ trang đó (cả lớp xám và giải sẵn).
- Đo (bước 5): X4 Pro lật trang đã giải sẵn 1,5 s (giải sẵn ~3,1 s chạy sau khi trang hiện ra), phóng ô đầu 5,6 s, ô
  sau 1,7 s, trang đôi 2,6 s; Plus lật 2,9 s (giải sẵn ~3,5 s), phóng ô đầu 9 s, ô sau 3,6 s. Màn hình Hôm nay hiện
  truyện với tên và tác giả từ ComicInfo; khởi động lại mở lại đúng trang.
- Chưa làm: tên ComicInfo trong Thư viện (Thư viện không đọc siêu dữ liệu XTC, hiện tên tệp), trang WebP, vuốt để dịch
  khi phóng, X3.
- 2026-12-11, PLAN 144 (chỉ thử trên simulator): bộ đệm cả trang (`p<n>_<kind>.pxc`, không còn cỡ trong tên: kích thước
  kiểm tra theo đầu tệp) nằm lâu dài trong `pages_c<k>/<n / 100>/` của cache truyện; bộ đệm phóng `z<n>_<w>x<h>_c<k>` giữ
  3 cái gần nhất; lúc mở xoá `pg*` (kiểu cũ) và `z*`. Nền: `loop()` thấy rảnh >= 5 s (hoặc đang "Chuẩn bị cả truyện")
  thì đặt `comicPrepareTick` và gọi `Activity::requestUpdate()`; `render()` giải một trang (`prepareNextComicPage`, trang
  chưa có sau trang đang xem, rồi từ đầu) và chỉ vẽ lại khi có yêu cầu vẽ khác (`comicScreenShowsPage` bị xoá bởi
  `requestUpdate` của lớp, hoặc `ActivityManager::restoredActivityAwaitingRender()`). Giải mã phải chạy trên luồng vẽ
  (stack 24 KB; vòng chính 10 KB). `preventAutoSleep()` khi cắm sạc hoặc đang chạy hết, tới khi xong. Bản đồ trang đã
  chuẩn bị đọc từ tên tệp trong các thư mục nhóm (lần đầu cần).
- 2026-12-11, PLAN 145: `comic::findPanels` trên bộ đệm cả trang (`ImageBlock::readCachedValues`, giá trị 2 bit). Đã
  thử trên 9 trang quét của tệp 611 MB (ảnh dựng lại bằng Python ở 480 px, 4 mức): tách đúng phần lớn khung; khung
  không viền có khoảng trắng bên trong đôi khi bị chia (giảm bằng bề rộng tối thiểu 1/6 trang), trang nền tối không
  tách. Mức phóng chung mỗi trang tối đa 1,8x: 2x cần dải giải mã cao hơn 24 KB của `PixelCache` ("Cache band too
  small"). Simulator Plus không bật `CROSSINK_PROGRESSIVE_JPEG` nên không ghi được bộ đệm 16 mức cho trang JPEG
  progressive (máy thật thì được).
- 2026-12-11, PLAN 145 vòng 2, thử trên 80 trang (0-39, 400-419, 1200-1219 của tệp 611 MB, bộ đệm 2 bit của
  simulator): thêm vết cắt "viền đôi" (hai dòng >= 60% mực cách 2-6 px, dòng nhạt nhất giữa chúng <= nửa) cho khe
  xám 1 px; `framed()` (một đường >= nửa mực gần ít nhất hai cạnh) và luật "quá nửa số mảnh có viền", nếu không thì
  hiện cả trang (bìa, tranh minh hoạ, trang chữ không còn bị cắt). Còn: bố cục chéo, tranh tràn lề (cả trang), vài
  hàng dính nhau.
- 2026-12-11, PLAN 145 vòng 3: so với thuật toán của Banana Comic Converter (chạy nguyên mã JS bằng node trên ảnh gốc
  1209x1612): web tách tốt hơn trang khe xiên (13, 60, 62) nhờ ccSplit, nhưng cắt vụn bìa/trang chữ và gộp hàng ở trang
  nhiều khung nhỏ (74, 75, 79). Thêm vào bản máy: `islands()` (đảo mực 8-liên thông bằng union-find trên các đoạn
  mực, chỉ cho phần >= 30% trang không có khe thẳng; mỗi đảo phải có mực gần mép hộp trên >= 80% chiều dài ở ít nhất
  3 cạnh, nếu không thì giữ nguyên), `separateOverlaps` và thứ tự đọc `order` như bản web. Trang 40, 62, 63, 77 tốt
  hơn; trang 13 không đổi (các khung nối liền nhau ở 480 px).
- 2026-12-12, PLAN 145 vòng 4: thử cùng bộ tách trên ảnh gốc thu nhỏ không dither (480, 720, 960, 1209 px rộng,
  4 mức theo ngưỡng 64/128/200): ngay ở 480 px đã tốt hơn bộ đệm dither ở khoảng 50/80 trang; lớn hơn không thêm gì
  và chậm hơn (2 -> 13 ms/trang trên PC). Thủ phạm là dither (lấp khe mảnh, làm đứt viền), không phải độ phân giải.
  Trong máy: `RenderConfig::grayMap` (DirectCacheWriter ghi xám trước dither), `ImageBlock::decodeToCache(..., grayMap)`
  giải mã lại kể cả khi có bộ đệm; `findComicPanels` cấp bản xám cỡ trang (X4 Pro 384 KB, Plus ~830 KB, PSRAM), tìm
  khung, ghi `pages_c<k>/<bucket>/k<n>.pnl` ("CPN1", cỡ trang, rtl, số khung, các khung 16 bit). Chuẩn bị nền và
  giải trước trang sau cũng tạo tệp này (một lần giải mã).
- 2026-12-12, trên máy của chủ máy (bản thử 8c9639e3c, X4 Pro và Plus): giải mã một trang 3,1-3,7 s X4 Pro /
  3,5-4,7 s Plus, tách khung trên ảnh xám thêm 0,3-0,7 s / 0,5-1,1 s. Ba lỗi chủ máy gặp, đã sửa:
  - Tệp 611 MB (2.176 trang, tên ~98 byte) treo Plus: mỗi tên trang là một chuỗi riêng, khối nhỏ luôn ở RAM trong,
    ~240 KB, còn 740 byte nên mọi trang giải mã lỗi. Nay `comic::PageList` giữ tên trong một vùng (PSRAM); RAM trong
    giữ ~175 KB khi mở truyện này.
  - Lật trang / Back / phím Home "không ăn": giải trước trang sau và chuẩn bị nền chạy trên luồng vẽ 4-5 s một trang,
    vòng của trình đọc chờ khoá vẽ nên lần bấm bị mất (thấy lại trên X4 Pro bằng bản cũ). Nay mọi đầu vào (phím,
    chạm, phím cảm ứng trước của Plus) đặt `comic_background::stop()`, bộ giải JPEG / PNG dừng ở lần đọc / hàng kế
    (`RenderConfig::shouldStop`), trang đó chuẩn bị lại sau. Đo trên Plus: Back trong lúc chuẩn bị nền -> phần nền
    dừng ngay, về màn hình chính ~2 s (1,7 s là đọc lại thư mục ZIP cho thẻ Hôm nay); một lần (trong 4) Back vẫn chờ
    hết trang đang giải, chưa rõ vì sao.
  - Plus khởi động lại một lần (INT_WDT, CPU_LOCKUP) khi chuẩn bị nền: CPU đổi 320 / 80 MHz giữa mỗi hai trang. Nay
    trình đọc giữ xung đủ khi có việc nền (`skipLoopDelay`); 3 phút, 35 trang sau đó không lỗi (xung còn đổi vài lần).
  Còn thấy: trang đầu khi mở hiện hai lần (vẽ lại ~1,9 s); trang đầu X4 Pro một lần chỉ giải hệ số DC (thiếu khối
  PSRAM lúc đó); mỗi trang của tệp lớn quét lại thư mục ZIP trên thẻ (~0,4 s).