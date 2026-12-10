# Vạn Quyển: Đệ tử (đã làm)

Đề xuất chi tiết cho ý 7 trong [vanquyen-ideas.md](vanquyen-ideas.md), ngày 2026-12-10. Phần đã chốt
(2026-12-09): từ Nguyên Anh trở lên thu nhận đệ tử; đệ tử tự tu luyện theo thời gian đọc của chủ và
thỉnh thoảng mang quà về. Phần dưới là luật, con số, màn hình và save. **Đã duyệt hết theo đề xuất và đã
làm (2026-12-10): chỗ làm khác đề xuất ở mục 10.**

## 1. Tóm tắt

- Tới **Nguyên Anh**, người tu luyện có thể nhận **một đệ tử**; tới **Luyện Hư** hai, tới **Đại Thừa**
  ba (tối đa 3).
- Đệ tử **tu luyện theo phút đọc của sư phụ**: mỗi phút đọc, mỗi đệ tử nhận nửa số linh khí của phút đó,
  gấp đôi khi cuốn sách cùng hệ với linh căn của nó. Linh khí của đệ tử là của riêng nó, không cộng vào
  linh khí của sư phụ, nên nhịp cảnh giới không đổi.
- Mỗi đệ tử được giao một việc **lịch luyện** (hái thuốc, săn yêu, khai khoáng) hoặc **bế quan**. Cứ
  120 phút đọc, đệ tử đi lịch luyện về một lần, quà vào thẳng kho, màn hình báo một lần.
- Tới **Nguyên Anh**, đệ tử **xuất sư**: rời đi với một món quà lớn (pháp bảo Thượng phẩm hệ của nó và
  linh thạch) và nhường chỗ cho người mới. Số đệ tử đã xuất sư là thước đo lâu dài, giữ qua chuyển thế.
- Đệ tử không đánh nhau và không cần chăm: không đói, không bị thương, không bỏ đi. Chỉ cần đọc sách.

## 2. Thu nhận

- Khi còn chỗ trống, **ngày đọc kế tiếp** (đủ 20 phút) có một người **xin bái sư**: tên, linh căn (một
  hệ, ngẫu nhiên), cảnh giới Luyện Khí. Mỗi lúc chỉ có một người chờ.
- Người chơi **nhận** hoặc **từ chối**. Từ chối thì ngày đọc sau có người khác (đổi hệ để chọn linh căn
  mình muốn). Người chờ không hết hạn.
- Tên: họ và tên Hán Việt ghép từ hai danh sách (8 họ × 16 tên, ví dụ "Lâm Thanh Vân", "Tô Như
  Tuyết"), không dùng tên nhân vật của truyện có sẵn. Tiếng Anh giữ nguyên tên (danh từ riêng, như tên
  cảnh giới).
- Mỗi đệ tử chỉ có một linh căn, nên hệ quyết hai thứ: sách nào giúp nó tu nhanh, và thảo dược nó hái về.

| Cảnh giới của sư phụ | Số đệ tử |
|---|---|
| Nguyên Anh, Hóa Thần | 1 |
| Luyện Hư, Hợp Thể | 2 |
| Đại Thừa trở lên | 3 |

## 3. Tu luyện

- Mỗi phút đọc được ghi nhận, mỗi đệ tử nhận **11 linh khí** (nửa của 22), **22** khi sách cùng hệ.
  Phút đọc thứ ba trở đi trong ngày theo mức giảm như của sư phụ (một nửa sau 2 giờ, một phần năm sau 4
  giờ). Lễ, rằm, đốn ngộ, trận pháp, pháp bảo không nhân phần của đệ tử (giữ đơn giản).
- **Bế quan**: không đi lịch luyện, tu nhanh gấp rưỡi.
- Cảnh giới của đệ tử dùng ngưỡng linh khí của bảng cảnh giới sẵn có: Trúc Cơ 5.000, Kết Đan 16.500,
  Nguyên Anh 30.500 (là lúc xuất sư). Đệ tử tự đột phá khi đủ linh khí, không có thiên kiếp, không cần
  quyển.
- **Chỉ điểm**: cho đệ tử một viên **Tụ Khí Đan** để nó nhận 660 linh khí (như sư phụ uống). Mỗi ngày một
  viên cho cả nhóm đệ tử, không tính vào 3 viên mỗi ngày của sư phụ. Đây là chỗ dùng Tụ Khí Đan dư.
- Nhịp ước tính, người đọc 60 phút/ngày, một phần năm sách cùng hệ đệ tử: ~790 linh khí/ngày, nên một
  đệ tử từ lúc nhận tới xuất sư mất **~5-6 tuần** (bế quan ~4 tuần, chỉ điểm mỗi ngày bớt thêm ~1
  tuần). Đo bằng `VanQuyenPace --disciples` khi làm, chỉnh số 11 nếu lệch xa.

## 4. Lịch luyện và quà

Cứ **120 phút đọc** (sách nào cũng được), mỗi đệ tử không bế quan đi lịch luyện về một lần. Quà vào
thẳng kho (không phải bấm nhận), và lần mở game kế tiếp có một màn "Đệ tử mang quà về" liệt kê một
lần (như màn vật phẩm nhận được bên Pokémon). Đệ tử lặp lại việc đã giao cho tới khi đổi.

Quà mỗi lần theo cảnh giới đệ tử (r = 0 Luyện Khí, 1 Trúc Cơ, 2 Kết Đan):

| Việc | Quà |
|---|---|
| Hái thuốc | 2 + r thảo dược hệ của đệ tử; một phần ba số lần thêm 1 linh mộc phẩm r |
| Săn yêu | 1 yêu đan (2 từ Kết Đan) và 1 yêu cốt phẩm r |
| Khai khoáng | 15 + 10 × r linh thạch và 1 khoáng thạch phẩm r |
| Bế quan | Không có quà, tu nhanh gấp rưỡi |

- Linh mộc, yêu cốt, khoáng thạch là vật phẩm nhiệm vụ tông môn (Hạ, Trung, Thượng phẩm), nên đệ tử
  giúp các nhiệm vụ thu thập và việc nộp thêm cống hiến.
- Kho đầy (99) thì phần đó mất, phần khác vẫn vào (như trứng).
- Ước lượng, ba đệ tử khai khoáng ở Trúc Cơ với 60 phút đọc/ngày mang về ~19 linh thạch/ngày. So với
  các nguồn linh thạch hiện có thì đáng kể nhưng không làm trận pháp cấp 3 (750-1.000) thành rẻ.
- Không có quà nào là linh khí, trứng hay đan dược cho sư phụ (giữ nhịp cảnh giới và ấp trứng như đã
  đo).

## 5. Xuất sư

- Khi đệ tử tới Nguyên Anh, lần mở game kế tiếp có màn **xuất sư**: đệ tử bái biệt, để lại **một pháp
  bảo Thượng phẩm** hệ của nó (loại ngẫu nhiên, vào phổ pháp bảo) và **100 linh thạch**. Chỗ trống lại
  có người xin bái sư ở ngày đọc kế.
- Đếm **số đệ tử đã xuất sư** (giữ qua chuyển thế), hiện trên trang Tông môn và dòng danh hiệu Động phủ
  ("· 4 đệ tử xuất sư").
- Không có cách giữ đệ tử lại ở Kết Đan. Ai muốn quà lịch luyện lâu hơn thì không chỉ điểm, cho đi lịch
  luyện thay vì bế quan.
- **Trục xuất**: người chơi có thể cho một đệ tử rời đi bất cứ lúc nào (hỏi lại trước), không có quà,
  để nhận người khác hệ.

## 6. Chuyển thế

- **Đệ tử ở lại** qua chuyển thế, vẫn tu luyện và đi lịch luyện theo phút đọc như cũ: chúng là người
  của tông môn, không phải của cảnh giới.
- Số chỗ theo cảnh giới hiện tại: sau chuyển thế người chơi giữ đệ tử đang có nhưng không nhận thêm cho
  tới khi lại tới Nguyên Anh (và người xin bái sư đang chờ cũng chờ tới lúc đó).
- Lý do: chuyển thế đã mất linh khí, cảnh giới và linh căn; đệ tử là một trong ít thứ đi theo (như
  tông môn, trận pháp, kỷ lục tháp), và đệ tử Kết Đan mang quà về giúp kiếp mới bắt đầu.

## 7. Màn hình

- **Trang Tông môn**: thêm một dòng **Đệ tử** · "2/3 · 1 người xin bái sư" (hoặc "mở ở Nguyên Anh").
  Đệ tử thuộc tông môn của mình nên đặt ở đây, không thêm ô thứ tư trên Động phủ (ba ô đã đủ một hàng).
- **Trang Đệ tử**: ảnh `de-tu` (prompt có sẵn ở [vanquyen-art-todo.md](vanquyen-art-todo.md) mục 9;
  thiếu thì chỉ có chữ), rồi mỗi đệ tử một dòng: tên, linh căn, cảnh giới, thanh linh khí tới cảnh kế,
  việc đang làm và số phút tới lần về sau. Dòng cuối: người xin bái sư (nếu có), chọn để xem và nhận /
  từ chối.
- **Trang một đệ tử**: đổi việc (bốn lựa chọn), Chỉ điểm (Tụ Khí Đan, khi còn lượt hôm nay), Trục xuất.
- **Hôm nay**: thẻ Vạn Quyển thêm "Có người xin bái sư" và "Đệ tử mang quà về" vào dòng việc chờ.
  "Xin bái sư" và "xuất sư" bật huy hiệu tông môn (`sectNews`), quà thì không (không gấp).
- Tiếng Anh: "Disciples", "asks to become your disciple", "Herb gathering / Beast hunting / Mining /
  Secluded cultivation", "Guidance" (chỉ điểm), "graduates" (xuất sư), "Dismiss" (trục xuất).

## 8. Code, save, flash

- Thư viện game: `lib/VanQuyen/VanQuyenDisciple.h/.cpp`: `discipleSlots(state)`, phần đệ tử trong
  `creditMinutes` (linh khí, đột phá, phút lịch luyện, quà), `acceptCandidate`, `declineCandidate`,
  `setErrand`, `guideDisciple` (Tụ Khí Đan), `dismissDisciple`, xuất sư; quà ghi vào một
  `DiscipleEvents` cho màn hình. Dùng `gameRandom` của save.
- Màn hình: `BeastView::DiscipleList` và `BeastView::Disciple` mở từ trang Tông môn; màn quà và màn
  xuất sư như các màn thông báo sẵn có.
- **Save v17**, nối sau v16, ~46 byte: mỗi đệ tử 10 byte (tên 1, hệ 1 với 0 = trống, cảnh giới 1, việc
  1, linh khí 4, phút lịch luyện 2) × 3, người chờ 2, ngày chỉ điểm 4, số đã xuất sư 2, và quà chưa báo
  (bộ đếm gộp theo loại, ~8 byte) để màn quà liệt kê khi mở game. Save cũ: không đệ tử.
- Flash ~6 KB (logic, ~45 chuỗi hai thứ tiếng, 24 tên). X3 hôm nay 96,4%.
- Test: số chỗ theo cảnh giới, người xin bái sư chỉ ở ngày đọc và chỉ khi còn chỗ, linh khí và mức giảm
  trong ngày, gấp đôi cùng hệ, bế quan, đột phá, quà theo việc và cảnh giới, kho đầy, chỉ điểm mỗi ngày
  một lần, xuất sư (pháp bảo, linh thạch, bộ đếm, chỗ trống), trục xuất, qua chuyển thế, save v16 nạp
  được.

## 9. Câu hỏi cho chủ sở hữu

1. **Số đệ tử**: 1 / 2 / 3 theo Nguyên Anh / Luyện Hư / Đại Thừa (đề xuất), hay chỉ một?
2. **Quà**: lịch luyện mỗi 120 phút đọc với việc do người chơi giao (đề xuất), hay đệ tử tự mang quà
   ngẫu nhiên, không có lựa chọn?
3. **Xuất sư** ở Nguyên Anh với quà lớn rồi nhận người mới (đề xuất), hay đệ tử ở lại mãi và lớn theo
   cảnh giới sư phụ?
4. **Đánh nhau**: đệ tử không vào trận (đề xuất), hay đệ tử Kết Đan được làm trợ thủ trong bí cảnh /
   Trấn Yêu Tháp?
5. **Chuyển thế**: đệ tử ở lại (đề xuất), hay rời đi hết?
6. **Chỗ đặt**: dòng trên trang Tông môn (đề xuất), hay ô thứ tư trên Động phủ?
7. **Chỉ điểm** bằng Tụ Khí Đan, một viên mỗi ngày (đề xuất), có hay bỏ?

## 10. Đã làm (2026-12-10)

Chủ sở hữu duyệt hết theo đề xuất (2026-12-10). Code: `lib/VanQuyen/VanQuyenDisciple.*` (chỗ, người xin bái
sư, tu luyện, lịch luyện, xuất sư, chỉ điểm, trục xuất), phần đệ tử trong `creditMinutes`, save v17 (+46 byte,
v16 vẫn đọc được), các hành động trong `VanQuyenService`, màn hình `BeastView::DiscipleList` / `DiscipleOne`
mở từ trang Tông môn, host test `VanQuyenDisciple.*` (8 test), `VanQuyenPace --disciples`. Khác với đề xuất
hoặc đề xuất chưa nói:

- **Cần đã vào tông môn** (đệ tử là người của tông môn): ngoài tông môn thì chưa có chỗ. Ai tới Nguyên Anh
  cũng đã qua Trúc Cơ, nơi gia nhập miễn phí.
- **Xuất sư và quà là hai màn** liên tiếp khi mở game (gộp một màn thì dài quá, bị cắt trên X3).
- Trên trang Đệ tử, người xin bái sư đứng đầu (nút **Nhận** và **Từ chối**), rồi các đệ tử với thanh linh
  khí tới cảnh giới kế. Việc đang làm hiện "Đang làm: ..." và không chọn được.
- Đệ tử mới nhận đi **hái thuốc**. Đổi việc giữ số phút đã đi (không mất phần đường).
- Khi trang Tông môn đã báo tin mới, thẻ Hôm nay không lặp "có người xin bái sư".
- Ảnh: `de-tu` vừa là cảnh trên trang Đệ tử, vừa là icon của dòng trên trang Tông môn
  (`generate_vanquyen_art.py`); thiếu thì chỉ có chữ.

Đo bằng `VanQuyenPace --disciples` (người đọc thường, nhận mọi người xin bái sư, 180 ngày từ chỗ đầu tiên):

| Người đọc | Việc | Chỉ điểm | Ngày tới xuất sư | Xuất sư trong 180 ngày | Linh thạch/ngày |
|---|---|---|---|---|---|
| 30 phút | hái thuốc | không | 81 | 4 | |
| 30 phút | bế quan | không | 52 | 6 | |
| 30 phút | hái thuốc | có | 41 | 8 | |
| 60 phút | hái thuốc | không | 39 | 10 | |
| 60 phút | khai khoáng | không | 39 | 10 | 29 |
| 60 phút | bế quan | không | 26 | 16 | |
| 60 phút | hái thuốc | có | 29 | 15 | |
| 120 phút | khai khoáng | không | 20 | 23 | 61 |

Người đọc 60 phút: ~5,5 tuần một đệ tử (bế quan ~4 tuần), đúng mục tiêu. Hái thuốc mang về ~4 thảo dược mỗi
ngày; khai khoáng ~29 linh thạch mỗi ngày, so với 100-220 từ các nguồn khác ở Nguyên Anh trở lên
(`--economy`). Flash: X3 96,6%, Plus 94,1%.
