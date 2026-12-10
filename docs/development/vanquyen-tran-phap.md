# Vạn Quyển: trận pháp (chờ duyệt)

Đề xuất chi tiết cho ý 9 trong [vanquyen-ideas.md](vanquyen-ideas.md), ngày 2026-12-10. Phần đã
chốt (2026-12-09): bày trận trong động phủ, Tụ Linh Trận (+linh khí), Hộ Sơn Trận (giảm thương tích),
mua hoặc nâng cấp bằng linh thạch, thêm chỗ tiêu linh thạch ngoài lò đan. Linh điền (ý 8) đã hứa Hộ
Sơn Trận che cả linh điền. Phần dưới là luật, con số, màn hình và save. **Chưa code: chờ chủ sở hữu
duyệt các câu ở mục 9.**

## 1. Tóm tắt

- Từ **Trúc Cơ**, động phủ có **trận pháp**: ba trận, mỗi trận ba cấp, bày và nâng cấp bằng **linh
  thạch**. Trận đã bày luôn chạy, không tốn gì mỗi ngày.
- **Tụ Linh Trận**: thêm một ít linh khí khi đọc. **Hộ Sơn Trận**: bớt thương tích trong trận đấu, từ
  cấp 2 che linh điền khỏi ngày xấu. **Thanh Tâm Trận** (trận thứ ba, đề xuất mới): tâm ma kiếp nhẹ
  hơn, đạo tâm ít bị trừ khi bỏ ngày.
- Mục đích: chỗ tiêu linh thạch cho cả kiếp, không chỉ lò đan. Giá đặt theo phần dư đo được (mục 7):
  một kiếp đủ mua khoảng một nửa, phần còn lại sang kiếp sau, vì trận **giữ qua chuyển thế**.
- Không làm nhanh nhịp cảnh giới quá ~5% cho người đọc 60 phút/ngày (đo bằng `VanQuyenPace`).

## 2. Ba trận

| Trận | Cấp 1 | Cấp 2 | Cấp 3 |
|---|---|---|---|
| **Tụ Linh Trận** (linh khí khi đọc) | +2% | +3% | +5% |
| **Hộ Sơn Trận** (thương tích trong trận đấu) | −15% | −25%, **che linh điền** | −35% |
| **Thanh Tâm Trận** (tâm ma kiếp, đạo tâm) | tâm ma −5% sức mạnh | −10%, bỏ ngày trừ đạo tâm một nửa | −15% |

- **Tụ Linh Trận** nhân linh khí của phút đọc, cùng chỗ với linh tuyền của Băng Giao (+5%) và pháp
  bảo; không nhân phần thưởng (đốn ngộ, quyển, lễ).
- **Hộ Sơn Trận** giảm phần sát thương người tu luyện nhận trong mọi trận đấu (gặp yêu thú, bí cảnh,
  yêu vương, tâm ma kiếp), cộng nhân với Huyền Vũ. Linh thú không được che (đã có hộ thể). Từ cấp 2,
  ngày xấu không làm héo cây ở ô nào (`plotGuarded()` trả về đúng cho mọi ô): Huyền Quy và đọc sách
  cùng hệ vẫn giữ cây như cũ khi chưa có trận.
- **Thanh Tâm Trận** hạ sức mạnh của tâm ma (hôm nay 130% chỉ số của người tu luyện) xuống 125 / 120 /
  115%. Từ cấp 2, ngày bỏ lỡ chỉ trừ một nửa đạo tâm. Đây là trận thứ ba đề xuất thêm (câu 1): nó cho
  người ít đọc một chỗ tiêu linh thạch có ích mà không thêm linh khí.

## 3. Giá và mốc mở

| Trận | Cấp 1 | Cấp 2 | Cấp 3 | Tổng |
|---|---|---|---|---|
| Tụ Linh Trận | 300 (Trúc Cơ) | 900 (Nguyên Anh) | 2.000 (Luyện Hư) | 3.200 |
| Hộ Sơn Trận | 200 (Trúc Cơ) | 700 (Kết Đan) | 1.800 (Hóa Thần) | 2.700 |
| Thanh Tâm Trận | 250 (Kết Đan) | 800 (Hóa Thần) | 1.500 (Hợp Thể) | 2.550 |
| **Cả ba** | | | | **8.450** |

- Phải đủ cảnh giới mới bày hoặc nâng cấp; nâng cấp lần lượt (cấp 1 rồi mới tới cấp 2).
- Không tháo trận, không hoàn linh thạch.
- So với phần dư một kiếp (có bí tịch và luật linh căn, mục 7): người đọc 30 phút dư ~4.800, 60 phút
  ~4.400, 120 phút ~1.700. Một kiếp mua được khoảng một nửa đến hai phần ba; người đọc 120 phút/ngày
  (kiếp ngắn, ít ngày nên ít linh thạch) cần hai đến ba kiếp.

## 4. Chuyển thế

- Cấp trận **giữ qua chuyển thế** (như cấp tông môn và ô linh điền), nên linh thạch dư kiếp trước vẫn
  có chỗ dùng ở kiếp sau.
- Nhưng ở kiếp mới, trận chỉ chạy tới cấp mà cảnh giới hiện tại cho phép: Tụ Linh Trận cấp 3 chỉ chạy
  lại từ Luyện Hư. Như vậy các kiếp sau không nhanh thêm ở những cảnh giới đầu (đã có
  `LIFE_SPEEDUP_PERCENT` lo việc đó), và màn hình ghi "cấp 3 (đang chạy cấp 1, cấp 2 từ Nguyên Anh)".

## 5. Màn hình

- **Bảo khố**: dòng **Trận pháp** giữa Linh điền và Luyện đan, tóm tắt "Tụ Linh 2 · Hộ Sơn 1" hoặc
  "Chưa bày trận". Chọn để mở trang trận pháp. Bảo khố đã là nơi của linh điền, lò đan và Phường thị
  (những thứ mua bằng linh thạch); trang Động phủ không phải danh sách, đặt ở đó phải thêm một nút
  riêng (câu 7). Không thêm trang tab (sáu trang đã chật).
- **Trang trận pháp**: mỗi trận một dòng: tên, cấp đang có, hiệu quả đang chạy, giá cấp sau (hoặc cảnh
  giới cần). Chọn một trận mở trang của nó: mô tả ba cấp, nút **Bày trận** / **Nâng cấp (N linh
  thạch)**, bấm hai lần để xác nhận như nút nhổ cây. Thiếu linh thạch thì nút ghi số còn thiếu.
- Linh điền: ô được Hộ Sơn Trận che ghi "Hộ Sơn Trận che" thay cho cảnh báo ngày xấu.
- **Huy hiệu chú ý**: không thêm (mua trận không gấp). Có thể ghi "đủ linh thạch nâng cấp" trên dòng
  Trận pháp, không bật huy hiệu tab.
- Ảnh: tùy chọn cảnh `tran-phap-nho1b` (128 px trên đầu trang, như lò đan) và ba biểu tượng trận; thiếu
  thì chỉ có chữ. Thêm prompt vào [vanquyen-art-todo.md](vanquyen-art-todo.md).
- Tiếng Anh: "Formations", Tụ Linh Trận "Gathering Formation", Hộ Sơn Trận "Mountain Guard
  Formation", Thanh Tâm Trận "Clear Heart Formation" (tên Hán Việt giữ nguyên trong bản tiếng Việt).

## 6. Code, save, flash

- Thư viện game (`lib/VanQuyen/VanQuyenFormation.h/.cpp`): `formationLevel(state, f)` (cấp đã mua),
  `formationActiveLevel(state, f)` (chặn theo cảnh giới), `formationPrice`, `formationRealm`,
  `buyFormation(state, f)`. Hiệu quả gọi từ chỗ sẵn có:
  - Tụ Linh: hệ số linh khí trong `creditMinutes`, cạnh `LINH_TUYEN_PERCENT`.
  - Hộ Sơn: sát thương lên người tu luyện trong `VanQuyenBattle.cpp` (cạnh Huyền Vũ), và
    `plotGuarded()` trong VanQuyenField.cpp.
  - Thanh Tâm: `TAM_MA_BASE_PERCENT` và phần trừ đạo tâm khi bỏ ngày (`DAO_TAM_MISSED_*`).
- `VanQuyenService`: thêm hành động `BuyFormation` (arg = trận). Màn hình: hai `BeastView` mới
  (`FormationMain`, `FormationOne`) như `FieldMain`/`FieldPlot`.
- **Save v15**: 3 byte cấp trận, nối sau v14. Save cũ: chưa bày trận nào. Dữ liệu kiếp trước không đổi.
- Flash ~5 KB (logic, ~25 chuỗi hai thứ tiếng). X3 còn ~250 KB.
- Test: giá và mốc cảnh giới, mua lần lượt, thiếu linh thạch, cấp chạy bị chặn sau chuyển thế, linh khí
  +%, thương tích giảm (cộng với Huyền Vũ), ô linh điền được che từ cấp 2, tâm ma yếu hơn, đạo tâm trừ
  một nửa, save v14 nạp được.

## 7. Nhịp chơi

- Linh thạch hôm nay (đo ở [vanquyen-tong-mon.md](vanquyen-tong-mon.md), có bí tịch và luật linh
  căn): thu 93 / 118 / 80 mỗi ngày, dư cuối kiếp ~4.800 / 4.400 / 1.700 cho người đọc 30 / 60 / 120
  phút/ngày. Lò đan (550 một kiếp) và tông môn đã tiêu phần còn lại.
- Chỉ Tụ Linh Trận làm nhanh nhịp cảnh giới. Ước tính: cấp 1 từ Trúc Cơ, cấp 2 từ Nguyên Anh, cấp 3
  từ Luyện Hư cho trung bình ~+3% linh khí cả kiếp, tức Phi Thăng sớm ~3%. Hộ Sơn và Thanh Tâm làm
  thua ít đi, nên thêm chút linh thạch và qua tâm ma kiếp sớm hơn một ít.
- **Mục tiêu**: người đọc 60 phút/ngày tới Phi Thăng không sớm hơn quá ~5% (hôm nay 2,8 tháng).
  `VanQuyenPace` thêm chính sách mua trận (Hộ Sơn 1, Tụ Linh 1, rồi lần lượt khi đủ linh thạch và còn
  giữ phần cho lò đan), `VQ_NO_FORMATION=1` để đo không có trận. Nếu nhanh quá thì giảm % của Tụ Linh
  Trận, không tăng giá (giá để đúng vai chỗ tiêu linh thạch).
- Đo thêm: linh thạch dư cuối kiếp với trận (mong ~0 đến vài trăm ở kiếp đầu), và số kiếp để mua đủ
  ba trận.

## 8. Ngoài phạm vi đợt này

- Tiền duy trì trận mỗi ngày: không làm (phạt người ít mở game). Câu 4 hỏi lại.
- Trận đánh nhau (bày trận trong trận đấu, phá trận của yêu vương): để Trấn Yêu Tháp (ý 6).
- Trận nhãn, linh thạch thượng phẩm làm trận nhãn, trận đồ rơi trong bí cảnh: không làm.
- Nhiệm vụ tông môn "bày trận": để sau.

## 9. Câu hỏi cho chủ sở hữu

1. **Số trận**: ba trận, thêm Thanh Tâm Trận (đề xuất), hay chỉ Tụ Linh và Hộ Sơn như ý ban đầu?
2. **Hiệu quả**: Tụ Linh +2/+3/+5%, Hộ Sơn −15/−25/−35% thương tích, Thanh Tâm như mục 2 (đề xuất)?
3. **Giá**: tổng ~8.450 linh thạch, chia theo cảnh giới như mục 3 (đề xuất), hay rẻ hơn để mua đủ trong
   một kiếp?
4. **Mua một lần** (đề xuất), hay thêm tiền duy trì mỗi ngày?
5. **Chuyển thế**: giữ cấp trận, chạy tới cấp cảnh giới cho phép (đề xuất), hay mất trận như linh
   khí?
6. **Hộ Sơn Trận che linh điền** từ cấp 2 (đề xuất), hay ngay từ cấp 1?
7. **Chỗ đặt**: dòng Trận pháp trong Bảo khố cạnh linh điền (đề xuất), hay một nút trên trang Động
   phủ (đúng chữ "trong động phủ" của ý ban đầu, tốn thêm một vùng chạm và phím)?

## 10. Trao đổi (2026-12-10)

- **Câu 6**: chủ sở hữu chọn **cấp 2 mới che** linh điền (như đề xuất).
- **Câu 4, tiền duy trì**: phần dư mỗi ngày hôm nay (dư cuối kiếp chia số ngày một kiếp) là ~29 / ~51 /
  ~36 linh thạch cho người đọc 30 / 60 / 120 phút. Người đọc 30 phút có biên mỏng nhất: kiếp dài
  (166 ngày) và thu mỗi ngày đều. Ví dụ duy trì cố định 2 / 5 / 10 mỗi trận mỗi ngày theo cấp (cả ba cấp
  3 là 30/ngày) ăn hết phần dư của họ, trong khi người đọc 60 phút còn dư. Nên nếu có duy trì thì tính
  **theo phần trăm linh thạch thu được** (mỗi cấp trận đang chạy giữ lại 2%, cả ba cấp 3 là 18%): mọi
  người trả cùng tỉ lệ, không bao giờ âm, ngày không mở game không mất gì, và chỗ tiêu không bao giờ hết
  (mua một lần thì sau 2-3 kiếp hết chỗ tiêu). Nếu có duy trì, giá bày trận giảm còn một nửa (~4.200).
  Chưa đo; chờ chủ chọn.
- **Câu 7, chỗ đặt** (ảnh simulator X3): Bảo khố đã có 11 dòng (thảo dược, linh điền, luyện đan, đan
  dược, pháp bảo, Phường thị), cuộn hai trang; thêm Trận pháp là 12. Động phủ là ảnh cảnh (~320 px)
  và thẻ đột phá, không có danh sách. Phương án dời: thu ảnh cảnh ~70 px, thêm dưới thẻ đột phá một
  hàng ba ô **Linh điền · Trận pháp · Luyện đan** (chạm; trên máy phím thì Xuống chuyển từ thẻ đột phá
  sang hàng ô). Bảo khố còn lại đồ vật (thảo dược, đan dược, pháp bảo, Phường thị). Chờ chủ chọn.
