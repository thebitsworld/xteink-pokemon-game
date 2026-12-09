# Vạn Quyển: tiết khí và lễ Tết (đã làm)

Đề xuất chi tiết cho ý 10 trong [vanquyen-ideas.md](vanquyen-ideas.md), ngày 2026-12-10. Hệ của mùa
đã được chủ sở hữu chốt (2026-12-09); phần dưới là luật, con số và màn hình. **Đã duyệt 2026-12-10**
với các câu trả lời ở mục 8.

## 1. Tóm tắt

- Năm chia theo 24 tiết khí, mỗi khoảng thuộc một hệ. Đọc sách **cùng hệ với mùa** được thêm linh khí.
- Ngày **giao tiết** (ngày đầu của mỗi tiết khí) có cơ duyên lớn.
- **Tết** (mùng 1-3 tháng Giêng) và **Trung thu** (rằm tháng Tám) là hai lễ có thưởng riêng.
- Không cần mạng, không đổi save, ít tốn flash. Linh điền (ý 8, làm sau) sẽ dùng chung hệ của mùa.

## 2. Tính tiết khí

Lịch âm của Desk (`lib/Desk/Lunar.cpp`) đã tính kinh độ mặt trời để xếp tháng nhuận; mình thêm một
hàm trả kinh độ theo độ. Tiết khí = kinh độ chia 15°, tính theo giờ địa phương như ngày rằm. Chạy
offline, đúng mọi năm, không cần bảng. Ngày của một tiết khí là ngày mặt trời qua mốc, nên lấy
kinh độ lúc cuối ngày (lấy lúc 0 giờ như hàm cũ thì trễ một ngày; đã thử với năm 2027).

| Kinh độ | Tiết khí | Khoảng ngày | | Kinh độ | Tiết khí | Khoảng ngày |
|---|---|---|---|---|---|---|
| 315° | Lập xuân | 4/2 | | 135° | Lập thu | 7/8 |
| 330° | Vũ thủy | 19/2 | | 150° | Xử thử | 23/8 |
| 345° | Kinh trập | 5/3 | | 165° | Bạch lộ | 7/9 |
| 0° | Xuân phân | 20/3 | | 180° | Thu phân | 23/9 |
| 15° | Thanh minh | 5/4 | | 195° | Hàn lộ | 8/10 |
| 30° | Cốc vũ | 20/4 | | 210° | Sương giáng | 23/10 |
| 45° | Lập hạ | 5/5 | | 225° | Lập đông | 7/11 |
| 60° | Tiểu mãn | 21/5 | | 240° | Tiểu tuyết | 22/11 |
| 75° | Mang chủng | 5/6 | | 255° | Đại tuyết | 7/12 |
| 90° | Hạ chí | 21/6 | | 270° | Đông chí | 21/12 |
| 105° | Tiểu thử | 7/7 | | 285° | Tiểu hàn | 5/1 |
| 120° | Đại thử | 23/7 | | 300° | Đại hàn | 20/1 |

## 3. Hệ của mùa

Như đã chốt: Xuân Mộc, Hạ Hỏa, Thu Kim, Đông Thủy; **tứ quý** Thổ là 18 ngày cuối mỗi mùa. Cụ thể:
khi kinh độ mặt trời còn dưới 18° trước một tiết "Lập" (khoảng 18 ngày, vì mặt trời đi gần 1° mỗi ngày).

| Hệ | Khi nào (khoảng) | Số ngày một năm |
|---|---|---|
| Mộc | 4/2 → 16/4 | ~72 |
| Thổ | 17/4 → 4/5, 20/7 → 6/8, 20/10 → 6/11, 17/1 → 3/2 | ~73 (4 lần) |
| Hỏa | 5/5 → 19/7 | ~76 |
| Kim | 7/8 → 19/10 | ~74 |
| Thủy | 7/11 → 16/1 | ~71 |

Năm hệ gần bằng nhau (~73 ngày), nên không hệ nào thiệt. Hôm nay (10/12/2026) là Đại tuyết, mùa Thủy.

## 4. Hiệu ứng

| Gì | Luật | Ghi chú |
|---|---|---|
| **Sách cùng hệ mùa** | linh khí **+20%** (cả linh căn của hệ đó), nhân thêm với rằm/mùng một | Người đọc đủ năm hệ đều nhau được thêm ~4% cả năm; đọc theo mùa được thêm nhiều hơn |
| **Ngày giao tiết** | cơ duyên hôm đó là **cơ duyên lớn** (như ngày thứ 7 của chuỗi đọc) | 24 ngày một năm; vẫn cần đọc trong ngày như cơ duyên thường |
| **Tết**, mùng 1-3 tháng Giêng | linh khí ×1,5 cả ba ngày (hôm nay chỉ mùng 1); cơ duyên lớn mỗi ngày | Tết 2027 là 6/2 |
| **Trung thu**, rằm tháng Tám | linh khí **×2** thay ×1,5; cơ duyên lớn | Trung thu 2027 là 15/9 |

- Sách bị mùa khắc **không bị phạt**: đọc sách không bao giờ bị thiệt (xem câu hỏi 2).
- Không đổi yêu thú, lò đan hay bí cảnh trong đợt này.
- Linh điền (ý 8) khi làm sẽ dùng chung `seasonElement()`: thời tiết sinh, cùng hệ, hay khắc cây.

## 5. Màn hình

- **Động phủ**, chỗ đang ghi "Rằm: linh khí x1,5 hôm nay": thêm một dòng mùa, ví dụ
  "Đại tuyết · mùa Thủy: sách hệ Thủy +20% linh khí". Ngày giao tiết thêm "giao tiết: cơ duyên lớn".
- Ngày lễ: dòng lễ thay dòng rằm, ví dụ "Tết Nguyên Đán: linh khí x1,5, cơ duyên lớn" hoặc
  "Trung thu: linh khí x2 hôm nay".
- Trang Tu luyện: ô linh khí ghi "+20% · mùa Thủy" khi sách đang đọc cùng hệ mùa (như ô rằm hiện có).
- Tên 24 tiết khí bằng tiếng Việt và tiếng Anh (tiếng Anh: "Start of Spring", "Rain Water", ...).

## 6. Code, save, flash

- `lib/Desk/Lunar`: hàm kinh độ mặt trời theo độ; `solarTermOf(ngày)` (0-23); `isTet`, `isMidAutumn`
  dùng lịch âm sẵn có.
- `VanQuyenService`: tính phần trăm thưởng (mùa × rằm/lễ) như `lunarBonusPercent` hôm nay, và báo
  ngày lễ/giao tiết cho cơ duyên. Thư viện game không cần biết lịch: nhận phần trăm và cờ "cơ duyên lớn".
- Mùa chỉ thưởng khi hệ của sách trùng mùa, nên phần trăm cần biết hệ sách: tính trong service, nơi
  đã biết sách đang đọc.
- **Save không đổi** (v13). Flash ước ~1-2 KB (tên tiết khí hai thứ tiếng, vài hàm).
- Test: tiết khí và mùa tại các mốc (Lập xuân, Đông chí, ngày đầu tứ quý), Tết/Trung thu 2027,
  thưởng nhân đúng với rằm. `VanQuyenPace` thêm mùa theo ngày thật để đo lại kinh tế.

## 7. Câu hỏi cho chủ sở hữu

1. **Mức thưởng mùa**: +20% (đề xuất), hay mạnh hơn (+30%, +50%) để người chơi thật sự đọc theo mùa?
2. **Mùa khắc sách**: không phạt (đề xuất), hay giảm nhẹ (ví dụ −10%)?
3. **Yêu thú theo mùa**: thêm luật yêu thú hệ của mùa gặp nhiều hơn? Đề xuất: để sau.
4. **Các lễ khác** (Rằm tháng Giêng, Đoan ngọ, Vu Lan) có thưởng không? Đề xuất: chỉ Tết và Trung thu,
   các ngày rằm đó vẫn ×1,5 như mọi rằm.

## 8. Chủ sở hữu trả lời (2026-12-10)

1. **+20%**, như đề xuất.
2. **Không phạt, không giảm**: sách bị mùa khắc vẫn như thường.
3. **Làm luôn yêu thú theo mùa**: 30% số lần gặp là yêu thú hệ của mùa, 70% vẫn theo hệ của sách.
4. **Thêm các ngày lễ**, mỗi lễ một thưởng riêng (cùng Tết và Trung thu ở mục 4):

| Lễ (âm lịch) | Thưởng trong ngày |
|---|---|
| Rằm tháng Giêng (Nguyên tiêu) | linh khí ×2, cơ duyên lớn |
| Giỗ Tổ (10/3) | cơ duyên lớn |
| Đoan ngọ (5/5) | thắng yêu thú được gấp đôi linh thạch |
| Vu Lan (rằm tháng Bảy) | đọc trong ngày được đạo tâm +10 |
| Ông Táo (23 tháng Chạp) | luyện đan +10% thành công |

Tháng nhuận không tính là ngày lễ. Vẫn không đổi save.

## 9. Đã làm (2026-12-10)

- `lib/Desk/Lunar`: `sunLongitudeAtDayEnd`, `solarTermOf` (test với các mốc 2026-2027: Lập xuân 4/2,
  Xuân phân 21/3, Hạ chí 21/6, Thu phân 23/9, Đông chí 22/12).
- Thư viện game: `seasonElement`, `festivalOf`, `lunarDatePercent`, `State::today` (không lưu). Service
  điền `today` vào mọi bản sao state; công cụ `VanQuyenPace` cũng vậy (`VQ_NO_SEASON=1` để tắt).
- Màn hình: trang **Tu luyện** có thẻ tiết khí (tên, mùa, +20%; tô đậm ngày giao tiết) và thẻ lễ thay
  thẻ rằm. Động phủ có ảnh không có chỗ cho các dòng này (rằm cũng vậy); khi không có ảnh, dòng chữ
  hiện ở Động phủ.
- Khác đề xuất: không thêm chữ "+20%" vào ô linh khí của Tu luyện, vì thẻ tiết khí đã ghi.
- **Bộ chữ:** chữ tiếng Việt vượt 64 KB (giới hạn của bảng vị trí 16 bit). `scripts/gen_i18n.py` nay
  gộp chuỗi giống nhau và chuỗi là đuôi của chuỗi khác, và (chủ sở hữu chọn, 2026-12-10) bảng vị trí
  của các ngôn ngữ dựng sẵn là **32 bit**: tốn thêm khoảng 10 KB flash, không còn giới hạn 64 KB. Gói
  ngôn ngữ từ thẻ SD vẫn dùng ô 64 KB như cũ.

**Đo** (`VanQuyenPace --economy`, trung bình 40 lần chạy, có bí tịch):

| Trường hợp | 30 phút: thu/ngày | 60 phút | 120 phút |
|---|---|---|---|
| Không có tiết khí và lễ (`VQ_NO_SEASON=1`) | 93 | 118 | 80 |
| **Có tiết khí và lễ** | **160** | **119** | **82** |
| có, trừ +20% sách hợp mùa | 136 | 102 | 92 |
| có, trừ yêu thú theo mùa | 166 | 122 | 89 |
| có, trừ các ngày ×2 và Đoan ngọ | 158 | 120 | 82 |
| có, trừ cơ duyên lớn ngày giao tiết và lễ | 141 | 121 | 86 |

- Người đọc 60 và 120 phút gần như không đổi (+1%, +2%).
- Người đọc 30 phút tăng mạnh (93 → 160), về lại mức trước luật linh căn đợt 3 (159). Bỏ riêng hiệu
  ứng nào thì vẫn cao: người này đứng ngay dưới ngưỡng 6.000 của chiêu tầng 7-9, nên một chút sức mạnh
  thêm (linh căn, linh thú, pháp bảo từ cơ duyên) đủ mở chiêu sớm hơn. Kết quả nhạy với ngưỡng, nên
  nhìn xu hướng hơn là con số đúng.
