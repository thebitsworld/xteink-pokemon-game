# Vạn Quyển: linh điền (đã làm)

Đề xuất chi tiết cho ý 8 trong [vanquyen-ideas.md](vanquyen-ideas.md), ngày 2026-12-10. Phần đã
chốt (2026-12-09): cây lớn theo phút đọc, mùa sinh/cùng hệ/khắc theo tiết khí, héo thì còn nửa thu
hoạch, chỉ chết khi héo bị bỏ mặc qua cả tiết khí, phòng bằng Hộ Sơn Trận, Huyền Quy và đọc sách cùng
hệ với cây. Phần dưới là luật, con số, màn hình và save. **Chủ sở hữu duyệt cả 6 câu theo đề xuất
(2026-12-10); đã làm cùng ngày**, khác đề xuất ở mục 10.

## 1. Tóm tắt

- Từ **Trúc Cơ**, động phủ có linh điền: tối đa **3 ô**, mỗi ô trồng một cây thảo dược của một hệ.
- Gieo bằng **1 thảo dược** cùng hệ. Cây lớn theo **phút đọc đã xác thực** (sách nào cũng được, sách
  cùng hệ với cây lớn nhanh hơn). Chín thì thu hoạch được **3 thảo dược**.
- Mùa **sinh** cho cây lớn nhanh hơn, mùa **cùng hệ** cho thêm một cây khi thu hoạch, mùa **khắc** có
  ngày thời tiết xấu: hôm đó không đọc sách cùng hệ với cây thì cây **héo**.
- Mục đích: có nguồn thảo dược chắc chắn, chọn được hệ, bớt phụ thuộc may rủi. Không làm nhanh nhịp
  cảnh giới quá ~5% (đo bằng `VanQuyenPace`, mục 7).

## 2. Ô đất

| Ô | Mở khi | Ghi chú |
|---|---|---|
| 1 | Trúc Cơ | Huyền Quy (nghề thủ phủ) giữ ô này: không héo |
| 2 | Nguyên Anh | |
| 3 | Luyện Hư | |

- Sau lần Phi Thăng đầu tiên, cả 3 ô mở luôn ở mọi kiếp sau (như cấp tông môn, không mất khi chuyển
  thế). Cây đang trồng ở lại qua chuyển thế.
- Ô đã mở không bao giờ bị khóa lại.

## 3. Trồng, lớn, thu hoạch

| Gì | Luật |
|---|---|
| **Gieo** | Chọn ô trống, chọn hệ: mất 1 thảo dược hệ đó. Không mua hạt bằng linh thạch (Phường thị vẫn không bán thảo dược). |
| **Lớn** | Cần **360 phút** đọc đã xác thực. Phút đọc sách **cùng hệ với cây** tính ×1,5. Mùa **sinh** hệ của cây: ×1,5. Cả hai cùng lúc: ×2 (không cộng dồn quá). Cây ở mọi ô lớn cùng lúc. |
| **Chín** | Cây đứng chờ, không lớn thêm, không hỏng. Vẫn có thể héo nếu gặp ngày xấu. |
| **Thu hoạch** | **3 thảo dược** của hệ cây; **+1** nếu hôm thu hoạch là mùa cùng hệ; cây héo thì còn **một nửa** (làm tròn xuống, ít nhất 1). Ô trống lại. |
| **Linh mộc** | Mỗi lần thu hoạch có cơ hội rơi linh mộc (vật phẩm nhiệm vụ tông môn), như ô thảo dược trong bí cảnh (30% Hạ, 8% Trung, 2% Thượng phẩm). |
| **Nhổ** | Nhổ cây bất cứ lúc nào để trồng hệ khác; không được gì, không hoàn hạt. |

Kho thảo dược đầy (99) thì phần vượt bỏ đi, như các nguồn khác.

## 4. Mùa và thời tiết

Hệ của mùa lấy từ tiết khí (`State::today.season`, đã có). Với mỗi hệ cây:

| Cây | Mùa sinh (lớn ×1,5) | Mùa cùng hệ (+1 khi thu) | Mùa khắc | Thời tiết xấu |
|---|---|---|---|---|
| Kim | Thổ (tứ quý) | Kim (thu) | Hỏa (hạ) | **Nắng hạn** |
| Mộc | Thủy (đông) | Mộc (xuân) | Kim (thu) | **Gió heo may** |
| Thủy | Kim (thu) | Thủy (đông) | Thổ (tứ quý) | **Hanh khô** |
| Hỏa | Mộc (xuân) | Hỏa (hạ) | Thủy (đông) | **Sương giá** |
| Thổ | Hỏa (hạ) | Thổ (tứ quý) | Mộc (xuân) | **Nồm ẩm** |

- Trong mùa khắc, **1/3 số ngày** là ngày xấu, chọn theo ngày (cố định, không ngẫu nhiên khi mở game),
  nên trang linh điền báo trước từ sáng: "Hôm nay: sương giá. Đọc 15 phút sách hệ Hỏa để giữ cây."
- Ngày xấu, cây chưa héo **héo** nếu cuối ngày chưa có đủ **15 phút đọc sách cùng hệ với cây** và ô
  không được che (Huyền Quy giữ ô 1; Hộ Sơn Trận che cả ruộng khi có trận pháp, ý 9).
- **Không phạt người ít mở game**: chỉ ngày mà game có thấy (có đọc sách hoặc mở game) mới có thời
  tiết. Ngày máy tắt, không đọc, không mở game thì không có gì xảy ra với cây.
- **Héo**: cây vẫn lớn, thu hoạch còn một nửa. **Chữa**: đọc **30 phút** sách cùng hệ với cây (cộng
  dồn, không cần một lần), cây tươi lại.
- **Chết**: cây héo **15 ngày** (một tiết khí) mà chưa chữa, chưa thu hoạch thì chết, ô trống, mất hạt.
  Đếm theo ngày thật, vì đây là cây bị bỏ mặc chứ không phải ngày xấu mới.
- Một cây trong mùa khắc (~72 ngày/năm) gặp khoảng 24 ngày xấu. Người đọc 60 phút/ngày cần ~6 ngày
  cho một vụ, nên gặp trung bình 2 ngày xấu mỗi vụ trong mùa khắc.

## 5. Màn hình

- **Bảo khố**: thẻ **Linh điền** ngay trên năm ô thảo dược, ghi tóm tắt ("2 cây đang lớn, 1 cây
  chín"; ngày xấu thì "Sương giá hôm nay"). Chạm (hoặc chọn) để mở trang linh điền. Không thêm trang
  thứ bảy vào thanh tab (sáu trang đã chật).
- **Trang linh điền**: mỗi ô một thẻ: tên cây ("Xích Viêm Quả"), hình thảo dược sẵn có, thanh lớn
  (phút đã có / 360), trạng thái (đang lớn, chín, héo: còn X phút chữa, chết sau Y ngày), dòng mùa
  ("Mùa Mộc: lớn ×1,5") và nút Thu hoạch / Gieo / Nhổ. Ô chưa mở ghi cảnh giới cần.
- **Huy hiệu chú ý** (dấu trên tab Bảo khố, thẻ Vạn Quyển ở Today): có cây chín, có cây héo, hoặc
  hôm nay ngày xấu với một cây chưa được giữ.
- Ảnh: dùng hình thảo dược sẵn có. Cảnh linh điền (`linh-dien-nho1b`) là tùy chọn, có thì hiện như cảnh
  tông môn; thêm prompt vào [vanquyen-art-todo.md](vanquyen-art-todo.md).
- Tiếng Anh: "Spirit field", nắng hạn "Drought", gió heo may "Autumn gale", hanh khô "Dry spell",
  sương giá "Frost", nồm ẩm "Damp".

## 6. Code, save, flash

- Thư viện game (`lib/VanQuyen`): `FieldPlot { element+1, growth (phút ×2, để tính ×1,5), flags
  (héo, chín), wiltDay, cureMinutes }`, `plant`, `harvest`, `uproot`, `growField` gọi từ
  `creditMinutes` (cùng chỗ với `rollHerbs`), `fieldWeather(today, element)`, và `settleFieldDay`
  khi thấy một ngày mới: chốt ngày trước (xấu mà chưa giữ thì héo), rồi xét cây chết.
- Ngày xấu: `hash(dayIndex, hệ cây) % 3 == 0` trong mùa khắc; game và màn hình tính cùng một hàm.
- **Save v14**: 3 ô × 9 byte + ngày đang theo dõi (4) + phút đọc cùng hệ hôm nay theo hệ (5 × 1, chặn
  ở 15) ≈ 36 byte, nối sau v13. Save cũ: linh điền trống, ô mở theo cảnh giới hiện tại.
- Flash ~3-4 KB (logic, chữ hai thứ tiếng). X3 còn ~260 KB.
- Test: lớn đúng tốc độ (thường, cùng hệ, mùa sinh, cả hai), thu hoạch (mùa cùng hệ, héo), ngày xấu
  có/không giữ (đọc 15 phút, Huyền Quy, ô 2), chữa, chết sau 15 ngày, ngày không thấy không héo, save
  cũ nạp được, chuyển thế giữ ô.

## 7. Nhịp chơi

Hôm nay thảo dược đến từ: lượt rơi khi đọc (~0,8 cây mỗi giờ), Huyền Quy (1 cây mỗi ngày đọc), ô
thảo dược trong bí cảnh và cơ duyên. Thảo dược thành Tụ Khí Đan (3 cây = 660 linh khí, tối đa 3 viên
một ngày), nên mỗi cây thêm đáng ~150 linh khí, khoảng 7 phút đọc.

Ước tính trước khi làm (người đọc 60 phút/ngày, sách lẫn các hệ): một ô cho một vụ mỗi ~5-6 ngày, lời
2 cây, tức ~0,35 cây/ngày; 3 ô ~1 cây/ngày, thêm ~10% linh khí khi đủ 3 ô (từ Luyện Hư). Vì vậy ô 2
và 3 mở muộn.

**Mục tiêu**: người đọc 60 phút/ngày tới Phi Thăng không sớm hơn quá ~5% (hôm nay 2,8 tháng). Sau
khi làm, `VanQuyenPace` thêm linh điền (gieo hệ có lợi nhất theo mùa, thu ngay khi chín); nếu nhanh quá
thì kéo dài 360 phút, không giảm lượng rơi khi đọc.

## 8. Ngoài phạm vi đợt này

- Hộ Sơn Trận: là trận pháp (ý 9); đợt này chỉ để sẵn chỗ "ô được che".
- Nhiệm vụ tông môn "thu hoạch N cây": để sau, khi có số liệu linh điền.
- Cây hiếm, giống cây, phân bón: không làm.

## 9. Câu hỏi cho chủ sở hữu

1. **Hạt giống**: 1 thảo dược cùng hệ (đề xuất), hay gieo miễn phí?
2. **Tốc độ và sản lượng**: 360 phút, 3 cây (lời 2) (đề xuất), hay nhanh hơn/nhiều hơn (chấp nhận
   nhịp cảnh giới nhanh hơn)?
3. **Số ô và mốc mở**: 1 ô Trúc Cơ, 2 ô Nguyên Anh, 3 ô Luyện Hư (đề xuất)?
4. **Ngày xấu**: 1/3 số ngày mùa khắc, giữ cây bằng 15 phút đọc sách cùng hệ (đề xuất), hay mọi ngày
   mùa khắc đều xấu?
5. **Chỗ đặt**: thẻ trong Bảo khố mở trang linh điền (đề xuất), hay một trang tab riêng?
6. **Linh mộc khi thu hoạch** (liên kết tông môn): có (đề xuất) hay không?

## 10. Đã làm (2026-12-10)

- Thư viện: `lib/VanQuyen/VanQuyenField.h/.cpp` (`settleField`, `growField`, `plantField`,
  `harvestField`, `uprootField`, `fieldBadDay`, `fieldSeasonFor`...), gọi từ `creditMinutes`; save
  **v14** (3 ô × 9 byte + `fieldDay` + `fieldSeason` + 5 phút giữ cây theo hệ = 37 byte). Màn hình mở
  trò chơi cũng chốt ngày mới (`VanQuyenService::refreshSect`). 13 test `VanQuyenField.*`.
- Màn hình: dòng **Linh điền** đầu Bảo khố (tóm tắt, hoặc cảnh báo của ô cần chăm), trang các ô (thanh
  lớn, trạng thái), trang một ô (gieo theo hệ với dòng mùa; thu hoạch; nhổ, bấm hai lần). Trang một
  ô ghi trạng thái, mùa và Huyền Quy phía trên danh sách (xuống dòng được). Thẻ Hôm nay: "linh điền
  cần chăm".
- **Khác đề xuất:**
  - **480 phút** thay 360. Đo `VanQuyenPace` (người chơi thu ngay khi chín, gieo hệ được mùa nuôi):
    với 360 phút người đọc truyện dài một hệ (D) tới Phi Thăng 3,0 → 2,6 tháng (−13%); với 480 còn
    2,8 tháng (−7%), 600 phút cũng 2,8, nên phần còn lại là nhiễu của một lần chạy. Người đọc 30, 60,
    120 phút/ngày không đổi (5,4 / 2,8 / 1,5 tháng). `VQ_NO_FIELD=1` đo không có linh điền.
  - Ngày xấu dùng bộ trộn của murmur3: bản đầu cho cả năm hệ cùng xấu một ngày; giờ mỗi hệ có ngày
    xấu riêng (Kim và Hỏa cùng xấu ~1/9 số ngày, có test).
  - Thanh lớn không hiện ở ô đang héo hoặc gặp ngày xấu, để dòng chữ đủ chỗ.
- Flash X3: 96,0% → 96,2% (+9 KB). Ảnh: dùng hình thảo dược sẵn có; chưa có cảnh `linh-dien-nho1b`.
- Simulator: `scripts/vanquyen_test_save.py` nay ghi save v14, `VQ_FIELD="<hệ>:<phút>:<héo mấy ngày
  trước hoặc ->,..."` trồng sẵn các ô, `VQ_FIELD_SEASON` mùa của hôm nay.
- Chưa thử trên máy thật.
