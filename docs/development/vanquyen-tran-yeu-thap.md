# Vạn Quyển: Trấn Yêu Tháp (đã làm)

Đề xuất chi tiết cho ý 6 trong [vanquyen-ideas.md](vanquyen-ideas.md), ngày 2026-12-10. Phần đã
chốt (2026-12-09): tháp nhiều tầng, mỗi tầng khó hơn, lưu kỷ lục tầng cao nhất, nội dung cuối game sau
Phi Thăng, dùng lại hệ thống chiến đấu đã có. Phần dưới là luật, con số, màn hình và save. **Đã duyệt hết
theo đề xuất và đã làm (2026-12-10): chỗ làm khác đề xuất ở mục 10.**

## 1. Tóm tắt

- Tới **Phi Thăng**, trang Bí cảnh có thêm **Trấn Yêu Tháp**: **99 tầng**, mỗi tầng một trận đấu với
  một yêu thú bị trấn trong tháp, tầng sau mạnh hơn tầng trước. Cứ 10 tầng có một **trấn thủ** (yêu
  vương) bày một **trận** riêng (mục 3).
- Mỗi lần leo tốn **20 thể lực**, thứ chỉ việc đọc mang lại (1 phút đọc = 1 thể lực). Ở Phi Thăng, năm
  bí cảnh thường đã chinh phục xong, nên thể lực có chỗ dùng lại; tháp đi lên theo số phút đọc, không
  theo số lần bấm.
- **Kỷ lục** (tầng cao nhất đã qua) giữ qua chuyển thế, hiện trên Động phủ cạnh danh hiệu và trên thẻ Hôm
  nay.
- Ở Phi Thăng chỉ số cảnh giới không tăng nữa; thứ còn lớn là cấp linh thú, tầng công pháp, phẩm pháp
  bảo và bí tịch. Tháp là chỗ đo những thứ đó, và cho lý do tiếp tục đọc (và chăm thú, luyện pháp bảo)
  khi chưa muốn chuyển thế.
- Không đổi nhịp cảnh giới (tháp chỉ mở ở cảnh giới cuối, không cho linh khí).

## 2. Tầng

- **Sức mạnh**: yêu thú tầng *n* có chỉ số Phi Thăng của người tu luyện (không pháp bảo, như yêu thú
  thường) nhân **80% + 1,5% × (n − 1)**: tầng 1 là 80% (như yêu thú Yêu phẩm), tầng 50 là 154%, tầng
  99 là 227%. Tầng trấn thủ (10, 20, ..., 90, 99) thêm ×1,15.
- **Hệ**: tầng *n* thuộc hệ thứ (n − 1) mod 5 theo thứ tự Kim, Mộc, Thủy, Hỏa, Thổ, nên chọn linh thú và
  công pháp khắc hệ tầng đó có ích (khắc ×2, bị khắc ×0,5 như mọi trận).
- **Yêu thú**: một trong bốn yêu thú của hệ (đã có ảnh), chọn theo số tầng, phẩm theo tầng (1-20 Phàm,
  21-40 Linh, 41-60 Yêu, 61-80 Thánh, 81-99 Thần); phẩm chỉ để hiện tên và ảnh, sức mạnh theo công
  thức trên. **Không thu phục** trong tháp (yêu thú bị trấn, không theo người).
- Trấn thủ là yêu vương của hệ tầng đó (Kim Giác Yêu Vương...), ảnh đã có.
- Thua hay bỏ chạy: không mất tầng, chỉ mất thể lực và thương tích như mọi trận. Thương tích không hồi
  giữa các tầng; đọc sách hồi như cũ (2%/phút), người tu luyện 100% thương tích không leo được.

## 3. Trấn thủ và trận

Trận pháp (ý 9) để lại "trận đánh nhau" cho tháp. Mỗi trấn thủ bày một trận theo hệ của nó; màn hình
trận đấu ghi tên trận và một dòng hiệu quả.

| Hệ | Trận | Hiệu quả (cả trận đấu) |
|---|---|---|
| Kim | Kim Cương Trận | Trấn thủ thủ +30% |
| Mộc | Trường Sinh Trận | Trấn thủ hồi 5% HP mỗi lượt |
| Thủy | Huyền Băng Trận | Linh thú đánh yếu đi 40% (trợ công, phần thú trong hợp kích) |
| Hỏa | Liệt Diễm Trận | Người tu luyện mất 3% HP mỗi lượt |
| Thổ | Hậu Thổ Trận | Hộ thể không giảm sát thương: thú nhận trọn đòn (thường một nửa, một phần tư với Huyền Vũ) |

- Hộ Sơn Trận của động phủ vẫn giảm sát thương trong tháp như mọi trận.
- Mỗi trận có một cách phá rõ: công pháp hệ khắc (Hỏa phá Kim Cương), đánh nhanh (Trường Sinh), đánh một
  mình bằng công pháp (Huyền Băng), Thủy khắc Hỏa và hộ thể (Liệt Diễm), trợ công thay hộ thể (Hậu
  Thổ). Màn hình tầng ghi trận trước khi vào để người chơi chọn hộ pháp.

## 4. Phần thưởng

Chỉ **lần đầu** qua một tầng (không cày lại tầng cũ):

| | Mỗi tầng | Tầng trấn thủ (thêm) |
|---|---|---|
| Linh thạch | 20 | 100 |
| Exp linh thú | như thắng một yêu thú (120 + 40 × cảnh giới) | ×3 như yêu vương |
| Khác | | 3 yêu đan; tầng 30 / 60 / 90 một pháp bảo Cực phẩm của hệ tầng đó |

- Cả 99 tầng: ~2.980 linh thạch (trừ phần duy trì trận pháp qua `addLinhThach`), 30 yêu đan, 3 pháp bảo
  Cực phẩm. Linh thạch ở Phi Thăng còn chỗ tiêu: trận pháp cấp 3, lò đan, Phường thị, và kiếp sau.
- **Danh hiệu tháp**: không thêm danh hiệu mới (ý 11 đã bỏ); kỷ lục hiện như một con số ("Trấn Yêu Tháp
  tầng 42").

## 5. Chuyển thế

- **Kỷ lục giữ qua chuyển thế.** Tháp đóng ở kiếp mới cho tới khi lại tới Phi Thăng (quái theo chỉ số
  Phi Thăng, người tu luyện Luyện Khí không có cửa), rồi leo tiếp từ tầng sau kỷ lục.
- Kiếp sau có thú cấp cao hơn, pháp bảo tốt hơn, công pháp nhiều tầng hơn, nên leo xa hơn: tháp thành
  thước đo qua nhiều kiếp. Danh hiệu kiếp (Tán Tiên...) không đổi luật tháp.
- Phương án khác (câu 1): mở tháp từ Hợp Thể ở các kiếp sau lần Phi Thăng đầu, quái theo chỉ số cảnh
  giới hiện tại. Không đề xuất: một tầng thắng ở Hợp Thể dễ hơn ở Phi Thăng, kỷ lục mất nghĩa.

## 6. Màn hình

- **Trang Bí cảnh**: dưới năm bí cảnh một dòng **Trấn Yêu Tháp** · "tầng 43 / 99" (hoặc "mở ở Phi
  Thăng" khi chưa tới). Không thêm trang tab, không thêm ô Động phủ.
- **Trang tháp**: ảnh `tran-yeu-thap` (prompt đã có ở [vanquyen-art-todo.md](vanquyen-art-todo.md) mục
  8; thiếu thì chỉ có chữ), kỷ lục, thể lực, rồi tầng kế: tên yêu thú, hệ, phẩm, sức mạnh (%), trận nếu
  là trấn thủ, phần thưởng lần đầu. Nút **Leo tầng N (20 thể lực)**; thiếu thể lực thì nút ghi số phút
  đọc còn thiếu. Trận đấu dùng màn hình chiến đấu sẵn có, xong quay về trang tháp.
- **Động phủ**: dòng danh hiệu thêm "· Tháp 42" khi đã qua ít nhất một tầng. **Hôm nay**: thêm "Trấn
  Yêu Tháp: đủ thể lực leo" vào dòng việc chờ khi đủ 20 thể lực ở Phi Thăng (không bật huy hiệu tab).
- Tiếng Anh: "Demon-Sealing Tower", trấn thủ "Warden", năm trận "Diamond / Evergreen / Black Ice / Blazing
  / Deep Earth Formation".

## 7. Code, save, flash

- Thư viện game: `lib/VanQuyen/VanQuyenTower.h/.cpp`: `towerOpen(state)`, `towerFloorInfo(n)` (hệ, loài,
  phẩm, %, trấn thủ, trận), `startTowerFloor(state, Battle&)`, `towerAfterBattle(...)`, phần thưởng.
- `VanQuyenBattle`: `BattleKind::Tower`; `Battle` thêm `uint8_t formation` (trận của trấn thủ, 0 =
  không); năm hiệu quả nằm trong `playTurn` (thủ của địch, hồi HP, sát thương của thú, mất HP mỗi lượt,
  phần hộ thể); thu phục bị cấm cho `Tower`.
- `VanQuyenService`: hành động `ClimbTower`. Màn hình: một `BeastView` mới (`Tower`) mở từ trang Bí cảnh.
- **Save v16**: 1 byte kỷ lục tầng (0-99), nối sau v15. Save cũ: tầng 0. Một trận leo không lưu (rời
  giữa trận là bỏ chạy, như mọi trận).
- Flash ~5 KB (logic, ~30 chuỗi hai thứ tiếng). X3 hôm nay 96,3%.
- Test: công thức sức mạnh và hệ theo tầng, trấn thủ, năm trận, chỉ phần thưởng lần đầu, thể lực, không
  thu phục, kỷ lục qua chuyển thế và tháp đóng ở kiếp mới, save v15 nạp được.

## 8. Nhịp chơi

- **Mục tiêu** (đo bằng `VanQuyenPace --tower` mới, người chơi thường như `--battle`): người đọc 60
  phút/ngày, vừa tới Phi Thăng, qua ~tầng 20-30 trong tuần đầu; tầng 60 sau 1-2 tháng chăm thú và pháp
  bảo; tầng 99 cần thú Thần phẩm cấp cao, pháp bảo Cực phẩm và công pháp tầng 9, thường là sau một hai
  lần chuyển thế.
- Thể lực: 20 một lần leo, hồi 1/phút đọc, tối đa 100 (150 với Kỳ Lân): một giờ đọc ~3 lần leo. Với ~2
  lần thử mỗi tầng ở phần khó, 99 tầng là ~4.000 phút đọc, đúng vai nội dung lâu dài.
- Nếu đo thấy tầng đầu quá dễ hay tầng 99 không thể tới, chỉnh hai số 80% và 1,5% (không đổi luật).

## 9. Câu hỏi cho chủ sở hữu

1. **Mở khi nào**: chỉ ở Phi Thăng, mỗi kiếp (đề xuất), hay từ Hợp Thể ở các kiếp sau lần Phi Thăng
   đầu (mục 5)?
2. **Số tầng**: 99 (đề xuất), hay không giới hạn (sức mạnh cứ tăng, chỉ có kỷ lục)?
3. **Giá mỗi lần leo**: 20 thể lực (đề xuất), hay một số lần mỗi ngày?
4. **Trấn thủ bày trận** theo hệ (mục 3, đề xuất), hay chỉ mạnh hơn?
5. **Phần thưởng** chỉ lần đầu qua tầng như mục 4 (đề xuất), nhiều hay ít hơn?
6. **Chỗ đặt**: dòng trên trang Bí cảnh (đề xuất), hay ô thứ tư trên Động phủ?
7. **Thua**: chỉ mất thể lực và thương tích (đề xuất), hay rơi lại vài tầng?

## 10. Đã làm (2026-12-10)

Chủ sở hữu duyệt hết theo đề xuất (2026-12-10). Code: `lib/VanQuyen/VanQuyenTower.*` (tầng, trận, phần
thưởng), `BattleKind::Tower` và năm trận trong `playTurn`, save v16 (+1 byte `towerBest`, v15 vẫn đọc
được), host test `VanQuyenTower.*` (6 test), `VanQuyenPace --tower`. Khác với đề xuất:

- **Mỗi tầng +1,1%** (đề xuất 1,5%): tầng 1 là 80%, tầng 99 là 188% (trấn thủ 216%). Đo bằng `VanQuyenPace
  --tower` (người chơi thường như `--battle`, đưa linh thú mạnh nhất làm hộ pháp trước mỗi lần leo, leo khi
  thương tích ≤ 30%), kỷ lục sau số ngày ở Phi Thăng:

  | Bước | Người đọc | 7 | 30 | 60 | 90 | 180 | 365 ngày |
  |---|---|---|---|---|---|---|---|
  | 1,5% | 60 phút, kiếp 1 | 13 | 39 | 57 | 69 | 69 | 69 |
  | 1,2% | 60 phút, kiếp 1 | 14 | 44 | 62 | 81 | 94 | 98 |
  | **1,1%** | 30 phút, kiếp 1 | 12 | 40 | 49 | 58 | 69 | 89 |
  | **1,1%** | 60 phút, kiếp 1 | 14 | 46 | 67 | 71 | 94 | 98 |
  | **1,1%** | 120 phút, kiếp 1 | 5 | 35 | 66 | 81 | 98 | 99 |
  | **1,1%** | 60 phút, kiếp 3 | 17 | 53 | 79 | 89 | 98 | 99 |
  | 1,0% | 60 phút, kiếp 1 | 14 | 47 | 67 | 89 | 99 | 99 |

  Ở 1,5% mọi người kẹt ở tầng 69 (trấn thủ tầng 70 ~211% với Kim Cương Trận); ở 1,0% người đọc 60 phút qua
  tầng 99 sau ~6 tháng ở kiếp đầu. 1,1% cho tầng ~60 sau hai tháng và tầng 99 sau khoảng một năm hoặc ở kiếp
  sau, như mục tiêu ở mục 8. Tuần đầu chỉ ~5-23 tầng (không phải 20-30): 60 thể lực một ngày là ba lần leo, và
  một nửa số lần thua.
- **Hệ của trấn thủ** đi lần lượt (tầng 10 Kim, 20 Mộc, 30 Thủy, 40 Hỏa, 50 Thổ, 60 Kim, ..., 99 Thổ): theo
  công thức (n − 1) mod 5 của mục 2 thì mọi tầng 10, 20, ..., 90 đều là Thổ, chín trấn thủ cùng một trận.
  Tầng thường vẫn theo (n − 1) mod 5. Pháp bảo Cực phẩm ở tầng 30 / 60 / 90 vì thế là hệ Thủy / Kim / Hỏa.
- Thẻ thể lực trên trang tháp ghi "mỗi lần leo 20" thay cho "mỗi bước". Kinh nghiệm linh thú: như thắng
  một yêu thú, trấn thủ ×3; thắng tầng cũng đếm vào nhiệm vụ tông môn "thắng trận" và có thể rơi yêu cốt
  như trận thường.
- Tiện thể: các chuỗi tiếng Anh của trận pháp (đợt trước, chưa phát hành) còn để "linh thạch", "linh
  khí", "tâm ma", "đạo tâm"; đã đổi sang tên tiếng Anh của game (spirit stones, qi, heart demon, Dao heart).
- Ảnh: cảnh `tran-yeu-thap-nho1b` trên đầu trang tháp (prompt ở [vanquyen-art-todo.md](vanquyen-art-todo.md)
  mục 8, `scripts/generate_vanquyen_art.py` đã có tên); trấn thủ dùng ảnh yêu vương, tầng thường ảnh yêu thú.
- Flash: X3 96,4%, Plus 93,9%. Đã xem trên simulator X3; chưa thử trên máy thật.
