---
title: Vạn Quyển Tông môn proposal
parent: Development
nav_order: 35
---

# Vạn Quyển: đề xuất Tông môn (2026-12-09)

Đề xuất chi tiết cho ý 5 trong [vanquyen-ideas.md](vanquyen-ideas.md) (Tông môn, Tàng Kinh Các, nhiệm
vụ và vật phẩm nhiệm vụ). **Chủ sở hữu duyệt 2026-12-09** với cả ba phương án đề xuất ở mục 8 (một
tông môn; giữ qua chuyển thế; nộp thêm tối đa 50 cống hiến mỗi tuần). **Cả ba đợt đã làm** (mục 9, 10
và 11).

## 1. Số đo kinh tế hiện tại

Đo bằng `VanQuyenPace --economy` (thêm 2026-12-09). Người chơi mô phỏng:

- vượt kiếp ngay khi được;
- đánh mọi yêu thú, mở mọi cơ duyên, đi hết bí cảnh (yêu vương sau cùng), dừng khi bị thương nặng;
- mua lò đan tốt hơn ngay khi đủ tiền, ngoài ra không mua gì.

Linh thạch thu được mỗi ngày (cả năm nguồn: yêu thú, trận bí cảnh, rương, yêu vương, cơ duyên):

| Giai đoạn | 30 phút/ngày | 60 phút/ngày | 120 phút/ngày |
|---|---|---|---|
| Luyện Khí - Kết Đan | ~20 | ~26 | ~30 |
| Nguyên Anh - Luyện Hư | ~100 | ~90 | ~65 |
| Hợp Thể - Độ Kiếp | ~240 | ~155 | ~200 |
| **Cả kiếp** | **22.100 / 165 ngày** | **8.300 / 87 ngày** | **4.400 / 45 ngày** |
| Còn dư cuối kiếp | 21.600 | 7.800 | 3.900 |

Rút ra:

- **Tiền đến theo số ngày chơi, không theo số phút đọc.** Ngày nào người chơi cũng dừng bí cảnh vì
  bị thương, không phải vì hết thể lực. Người đọc ít sống mỗi kiếp lâu hơn nên dư nhiều hơn.
- Chỗ tiêu duy nhất hiện nay là lò đan (550 cả đời), nên gần như toàn bộ là dư. Ước lượng tay trước
  đây (~250-400 mỗi ngày) là quá cao; thực tế ~100-250 mỗi ngày ở giữa và cuối kiếp.
- Vì vậy chỗ tiêu nên **tính theo tuần** (nhiệm vụ tuần), không theo phút đọc.

## 2. Gia nhập và chức vị

- **Một tông môn duy nhất**, Vạn Quyển Tông. Gia nhập ở Trúc Cơ (cùng lúc mở bí cảnh), một nút trên
  trang mới **Tông môn**. Năm tông môn theo hệ là phương án khác (câu hỏi 1, mục 8).
- **Điểm cống hiến** có hai số: số đang có (để đổi) và tổng đã nhận (để thăng chức).

| Chức vị | Điều kiện | Mở ra |
|---|---|---|
| Đệ tử ngoại môn | Gia nhập (Trúc Cơ) | Nhiệm vụ cấp 1, tầng 1 Tàng Kinh Các |
| Đệ tử nội môn | Kết Đan, tổng 300 cống hiến | Nhiệm vụ cấp 2, tầng 2 |
| Chân truyền | Hóa Thần, tổng 1.000 | Nhiệm vụ cấp 3, tầng 3 |
| Trưởng lão | Hợp Thể, tổng 2.500 | Nhiệm vụ cấp 4 (thưởng cống hiến cao nhất) |

- Cống hiến mỗi tuần khoảng 150, nên:
  - người đọc 60 phút lên nội môn sau ~2 tuần, chân truyền sau ~7 tuần;
  - trưởng lão thường tới ở kiếp thứ hai.
- **Chức vị, cống hiến và bí tịch đã học giữ qua chuyển thế** (câu hỏi 2): tông môn là phần thưởng
  cho người chơi lâu. Dùng được bí tịch hay không vẫn tùy linh căn, mà linh căn về 0 khi chuyển thế,
  đúng luật đã chốt.

## 3. Nhiệm vụ tuần

- Mỗi thứ Hai có **bảng 3 nhiệm vụ** mới, cấp theo chức vị. Làm xong trong tuần thì nhận cống hiến;
  hết tuần thì bảng mới, nhiệm vụ chưa xong mất (không phạt).
- Bảng luôn có **1 nhiệm vụ thu thập** và 2 nhiệm vụ rút từ các loại khác.

| Loại | Ví dụ (cấp 1 → cấp 4) | Cống hiến |
|---|---|---|
| Đọc theo hệ | đọc 60 → 180 phút sách hệ Hỏa | 40 → 80 |
| Chiến | thắng 3 → 10 trận | 40 → 80 |
| Luyện đan | luyện thành 2 → 6 viên | 40 → 80 |
| Bí cảnh | mở 3 → 8 rương, hoặc hạ 1 yêu vương (cấp 3+) | 40 → 80 |
| Thu thập | nộp vật phẩm (bảng mục 4) | 60 → 120 |

- Nhiệm vụ đọc vẫn là trung tâm: hệ được chọn theo tiết khí khi đã có ý 10, còn trước đó thì ngẫu
  nhiên.
- Màn hình Hôm nay báo khi có bảng mới và khi xong nhiệm vụ.

## 4. Vật phẩm nhiệm vụ

**Ba loại, ba phẩm**, chỉ để nộp nhiệm vụ: không đổi ra linh khí, linh căn hay đan dược.

| Loại | Rơi ở | Hạ phẩm | Trung phẩm | Thượng phẩm |
|---|---|---|---|---|
| Khoáng thạch | rương bí cảnh | 40% | 10% | 3% (từ Nguyên Anh) |
| Yêu cốt | thắng yêu thú (đọc sách và bí cảnh) | 20% | 5% | 1% (từ Nguyên Anh) |
| Linh mộc | ô thảo dược bí cảnh | 30% | 8% | 2% (từ Nguyên Anh) |

**Giá ở Phường thị** (chỉ hiện khi đã vào tông môn), cùng giá cho cả ba loại:

| Hạ | Trung | Thượng |
|---|---|---|
| 30 | 120 | 400 |

**Nhiệm vụ thu thập theo cấp**, và so với thu nhập tuần của người đọc 60 phút:

| Cấp | Đòi (ví dụ) | Mua hết | Thu nhập tuần |
|---|---|---|---|
| 1 | 3 hạ phẩm | 90 | ~180 |
| 2 | 2 trung + 2 hạ phẩm | 300 | ~500-650 |
| 3 | 2 thượng phẩm | 800 | ~650-1.100 |
| 4 | 3 thượng phẩm | 1.200 | ~1.100-1.300 |

- Người chỉ nhặt đồ rơi làm xong khoảng một nửa số nhiệm vụ thu thập; muốn làm hết thì mua, hút
  **khoảng 50-90% thu nhập**. Tỉ lệ này sẽ đo lại bằng `--economy` khi có vật phẩm.
- Người đọc 30 phút vẫn còn dư (thu ~1.600 mỗi tuần cuối kiếp). Câu hỏi 3 bàn về chỗ tiêu thêm.

## 5. Tàng Kinh Các và bí tịch

- **15 bí tịch:** mỗi hệ ba tầng. Đổi bằng cống hiến (không bán, không đổi linh thạch).
- Dùng được khi linh căn của hệ đạt mức.
- Linh căn là linh khí đọc theo hệ (`rootLinhKhi`). Hệ của sách lấy theo hash nên mỗi hệ được khoảng
  1/5 tổng linh khí; mức dưới đây đặt theo đó.

| Tầng | Chức vị | Cống hiến | Linh căn của hệ | Tới vào khoảng |
|---|---|---|---|---|
| 1 | Ngoại môn | 150 | 2.000 | Kết Đan |
| 2 | Nội môn | 400 | 8.000 | Hóa Thần |
| 3 | Chân truyền | 900 | 20.000 | Đại Thừa |

Học hết 15 bí tịch tốn 7.250 cống hiến, khoảng 48 tuần: đây là mục tiêu qua nhiều kiếp.

**Hiệu ứng (nháp):** tầng 1 của mỗi hệ là **một chiêu mới** của hệ đó trong trận. Tầng 2 và 3 là
hiệu ứng thụ động cho một hệ thống có sẵn:

| Hệ | Tầng 2 | Tầng 3 |
|---|---|---|
| Kim | rương bí cảnh hiện qua sương mù cạnh ô đứng | rương cho thêm một vật phẩm nhiệm vụ |
| Mộc | luyện đan +5% thành công (tối đa 95%) | thêm 5% nữa |
| Thủy | vết thương lành nhanh gấp rưỡi | sau trận thắng hồi 10% máu |
| Hỏa | hợp kích sẵn sớm hơn một lượt | chiêu Hỏa +10% sát thương |
| Thổ | thể lực tối đa +30 | mỗi bước bí cảnh có 25% không tốn thể lực |

Màn hình hiện bí tịch đang tắt (mờ) kèm linh căn còn thiếu.

## 6. Luật linh căn cho công pháp

Đã ghi trong ý 5; đổi luật hiện có nên làm ở **đợt riêng, sau cùng**:

- Chiêu trong trận lấy từ công pháp chỉ dùng khi linh căn của hệ đạt mức. Mức tăng theo tầng công
  pháp: tầng 1-3 không cần, tầng 4-6 cần 2.000, tầng 7-9 cần 8.000 (đã hạ còn 1.500 và 6.000, xem
  mục 11).
- Linh khí đã nhận không bị thu hồi. Luôn có chiêu cơ bản không cần linh căn.

## 7. Làm theo đợt

1. **Tông môn, nhiệm vụ tuần, vật phẩm nhiệm vụ, Phường thị.** Trang Tông môn mới; save v12 (khoảng
   60 byte); đo lại kinh tế.
2. **Tàng Kinh Các và bí tịch.** 5 chiêu mới, 10 hiệu ứng thụ động.
3. **Luật linh căn cho công pháp.**

Mỗi đợt có test, chạy thử trên simulator rồi commit riêng.

- **Flash:** X3 đang dùng 95,6% (~290 KB còn trống). Ước lượng đợt 1 và 2 chiếm 15-25 KB, vẫn vừa.
  Sẽ đo sau mỗi đợt.
- **Ảnh:** đã có prompt nháp trong [vanquyen-art-todo.md](vanquyen-art-todo.md) (mục 4-7: tông môn,
  Tàng Kinh Các, bí tịch, vật phẩm nhiệm vụ). Game chạy được khi chưa có ảnh.

## 8. Câu hỏi cho chủ sở hữu

1. **Một tông môn** (Vạn Quyển Tông, đủ năm hệ) hay **chọn một trong năm tông môn theo hệ** (tông
   môn hệ nào thì bí tịch hệ đó rẻ hơn, nhiệm vụ đọc hay ra hệ đó)? Đề xuất: một tông môn, đơn giản
   hơn và hợp với việc hệ của sách là ngẫu nhiên.
2. **Chức vị, cống hiến và bí tịch giữ qua chuyển thế?** Đề xuất: giữ.
3. **Cho nộp thêm vật phẩm nhiệm vụ đổi cống hiến?** Đây là chỗ hút tiền dư không đáy cho người đọc
   ít. Nhưng nó cho đổi gián tiếp linh thạch ra bí tịch, nên nếu làm thì giới hạn (ví dụ tối đa 50
   cống hiến mỗi tuần). Đề xuất: có, giới hạn 50 mỗi tuần.

## 9. Đợt 1 đã làm (2026-12-09)

- Code: `lib/VanQuyen/VanQuyenSect.{h,cpp}`; móc vào `creditMinutes` (nhiệm vụ đọc), `craftPill`,
  `finishBattle` (thắng trận, yêu cốt), `openChest` (rương, khoáng thạch), ô thảo dược (linh mộc), yêu
  vương, `breakthrough` (thăng chức). Save v12 (+48 byte). Trang Tông môn và danh sách Nộp thêm trong
  `VanQuyenActivity`; hàng vật phẩm ở Phường thị; "tông môn có tin mới" trên thẻ Hôm nay.
- Khác đề xuất: nhiệm vụ thu thập cấp 2 là **3 trung phẩm** (một loại, 360 linh thạch nếu mua hết)
  thay cho "2 trung + 2 hạ", vì mỗi nhiệm vụ chỉ đòi một loại vật phẩm.
- Ảnh vật phẩm: code tìm `khoang-thach-1-icon` .. `linh-moc-3-icon` (theo tên tách trong
  [vanquyen-art-todo.md](vanquyen-art-todo.md) mục 7); chưa có ảnh thì hàng không có icon.

**Đo lại** (`VanQuyenPace --economy`; người chơi làm hết bảng, thiếu vật phẩm thì mua, nộp thêm đồ
rơi):

| Đọc mỗi ngày | Dư cuối kiếp, trước | Dư cuối kiếp, sau | Chức vị cuối kiếp 1 | Tổng cống hiến |
|---|---|---|---|---|
| 30 phút | 21.600 | 6.800 | Trưởng lão | 4.600 |
| 60 phút | 7.800 | 1.100 | Chân truyền | 1.700 |
| 120 phút | 3.900 | 3.100 | Chân truyền | 1.000 |

- Tông môn hút khoảng 70% thu nhập của người đọc 30 và 60 phút, đúng mục tiêu 50-90%. Người đọc 120
  phút một kiếp chỉ ~6 tuần nên ít tuần nhiệm vụ hơn.
- Cống hiến mỗi tuần 70-200, tùy chức vị.
- Mua thêm Hạ phẩm để nộp (khi dư trên 500 linh thạch) gần như không đổi kết quả: giới hạn 50 mỗi
  tuần nhỏ so với nhiệm vụ.
- Người mô phỏng mua lò đan chậm hơn một cảnh giới vì tiền đi vào nhiệm vụ trước; người chơi thật tự
  chọn.

## 10. Đợt 2 đã làm (2026-12-09)

- Code: `VanQuyenSect` (bảng bí tịch, `learnBiTich`, `biTichActive`), hiệu ứng móc vào `loadMoves` và
  `playTurn` (chiêu, hợp kích, Hỏa), `finishBattle` (Thủy 3), `heal` (Thủy 2), `pillSuccessPercent`
  (Mộc), `theLucMax` (Thổ 2), `stepBiCanh` (Thổ 3), `tileVisible` và `openChest` (Kim). Save v13 (+2
  byte). Danh sách Tàng Kinh Các dưới trang Tông môn.
- **Chủ sở hữu chọn (2026-12-09):** chiêu tầng 1 **thay chỗ Quyền cước** (vẫn 5 dòng chiêu), tự chọn
  hệ khắc yêu thú, nếu không thì hệ có linh căn mạnh nhất.
- Khác đề xuất:
  - Uy lực chiêu bí tịch là **60** (đề xuất 80), vì khi khắc hệ nó gây gấp đôi (120). Đo trung bình
    40 lần chạy, uy lực 60 hay 80 gần như không đổi thu nhập.
  - Chiêu bí tịch không thay Quyền cước khi hệ của nó bị yêu thú khắc (nó sẽ yếu hơn Quyền cước).
  - Kim tầng 2: rương hiện qua sương mù trong vòng 2 bước từ chỗ đứng (ô cạnh chỗ đã đi vốn đã hiện).
  - Kim tầng 3: rương không rơi vật phẩm nào thì cho một khoáng thạch Hạ phẩm (thay vì "thêm một").
  - Không bắt học theo thứ tự tầng.

**Đo** (`VanQuyenPace --economy`, trung bình 40 lần chạy `VQ_SEED=1..40`; người chơi học bí tịch ngay
khi đủ cống hiến, tầng thấp trước, hệ có linh căn mạnh nhất trước):

| Đọc mỗi ngày | Thu/ngày, chưa có bí tịch | Thu/ngày, có bí tịch | Dư cuối kiếp, chưa có | Dư cuối kiếp, có |
|---|---|---|---|---|
| 30 phút (166 ngày) | 115 | 159 (+38%) | 5.100 | 11.500 |
| 60 phút (86 ngày) | 103 | 113 (+10%) | 3.000 | 3.700 |
| 120 phút (47 ngày) | 78 | 82 (+5%) | 1.600 | 1.700 |

- Kiếp 1, người đọc 30 phút học được khoảng 11 bí tịch, 60 phút khoảng 7-8, 120 phút khoảng 5.
- Bí tịch làm người chơi mạnh hơn nên thu nhập tăng, nhiều nhất với người có kiếp dài (hồi thương,
  thể lực, rương cộng dồn). Từng hiệu ứng riêng lẻ đổi ít; mức tăng đến từ cộng dồn.
- Tông môn vẫn hút khoảng 55-65% thu nhập; người đọc 30 phút dư nhiều hơn trước. Nếu cần chỗ tiêu
  thêm, xem câu hỏi 3 (mục 8) hoặc các ý sau.

## 11. Đợt 3 đã làm (2026-12-09)

- **Chủ sở hữu chọn (2026-12-09): khóa hẳn.** Công pháp chưa đủ linh căn không ra chiêu; bốn ô chiêu
  lấy các công pháp tầng cao nhất *đã đủ* linh căn, nên sách tầng thấp hơn có thể thế chỗ. Quyền cước
  luôn còn. Không có phương án "hạ tầng tạm".
- Code: `congPhapRootNeed`, `congPhapMoveReady` (VanQuyenGame), bộ lọc trong `loadMoves`. Động phủ ghi
  "Chiêu khóa: cần linh căn <hệ> có/cần" dưới dòng công pháp khi chiêu của sách đọc gần nhất bị khóa.
  Không đổi save.
- Ảnh cảnh: trang Tông môn gọi `tong-mon-nho1b`, Tàng Kinh Các gọi `tang-kinh-cac-nho1b` (128 px trên
  đầu danh sách, như lò đan); dòng Tàng Kinh Các dùng `tang-kinh-cac-icon`.

**Đo** (như mục 10, trung bình 40 lần chạy, có bí tịch):

| Mức linh căn (tầng 4-6 / 7-9) | 30 phút: thu/ngày, dư | 60 phút | 120 phút |
|---|---|---|---|
| Chưa có luật | 159, 11.500 | 113, 3.700 | 82, 1.700 |
| 2.000 / 8.000 (đề xuất) | 70, 3.600 | 83, 2.700 | 62, 1.400 |
| **1.500 / 6.000 (đang dùng)** | **93, 4.800** | **118, 4.400** | **80, 1.700** |
| 1.000 / 4.000 | như chưa có luật (không khóa lần nào) | | |

- Mức 2.000/8.000 của đề xuất làm thu nhập giảm mạnh: người đọc 30 phút còn 44%, 60 phút 73%, 120
  phút 76%. Người chơi đọc sách nhiều hệ nên linh căn từng hệ lên chậm, và chiêu tầng cao bị khóa lâu
  hơn; thua trận nhiều hơn nên ít linh thạch hơn. Thời gian một kiếp gần như không đổi (166 → 170 ngày
  với 30 phút, 47 → 53 với 120 phút).
- **Chủ sở hữu chọn (2026-12-10): hạ xuống 1.500/6.000.** Người đọc 60 và 120 phút gần như không bị
  ảnh hưởng; người đọc 30 phút vẫn giảm khoảng 40% thu nhập (linh căn từng hệ lên chậm nhất).
