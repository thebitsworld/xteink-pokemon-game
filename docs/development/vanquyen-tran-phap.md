# Vạn Quyển: trận pháp (đã làm)

Đề xuất chi tiết cho ý 9 trong [vanquyen-ideas.md](vanquyen-ideas.md), ngày 2026-12-10. Phần đã
chốt (2026-12-09): bày trận trong động phủ, Tụ Linh Trận (+linh khí), Hộ Sơn Trận (giảm thương tích),
mua hoặc nâng cấp bằng linh thạch, thêm chỗ tiêu linh thạch ngoài lò đan. Linh điền (ý 8) đã hứa Hộ
Sơn Trận che cả linh điền. Phần dưới là luật, con số, màn hình và save. **Đã duyệt hết theo đề xuất và
đã làm (2026-12-10): chỗ làm khác đề xuất ở mục 11.**

## 1. Tóm tắt

- Từ **Trúc Cơ**, động phủ có **trận pháp**: ba trận, mỗi trận ba cấp, bày và nâng cấp bằng **linh
  thạch**. Trận đang chạy **giữ lại một phần linh thạch thu được** (2% mỗi cấp, chủ sở hữu chọn
  2026-12-10).
- **Tụ Linh Trận**: thêm một ít linh khí khi đọc. **Hộ Sơn Trận**: bớt thương tích trong trận đấu, từ
  cấp 2 che linh điền khỏi ngày xấu. **Thanh Tâm Trận** (trận thứ ba, đề xuất mới): tâm ma kiếp nhẹ
  hơn, đạo tâm ít bị trừ khi bỏ ngày.
- Mục đích: chỗ tiêu linh thạch lâu dài, không chỉ lò đan: giá bày trận một lần, rồi phần trăm giữ
  lại mỗi khi nhận linh thạch, ở mọi kiếp (trận **giữ qua chuyển thế**).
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
- **Thanh Tâm Trận** hạ sức mạnh của tâm ma (125% chỉ số của người tu luyện ở đạo tâm 0, 110% ở đạo tâm
  100, từ PLAN 141) thêm 5 / 10 / 15 điểm. Từ cấp 2, ngày bỏ lỡ chỉ trừ một nửa đạo tâm. Đây là trận thứ ba đề xuất thêm (câu 1): nó cho
  người ít đọc một chỗ tiêu linh thạch có ích mà không thêm linh khí.

## 3. Giá và mốc mở

| Trận | Cấp 1 | Cấp 2 | Cấp 3 | Tổng |
|---|---|---|---|---|
| Tụ Linh Trận | 150 (Trúc Cơ) | 450 (Nguyên Anh) | 1.000 (Luyện Hư) | 1.600 |
| Hộ Sơn Trận | 100 (Trúc Cơ) | 350 (Kết Đan) | 900 (Hóa Thần) | 1.350 |
| Thanh Tâm Trận | 125 (Kết Đan) | 400 (Hóa Thần) | 750 (Hợp Thể) | 1.275 |
| **Cả ba** | | | | **4.225** |

**Duy trì** (chủ sở hữu chọn 2026-12-10, thay "mua một lần"): mỗi cấp trận **đang chạy** giữ lại **2%**
mỗi lần nhận linh thạch (thắng trận, rương, cơ duyên, mọi nguồn), làm tròn xuống. Cả ba trận cấp 3 là
18%. Không trừ khi không nhận gì, nên không bao giờ âm và ngày không mở game không mất gì. Cấp bị chặn
theo cảnh giới sau chuyển thế (mục 4) không tính. Không có nút tắt trận (câu hỏi thêm, mục 9).

- Phải đủ cảnh giới mới bày hoặc nâng cấp; nâng cấp lần lượt (cấp 1 rồi mới tới cấp 2).
- Không tháo trận, không hoàn linh thạch.
- So với phần dư một kiếp (có bí tịch và luật linh căn, mục 7): người đọc 30 phút dư ~4.800, 60 phút
  ~4.400, 120 phút ~1.700. Người đọc 30 và 60 phút bày đủ trong kiếp đầu (phần duy trì trừ bớt), người
  đọc 120 phút cần hai kiếp. Đo lại bằng `VanQuyenPace --economy` khi làm.

## 4. Chuyển thế

- Cấp trận **giữ qua chuyển thế** (như cấp tông môn và ô linh điền), nên linh thạch dư kiếp trước vẫn
  có chỗ dùng ở kiếp sau.
- Nhưng ở kiếp mới, trận chỉ chạy tới cấp mà cảnh giới hiện tại cho phép: Tụ Linh Trận cấp 3 chỉ chạy
  lại từ Luyện Hư. Như vậy các kiếp sau không nhanh thêm ở những cảnh giới đầu (đã có
  `LIFE_SPEEDUP_PERCENT` lo việc đó), và màn hình ghi "cấp 3 (đang chạy cấp 1, cấp 2 từ Nguyên Anh)".

## 5. Màn hình

- **Động phủ** (chủ sở hữu chọn 2026-12-10): ảnh cảnh thu lại ~70 px; dưới thẻ đột phá một hàng ba ô
  **Linh điền · Trận pháp · Luyện đan**, mỗi ô một biểu tượng, tên và một dòng ngắn ("1 cây chín",
  "Tụ Linh 2", "85%"). Chạm để mở; trên máy phím, Xuống chuyển từ thẻ đột phá sang hàng ô, Trái/Phải
  chọn ô (khi đang ở hàng ô Trái/Phải không đổi trang), Lên quay lại thẻ. Ô cần chăm (cây chín, héo,
  ngày xấu) có dấu chú ý, và dấu chú ý của tab chuyển từ Bảo khố sang Động phủ.
- Linh điền và Luyện đan **dời khỏi Bảo khố** (cùng các trang con: ô đất, danh sách luyện đan, lò đan).
  Bảo khố còn đồ vật: thảo dược, đan dược, pháp bảo, Phường thị. Back từ trang con về Động phủ.
- Các dạng khác của Động phủ (tâm ma kiếp, chuyển thế, chưa có cảnh) và màn hình Plus phải sắp lại; ô
  chưa mở (linh điền trước Trúc Cơ) ghi cảnh giới cần. Không thêm trang tab.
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
  (`FormationMain`, `FormationOne`) như `FieldMain`/`FieldPlot`. Trang Động phủ có vùng chọn mới (thẻ
  đột phá, ba ô) với focus phím, mở các view con của Linh điền, Trận pháp, Luyện đan; các view đó
  rời trang Bảo khố, `parentView` về Động phủ. Phần trăm duy trì trừ ở một chỗ: hàm cộng linh thạch
  (`addLinhThach` mới, thay 5 chỗ `linhThach +=` hôm nay), để mọi nguồn đều chịu.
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

- Duy trì cố định mỗi ngày: không làm (phạt người đọc 30 phút nặng nhất, mục 10).
- Trận đánh nhau (bày trận trong trận đấu, phá trận của yêu vương): để Trấn Yêu Tháp (ý 6).
- Trận nhãn, linh thạch thượng phẩm làm trận nhãn, trận đồ rơi trong bí cảnh: không làm.
- Nhiệm vụ tông môn "bày trận": để sau.

## 9. Câu hỏi cho chủ sở hữu

1. **Số trận**: ba trận, thêm Thanh Tâm Trận (đề xuất), hay chỉ Tụ Linh và Hộ Sơn như ý ban đầu?
2. **Hiệu quả**: Tụ Linh +2/+3/+5%, Hộ Sơn −15/−25/−35% thương tích, Thanh Tâm như mục 2 (đề xuất)?
3. **Giá**: tổng ~4.225 linh thạch (sau khi chọn duy trì), chia theo cảnh giới như mục 3 (đề xuất), hay rẻ hơn để mua đủ trong
   một kiếp?
4. **Mua một lần** (đề xuất), hay thêm tiền duy trì mỗi ngày?
5. **Chuyển thế**: giữ cấp trận, chạy tới cấp cảnh giới cho phép (đề xuất), hay mất trận như linh
   khí?
6. **Hộ Sơn Trận che linh điền** từ cấp 2 (đề xuất), hay ngay từ cấp 1?
7. **Chỗ đặt**: dòng Trận pháp trong Bảo khố cạnh linh điền (đề xuất), hay một nút trên trang Động
   phủ (đúng chữ "trong động phủ" của ý ban đầu, tốn thêm một vùng chạm và phím)?
8. **Tắt trận** (sau khi chọn duy trì): không có nút tắt, trận đã bày luôn chạy và luôn giữ phần trăm
   (đề xuất, đơn giản), hay cho tắt từng trận để thôi trả?

## 10. Trao đổi (2026-12-10)

- **Đã chốt**: câu 4 **duy trì theo phần trăm** (mục 3), câu 6 **cấp 2 mới che** linh điền, câu 7
  **dời Linh điền, Trận pháp, Luyện đan ra Động phủ** (mục 5). Còn chờ: câu 1, 2, 3, 5 và câu 8.
- **Câu 4, tiền duy trì**: phần dư mỗi ngày hôm nay (dư cuối kiếp chia số ngày một kiếp) là ~29 / ~51 /
  ~36 linh thạch cho người đọc 30 / 60 / 120 phút. Người đọc 30 phút có biên mỏng nhất: kiếp dài
  (166 ngày) và thu mỗi ngày đều. Ví dụ duy trì cố định 2 / 5 / 10 mỗi trận mỗi ngày theo cấp (cả ba cấp
  3 là 30/ngày) ăn hết phần dư của họ, trong khi người đọc 60 phút còn dư. Nên nếu có duy trì thì tính
  **theo phần trăm linh thạch thu được** (mỗi cấp trận đang chạy giữ lại 2%, cả ba cấp 3 là 18%): mọi
  người trả cùng tỉ lệ, không bao giờ âm, ngày không mở game không mất gì, và chỗ tiêu không bao giờ hết
  (mua một lần thì sau 2-3 kiếp hết chỗ tiêu). Nếu có duy trì, giá bày trận giảm còn một nửa (~4.200).
  Chưa đo. **Chủ chọn phần trăm.**
- **Câu 7, chỗ đặt** (ảnh simulator X3): Bảo khố đã có 11 dòng (thảo dược, linh điền, luyện đan, đan
  dược, pháp bảo, Phường thị), cuộn hai trang; thêm Trận pháp là 12. Động phủ là ảnh cảnh (~320 px)
  và thẻ đột phá, không có danh sách. Phương án dời: thu ảnh cảnh ~70 px, thêm dưới thẻ đột phá một
  hàng ba ô **Linh điền · Trận pháp · Luyện đan** (chạm; trên máy phím thì Xuống chuyển từ thẻ đột phá
  sang hàng ô). Bảo khố còn lại đồ vật (thảo dược, đan dược, pháp bảo, Phường thị). **Chủ chọn dời.**

## 11. Đã làm (2026-12-10)

Chủ sở hữu duyệt hết theo đề xuất (câu 1 ba trận, 2 hiệu quả, 3 giá ~4.225, 5 giữ cấp qua chuyển thế,
8 không có nút tắt) cùng các câu đã chốt ở mục 10. Code: `lib/VanQuyen/VanQuyenFormation.*`, save v15
(+3 byte, v14 vẫn đọc được), host test `VanQuyenFormation.*` (7 test). Khác với đề xuất:

- **Hộ Sơn Trận chỉ giảm 5 / 8 / 10%** thương tích (đề xuất 15 / 25 / 35%). Đo kinh tế (VanQuyenPace,
  40 seed, mua dần Hộ Sơn → Tụ Linh → Thanh Tâm): ở 15/25/35 riêng Hộ Sơn đã nâng linh thạch thu mỗi
  ngày của người đọc 60 phút từ 108 lên 188 (+74%, thắng nhiều trận hơn), quá mạnh so với giá. Ở 5/8/10
  cả ba trận cho 146 / 122 / 80 linh thạch một ngày (30 / 60 / 120 phút; không trận: 164 / 108 / 77),
  còn giữ cuối kiếp 6.133 / 1.705 / 144 (không trận: 12.746 / 3.361 / 1.450): trận vừa là chỗ tiêu,
  vừa không làm người đọc ít nghèo đi. Nhịp tu luyện (mọi cấp cho không, trường hợp nhanh nhất): chỉ
  hồ sơ D nhanh hơn, 2,8 → 2,7 tháng (−3%).
- **Tiền duy trì** lấy ở một chỗ, `addLinhThach()`: mọi linh thạch nhận được (thắng trận, rương bí
  cảnh, yêu vương, cơ duyên) giữ lại 2% mỗi cấp trận đang chạy.
- **Động phủ**: ba ô Linh điền · Trận pháp · Luyện đan dưới thẻ đột phá (ảnh cảnh nhỏ lại). Trên máy
  phím, Lên/Xuống chọn ô (Trái/Phải vẫn đổi trang), Chọn mở ô; Quay lại từ trang của ô về Động phủ.
  Bảo khố bỏ hai dòng Linh điền, Luyện đan. Lò đan vẫn bán ở Phường thị như cũ.
- Tiện thể sửa: các trang linh điền chưa có tiêu đề (lỗi từ đợt linh điền).
- Ảnh: ba biểu tượng `tran-tu-linh-icon`, `tran-ho-son-icon`, `tran-thanh-tam-icon` và cảnh
  `tran-phap-nho1b` (prompt ở [vanquyen-art-todo.md](vanquyen-art-todo.md) mục 11); thiếu ảnh thì
  màn hình vẫn chạy như các vật phẩm khác.
- Flash: X3 96,3%, Plus 93,8%. Đã xem trên simulator X3 và X4 Pro; chưa thử trên máy thật.
