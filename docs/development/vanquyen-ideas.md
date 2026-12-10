# Vạn Quyển: ý tưởng tính năng mới (chờ duyệt)

Danh sách gợi ý ngày 2026-12-09, rút từ các cơ chế phổ biến của thể loại tu tiên (game tu tiên idle,
quản lý tông môn, mô phỏng tu tiên) và đối chiếu với những gì game đã có. Chỉ là cơ chế chung của thể
loại, không lấy tên, nội dung hay hình ảnh của game nào.

Game đã có, nên không lặp lại ở đây: cảnh giới và thiên kiếp, linh căn, công pháp từ sách, linh thú và
trứng (cả thú quý), đan dược và lò đan, pháp bảo, Phường thị, bí cảnh và yêu vương, cơ duyên mỗi ngày,
chuyển thế, chuỗi đọc, bùa hộ pháp, thử thách tuần, mùng một và rằm.

Mỗi ý có ô **Trạng thái**: chủ sở hữu ghi *Duyệt*, *Bỏ* hoặc *Sửa: ...*. Ý được duyệt sẽ có đề xuất
chi tiết (luật, con số, màn hình, save) trong [vanquyen-plan.md](vanquyen-plan.md) trước khi làm.

Lưu ý chung: X3 đã dùng 95,5% flash (2026-12-09). Ý chủ yếu là logic và chữ thì gần như không tốn
flash; ý cần ảnh mới thì ảnh nằm trong gói art trên thẻ SD.

## Gắn chặt với việc đọc

### 1. Đốn ngộ

Đọc liền một mạch lâu (ví dụ 45 phút đã xác minh, không ngắt quá vài phút) thì vào trạng thái đốn
ngộ: linh khí ×1,5 cho tới khi dừng đọc. Thưởng cho đọc sâu thay vì đọc vụn. Chỉ là logic và vài
chuỗi chữ; cần đọc thời điểm các phút đọc liền nhau từ bộ đếm đọc.

- Trạng thái: Duyệt (2026-12-09), đã làm: [vanquyen-plan.md](vanquyen-plan.md) "Đốn ngộ and đạo tâm"

### 2. Tâm ma và đạo tâm

Đọc đều mỗi ngày thì đạo tâm tăng; bỏ dở nhiều sách hoặc nghỉ lâu thì tâm ma tích lại. Trước các
cảnh giới lớn có thêm một trận "tâm ma kiếp"; đạo tâm cao thì dễ thắng. Cần cân nhắc để không phạt
người đọc chậm hay bận.

- Trạng thái: Duyệt (2026-12-09), đã làm cùng ý 1 (chưa tính sách bỏ dở: game chỉ biết hash sách)

### 3. Tàng Kinh Các

Đọc nhiều cuốn của cùng một tác giả hoặc cùng một bộ truyện thì mở khóa "bí tịch" có hiệu ứng riêng.
EPUB có tên tác giả; cần kiểm tra dữ liệu này có tới được game không (hiện game chỉ biết hash của
sách).

- Trạng thái: Sửa: gộp vào ý 5 (Tông môn), xem phần Tàng Kinh Các ở đó.

### 4. Tu Tiên Lục

Cuối tháng game tự viết một trang nhật ký: đã đọc bao nhiêu, lên cảnh giới nào, bắt được linh thú
nào, trận thắng đáng nhớ. Chỉ chữ, hợp màn e-ink.

- Trạng thái: Bỏ (2026-12-09)

## Vòng chơi dài hạn

### 5. Tông môn

Gia nhập một tông môn, nhận nhiệm vụ tuần (ví dụ: đọc 3 giờ sách hệ Hỏa, thắng 5 trận, luyện 3 viên
đan) để lấy điểm cống hiến, đổi điểm lấy đồ hiếm. Thăng chức dần: đệ tử ngoại môn, nội môn, chân
truyền, trưởng lão. Tạo mục tiêu mỗi tuần.

**Tàng Kinh Các** (chủ sở hữu, 2026-12-09, gộp ý 3 vào đây):

- Tàng Kinh Các thuộc tông môn: chưa vào môn phái thì không thấy. Bí tịch chỉ đổi bằng điểm cống
  hiến, không bán ở Phường thị, không đổi bằng linh thạch.
- Chức vị mở tầng kinh các: ngoại môn bí tịch cơ bản, nội môn trung cấp, chân truyền thượng thừa.
- Điều kiện thứ hai là **linh căn của hệ** (`rootLinhKhi`): đọc sách hệ nào thì linh căn hệ đó tăng,
  và bí tịch hệ đó cần linh căn hệ ấy đạt mức nhất định. Không thêm chỉ số mới.
- Bí tịch khác công pháp: công pháp đến từ sách và tăng linh khí (giữ nguyên); bí tịch là kỹ năng và
  hiệu ứng thụ động cho các hệ thống khác (chiêu mới trong trận, luyện đan, ô ấp trứng, thể lực bí
  cảnh...).
- Bỏ ý "đọc cùng tác giả": game chỉ biết hash của sách.
- **Linh căn là điều kiện để dùng, không chỉ để đổi** (chủ sở hữu, 2026-12-09): bí tịch và công
  pháp chỉ có tác dụng khi linh căn của hệ đạt mức yêu cầu. Chuyển thế đưa linh căn về 0, Tẩy Tủy Đan
  rút linh căn của hệ mạnh nhất: khi linh căn xuống dưới mức thì bí tịch, công pháp đó tạm không dùng
  được; đọc sách hệ đó cho linh căn lên lại thì dùng lại được. Thứ đã học không mất.
- Điều này đổi luật công pháp hiện có, cần đề xuất chi tiết trước khi làm:
  - Hiện công pháp có hai tác dụng: linh khí mỗi tầng (cộng một lần khi lên tầng, không "tắt" được)
    và chiêu trong trận (bốn công pháp tầng cao nhất). Điều kiện linh căn sẽ áp vào chiêu trong trận
    (và hiệu ứng thụ động nếu sau này có), không thu hồi linh khí đã nhận.
  - Mức yêu cầu của mỗi công pháp: theo hệ của sách và tầng (tầng càng cao càng cần linh căn cao).
  - Đầu mỗi kiếp sau chuyển thế, mọi chiêu từ công pháp đều tắt: cần một chiêu cơ bản không cần
    linh căn (như "Quyền cước" hiện nay) để vẫn đánh được.
  - Màn hình hiện công pháp và bí tịch đang tắt (mờ), kèm linh căn còn thiếu.

**Nhiệm vụ và Phường thị** (chủ sở hữu, 2026-12-09):

- Tông môn phát nhiệm vụ, trong đó có **nhiệm vụ thu thập** (nộp một số vật phẩm).
- Vật phẩm thu thập **mua được ở Phường thị** bằng linh thạch: bí tịch đã chuyển vào Tàng Kinh Các
  (đổi bằng cống hiến), nên đây là chỗ tiêu linh thạch để không bị dư.
- **Không bán thảo dược** (chủ sở hữu, 2026-12-09): giữ luật "Phường thị không bán thảo dược hay linh
  khí". Lý do (ước lượng tay): linh thạch đã dư ~250-400 mỗi ngày với 1 giờ đọc; bán thảo dược thì
  linh thạch đổi thẳng ra Tụ Khí Đan (tới ~90 phút đọc mỗi ngày), cấp linh thú (Linh Thú Đan không giới
  hạn) và linh căn (Tẩy Tủy Đan), phá luật linh căn phải đến từ việc đọc.
- **Vật phẩm nhiệm vụ** là loại mới, chỉ để nộp nhiệm vụ (khoáng thạch, yêu cốt, linh mộc...), không
  đổi được ra linh khí hay linh căn. Rơi khi đánh trận và đi bí cảnh, hoặc mua ở Phường thị.
- **Có cấp độ** (chủ sở hữu, 2026-12-09):
  - Vật phẩm chia phẩm (thấp tới quý).
  - Nhiệm vụ càng cao càng đòi vật phẩm quý; vật phẩm càng quý thì tỉ lệ rơi càng thấp.
  - Ở Phường thị, vật phẩm càng quý càng đắt. Đây là chỗ hút linh thạch dư, tăng dần theo cảnh giới
    như thu nhập.
- Con số (phẩm, tỉ lệ rơi, giá, nhiệm vụ mỗi tuần) sẽ chốt trong đề xuất chi tiết, nên đo bằng
  `VanQuyenPace` (thêm linh thạch và vật phẩm vào mô phỏng) để thu và chi cân nhau.
- **Đề xuất chi tiết:** [vanquyen-tong-mon.md](vanquyen-tong-mon.md). Duyệt 2026-12-09 (một tông môn,
  giữ qua chuyển thế, nộp thêm tối đa 50 cống hiến mỗi tuần); đợt 1 (tông môn, nhiệm vụ, vật phẩm) đã
  làm, đợt 2 (Tàng Kinh Các) và 3 (luật linh căn cho công pháp) cũng đã làm (2026-12-10).

- Trạng thái: Duyệt (2026-12-09), chi tiết ở trên. **Đã làm cả ba đợt (2026-12-09/10).**

### 6. Trấn Yêu Tháp

Tháp nhiều tầng, mỗi tầng khó hơn, lưu kỷ lục tầng cao nhất. Nội dung cuối game sau Phi Thăng, dùng
lại hệ thống chiến đấu đã có.

- Trạng thái: Duyệt (2026-12-09). **Đã làm (2026-12-10)**, xem
  [vanquyen-tran-yeu-thap.md](vanquyen-tran-yeu-thap.md).

### 7. Đệ tử

Từ Nguyên Anh trở lên thu nhận đệ tử; đệ tử tự tu luyện theo thời gian đọc của chủ và thỉnh thoảng
mang quà về.

- Trạng thái: Duyệt (2026-12-09). **Đã làm (2026-12-10)**, xem [vanquyen-de-tu.md](vanquyen-de-tu.md).

## Mở rộng hệ thống sẵn có

### 8. Linh điền

Trồng thảo dược trong động phủ, cây lớn theo số phút đọc. Giảm may rủi khi hái thảo dược.

**Liên kết với tiết khí** (chủ sở hữu, 2026-12-09, theo đề xuất):

- Mỗi tiết khí thuộc một hệ (xem ý 10). Mùa **sinh** cho hệ của cây: cây lớn nhanh hơn, thu hoạch
  nhiều hơn; mùa **cùng hệ**: thưởng nhỏ; mùa **khắc** hệ của cây: thời tiết bất lợi (hạn hán, sương
  giá, gió heo may... đặt tên theo mùa).
- Thời tiết bất lợi làm cây **héo** (thu hoạch còn một nửa), không chết ngay. Cây chỉ **chết** khi đã
  héo mà bị bỏ mặc qua cả tiết khí (~15 ngày), để không phạt người ít mở game.
- **Cách phòng:** Hộ Sơn Trận (ý 9) che linh điền; Huyền Quy (nghề thủ phủ) giữ một ô; ngày bất lợi
  mà đọc sách cùng hệ với cây thì cây không héo (việc đọc vẫn là trung tâm).
- Dùng tiết khí tính theo lịch (chạy không cần mạng), không dùng dự báo thời tiết thật.
- Con số (tốc độ lớn, sản lượng, tỉ lệ héo) chốt trong đề xuất chi tiết.

- Trạng thái: Duyệt (2026-12-09), chi tiết ở trên. **Đã làm (2026-12-10)**, xem
  [vanquyen-linh-dien.md](vanquyen-linh-dien.md).

### 9. Trận pháp

Bày trận trong động phủ: Tụ Linh Trận (+linh khí), Hộ Sơn Trận (giảm thương tích)... Mua hoặc nâng
cấp bằng linh thạch, thêm chỗ tiêu linh thạch ngoài lò đan.

- Trạng thái: Duyệt (2026-12-09). **Đã làm (2026-12-10)**, xem
  [vanquyen-tran-phap.md](vanquyen-tran-phap.md).

### 10. Tiết khí và lễ Tết

Ngoài mùng một và rằm: 24 tiết khí (mỗi tiết khí tăng một hệ) và sự kiện Tết, Trung thu.

**Hệ của mùa** (chủ sở hữu, 2026-12-09, theo đề xuất): Xuân (Lập xuân → Cốc vũ) Mộc, Hạ (Lập hạ →
Đại thử) Hỏa, Thu (Lập thu → Sương giáng) Kim, Đông (Lập đông → Đại hàn) Thủy, khoảng 18 ngày cuối
mỗi mùa (tứ quý) Thổ. Hệ của mùa vừa tăng linh khí khi đọc sách hệ đó, vừa quyết thời tiết của linh
điền (ý 8).

- Trạng thái: Duyệt (2026-12-09), chi tiết ở trên. **Đã làm (2026-12-10)**, xem
  [vanquyen-tiet-khi.md](vanquyen-tiet-khi.md).

### 11. Danh hiệu và thành tựu

Ví dụ "Thư Si" khi đọc xong 50 cuốn, "Ngự Thú Sư" khi có 30 linh thú. Danh hiệu hiện cạnh đạo hiệu.

- Trạng thái: Bỏ (2026-12-09)

## Gợi ý thứ tự

Đốn ngộ (rẻ, đúng tinh thần đọc sách), rồi Tông môn với nhiệm vụ tuần (vòng chơi dài, chỗ tiêu linh
thạch), rồi Trấn Yêu Tháp (cho người đã Phi Thăng).

Cập nhật 2026-12-10: đốn ngộ, tâm ma, tông môn, tiết khí và linh điền đã làm. Còn lại (đều đã duyệt): linh điền
(ý 8, dùng hệ của mùa từ tiết khí; nên làm tiếp), trận pháp (ý 9, Hộ Sơn Trận che linh điền), Trấn Yêu
Tháp (ý 6), đệ tử (ý 7). Mỗi ý cần đề xuất chi tiết được duyệt trước khi code. Cập nhật cuối ngày
2026-12-10: cả bốn ý đó cũng đã làm; mọi ý đã duyệt đều đã có trong game.
