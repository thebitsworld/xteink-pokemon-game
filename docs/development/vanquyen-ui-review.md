# Vạn Quyển: rà soát màn hình (2026-12-10, đã làm)

Rà soát mọi màn hình Vạn Quyển trên simulator X3 (528x792, phím) và simulator Metalio Plus (684x1216,
cảm ứng, chụp đúng cỡ màn), với một save có đủ tính năng: Phi Thăng kiếp 2, tháp 29, tông môn Chân
truyền, linh điền, trận pháp, hai đệ tử, linh thú, pháp bảo, yêu thú đang chờ. Gói ảnh là bản mới nhất
(104/104 icon và cảnh). Mục A-D là X3 (phần lớn cũng đúng trên Plus), mục E là riêng Plus. Chưa xem: màn
ngang, màn đột phá và chuyển thế (lần chụp này yêu thú đang chờ luôn mở trước).

Nhìn chung các trang chính đã gọn: thẻ bo góc, icon cho từng dòng, ảnh cảnh trên các trang con. Chỗ
yếu là vài dòng chữ bị cắt, vài màn con gần như trống, trận đánh chỉ có ảnh phía địch, và bản đồ bí cảnh
vẽ bằng nét đơn. Mỗi mục có số để chọn ("làm 1, 3, 7").

## A. Chữ bị cắt, thông tin sai chỗ (nhỏ, nên làm)

1. **Động phủ: dòng kiếp bị cắt.** "Quyển đã luyện: 3 · Kiếp 2 · Tán Tiên · Tháp 29 · 2 đệ t". Từ khi có
   tháp và đệ tử, dòng này dài hơn một hàng. Sửa: cho xuống hai dòng, hoặc tách "Kiếp 2 · Tán Tiên" lên
   cạnh tên cảnh giới và để "Tháp 29 · 2 đệ tử xuất sư" thành dòng riêng.
2. **Tu luyện: linh căn bị cắt ở đáy màn.** Năm thanh linh căn nằm dưới bốn thẻ nhịp đọc; thanh Hỏa chỉ
   còn nửa, thanh Thổ mất hẳn, và trang không cuộn. Sửa: thu thẻ "thời gian tu luyện" vào hàng với thẻ
   khác (5 thẻ thành 2 hàng + 1 dòng chữ), hoặc cho trang cuộn bằng Lên/Xuống.
3. **Thẻ Hôm nay ở Phi Thăng.** Thanh tiến độ "0%" ở cảnh giới cuối không nói gì (không còn cảnh kế).
   Dòng việc chờ bị cắt ("· 1 thú vừa ..."). Sửa: ở Phi Thăng thay thanh bằng "Tháp 29" (hoặc kiếp); dòng
   việc chờ xếp theo độ gấp và chỉ ghi số còn lại ("+2 việc").
4. **Nhãn phím "Nghênh c..."** (Động phủ, Tu luyện). Sửa: chữ ngắn hơn, "Nghênh chiến" thành "Đánh"
   (EN "Fight"), hoặc nhãn cỡ nhỏ khi không vừa.
5. **Phường thị: tên hàng bị cắt** ("Mua Khoáng thạch Hạ phẩm · 30 li..."). Sửa: giá xuống dòng phụ
   ("30 linh thạch · đang có 2"), tiêu đề chỉ còn tên hàng.

## B. Màn con trống, thiếu ảnh (vừa)

6. **Màn một món** (một ô ấp, một viên đan, một pháp bảo, một quả trứng trong túi): hiện chỉ có tiêu đề
   và một dòng hành động, nửa dưới màn trống; ô ấp có quả trứng rất nhỏ. Đề xuất: một thẻ đầu trang như
   trang một đệ tử: icon 96 px bên trái, tên, số lượng, phẩm, một hai dòng mô tả (đan: tác dụng, giới hạn
   hôm nay; trứng: phút đã ấp với thanh tiến độ; pháp bảo: hệ, chỉ số chiến đấu, % linh khí). Dùng ảnh
   đã có, không cần gen.
7. **Trận đánh chỉ có ảnh phía địch.** Thẻ "Đạo hữu / Băng Giao" chỉ có hai thanh máu. Đề xuất: ảnh nhỏ
   của hộ pháp (đã có, như trên trang Linh thú) và của đạo hữu bên trái thẻ. Ảnh đạo hữu dùng
   `tusi-ra-chieu` đã vẽ sẵn trong inkdex (đang chỉ dùng để ghép vào cảnh Động phủ); cần thêm nó vào gói
   ảnh, không cần gen. Ô nhật ký trận (2 dòng) giữ nguyên.
8. **Bản đồ bí cảnh vẽ bằng nét đơn.** Ô chưa đi là chấm xám, các dấu là ký hiệu (✕, Y, hộp, sóng,
   vương miện), đạo hữu là chấm tròn. Đề xuất: icon 32 px trong ô: thảo dược của hệ bí cảnh (đã có),
   đầu yêu vương ở ô vương (đã có, `yeuvuong-<tên>-dau`), và bốn icon mới (mục C1): rương, linh tuyền,
   dấu vuốt yêu thú, đầu đạo hữu. Thiếu icon thì giữ ký hiệu cũ. Chú thích dưới bản đồ dùng cùng icon.
9. **Linh thú: hộ pháp hiện hai lần** (thẻ đầu trang và dòng đầu danh sách thú). Đề xuất: bỏ hộ pháp khỏi
   danh sách, hoặc để thẻ đầu trang làm dòng chọn được (mở trang của nó).
10. **Màn "Trứng nở" khác kiểu**: không có thanh trạng thái và tiêu đề như các màn khác, chữ nằm trên nền
    trắng. Đề xuất: chữ trong một thẻ bo góc dưới ảnh, như thẻ đột phá trên Động phủ. Nhỏ, thuần trang trí.
11. **Ô pháp bảo trống** ("Ô pháp bảo 2: trống") không có icon trong khi ô có pháp bảo có. Đề xuất: icon
    viền chấm (vẽ bằng code) để hàng thẳng cột. Nhỏ.

## C. Ảnh cần gen thêm

Theo thứ tự ích lợi. Phong cách và cách dùng như [vanquyen-art-todo.md](vanquyen-art-todo.md) (chat mới,
đính kèm `phong-cach-01.webp`, lưu vào inkdex `assets/game/src/`).

### C1. Bốn icon bản đồ bí cảnh · lưu `vatpham-ban-do.webp` (cho mục 8)

**Tách thành:** `ban-do-ruong`, `ban-do-linh-tuyen`, `ban-do-yeu-thu`, `ban-do-dao-huu`. Dùng ở 32 px nên
hình phải rất đậm nét, ít chi tiết.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of four separate game icons for a chinese cultivation game map,
arranged in a single row from left to right, each icon the same size, very
simple bold shapes with thick outlines and few details, so each stays readable
when shrunk to 32 px. The icons must NOT touch or overlap: leave wide empty
white space between them.

In this order:
1. A small ornate treasure chest, lid slightly open, a soft glow escaping.
2. A spirit spring: a little round rock pool with water bubbling up in the
   middle and a curl of mist above it.
3. Three deep claw marks slashed diagonally, as a sign of a wild demon beast.
4. The head and shoulders of a young cultivator seen from the front: hair in a
   top bun with a ribbon, calm face, simple layered robe collar.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### C2. Không cần gen (dùng ảnh đã có)

- Đạo hữu trong trận (mục 7): `tusi-ra-chieu`.
- Thảo dược trên bản đồ: các `thao-duoc-<hệ>` có sẵn, thêm bản 32 px vào `ICONS_SMALL`.
- Ô vương trên bản đồ: `yeuvuong-<tên>-dau`, thêm bản 32 px.
- Màn một món (mục 6): icon đan, pháp bảo, trứng đã có, vẽ cỡ 96 px.

Không đề xuất thêm ảnh cảnh cho trang Bí cảnh, Linh thú hay Bảo khố: các trang này đã dài, một ảnh 128 px
sẽ đẩy danh sách xuống dưới màn X3.

## D. Gợi ý thứ tự

1-5 trước (nhỏ, sửa chữ bị cắt), rồi 7 và 8 (thấy rõ nhất trong lúc chơi; 8 cần ảnh C1), rồi 6; 9-11 tùy
chủ. Mục 2 và 3 cần chủ chọn cách (cuộn hay thu thẻ; thanh tháp hay kiếp). Trên Plus làm 12 và 13 cùng
lúc với 6-8 (cùng chỗ code). Sau khi làm thì chụp lại trên X3 và Plus, cả màn ngang.

## E. Riêng Plus (684x1216, cảm ứng)

Trên Plus chữ to, rõ; trang Tu luyện vừa một màn (mục 2 chỉ là chuyện của X3). Cùng bị như X3: dòng kiếp
trên Động phủ ("2 đệ t"), thẻ Hôm nay "0%" và dòng việc chờ bị cắt, màn "Trứng nở" trống nửa dưới, hộ pháp
hiện hai lần, ô pháp bảo trống không icon. Thêm:

12. **Danh sách dồn xuống đáy, giữa màn trống.** Commit 8ee99c747 cố ý đặt danh sách ngắn sát thanh tab
    cho ngón cái dễ chạm. Trên màn 1216 px điều đó để lại khoảng trắng lớn giữa phần đầu và danh sách:
    Bí cảnh ~280 px, Tông môn ~130 px, Đệ tử ~500 px, Linh điền ~480 px, Trấn Yêu Tháp ~520 px, màn một món
    (Tụ Khí Đan) ~950 px với một dòng "Dùng" ở tận đáy. Nhìn như màn hỏng. Hai cách:
    - (a) **Đề xuất:** danh sách nằm ngay dưới phần đầu như trên X3. Màn Plus cao 15 cm, nhưng nút ở giữa
      màn vẫn trong tầm ngón cái khi cầm máy.
    - (b) Giữ danh sách ở đáy, lấp khoảng giữa bằng ảnh cảnh to hơn (mục 14) và thẻ thông tin (mục 6).
13. **Trận đánh trống nửa màn.** Thẻ địch, nhật ký và thanh máu chiếm 500 px trên cùng; các chiêu ở đáy;
    ở giữa ~500 px trắng. Ảnh yêu thú chỉ 128 px. Đề xuất: ảnh yêu thú 256 px (gói ảnh đã có bản 256 px
    `-1b` của mọi linh thú và yêu thú), bên dưới là hộ pháp 128 px và đạo hữu 128 px (mục 7) đối diện nhau,
    nhật ký 4 dòng thay vì 2.
14. **Ảnh cảnh 128 px nhỏ trên Plus** (tông môn, đệ tử, tháp, linh điền, lò đan, Phường thị, trận pháp):
    trên màn 684 px nhìn như icon. Đề xuất: bản 256 px cho Plus. Script ảnh ghi thêm một cỡ (`-nho1b-684`
    hiện là 128 px), code Plus chọn bản lớn; không cần gen ảnh mới, ảnh gốc đã 1024 px.
15. **Bản đồ bí cảnh trên Plus**: ô 95 px nên ký hiệu đơn (✕, Y, hộp) càng lộ. Icon 48 px của mục 8 / C1
    vừa đẹp ở đây.
16. **Thanh tab dưới chật**: sáu chữ chạm vạch ngăn, "Tông môn" chạm mép phải. Đề xuất: chữ nhỏ hơn một cỡ
    hoặc thêm khoảng đệm, hoặc icon trên chữ như thanh tab chính của máy.
17. **Chữ bị cắt riêng trên Plus**: dòng đệ tử "Hệ Hỏa · Hái thuốc · về sau 40 ..." (thanh tiến độ chiếm
    chỗ), dòng "Còn chỗ: ngày đọc kế tiếp có người x..." (in đậm cỡ lớn). Đề xuất: dòng chữ không có thanh
    thì không cắt mà xuống dòng; thanh tiến độ ngắn hơn trên dòng phụ.
18. **Thẻ Công pháp trên Tu luyện**: "Công pháp · Đại thành (tầng 9) ········ 0" đọc như tầng 9 bằng 0. Số
    0 là số công pháp đã đại thành. Đề xuất: "0 công pháp đại thành" thành một câu (cả X3).

## F. Riêng X4 Pro (480x800, phím và cảm ứng)

Xem trên simulator X4 Pro, chụp đúng cỡ màn. Màn hẹp nhất trong ba máy. Cùng bị như X3: linh căn trên Tu
luyện bị cắt (thanh Thổ nằm dưới thanh tab, mục 2), dòng kiếp trên Động phủ, thẻ Hôm nay. Cùng bị như Plus:
danh sách dồn đáy (mục 12; khoảng trống nhỏ hơn: Bí cảnh ~60 px, màn một món ~600 px), trận đánh trống
giữa màn (~230 px, mục 13), thanh tab dưới chật (mục 16). Thêm:

19. **Tên chiêu bị cắt trong trận** ("Thanh Mộc Q..."): trên máy cảm ứng chiêu là hai nút cạnh nhau, mỗi
    nút ~210 px. Đề xuất: tên chiêu cỡ chữ nhỏ hơn một bậc khi không vừa, hoặc xuống hai dòng; khi chỉ có
    hai chiêu thì giữ hai cột, ba chiêu trở lên thì mỗi chiêu một hàng.

## G. Đã làm (2026-12-10)

Chủ sở hữu duyệt hết theo phương án đề xuất và gửi ảnh C1 (2026-12-10). Code: commit c8cd744d4; ảnh: inkdex
`vatpham-ban-do` (a5b2294, tách với `grow` 7 vì ba vết vuốt rời nhau). Đã chụp lại trên ba simulator (X3, X4 Pro,
Plus, đúng cỡ màn). Chỗ làm khác đề xuất hoặc đề xuất chưa nói:

- **2.** Thời gian tu luyện thành một dòng chữ; dòng kiếp chỉ ghép vào khi vừa một hàng (Động phủ có đủ). Linh căn
  tự thu nhỏ hàng khi thiếu chỗ; nếu thẻ Công pháp vẫn không vừa thì thành một dòng chữ.
- **3.** "Tháp 29" (bản "Tháp tầng 29" bị cắt trong nửa thẻ); chưa có kỷ lục thì danh hiệu kiếp. Dòng việc chờ ghi
  những việc vừa ba dòng rồi "+N việc".
- **6.** Thẻ đầu trang cho viên đan, pháp bảo (trong túi và đang đeo), trứng trong túi, ô ấp; dòng "Dùng" không
  nhắc lại tác dụng; dòng tên + chỉ số pháp bảo cũ bỏ (thẻ đã có).
- **7, 13.** Thêm theo chỗ trống của từng máy, theo thứ tự: ảnh đạo hữu (`tusi-ra-chieu`, đã có trong inkdex) và
  hộ pháp, nhật ký 4 dòng (lượt trước thường, lượt này đậm), ảnh địch 256 px (Plus; lôi kiếp, tâm ma bản
  `-lon1b`; yêu vương chưa có bản lớn nên giữ 128 px). X3: chỉ nhật ký 4 dòng; X4 Pro: thêm ảnh phía ta; Plus: đủ.
- **8, 15.** Icon 48 px khi ô đủ rộng (Plus), 32 px (X3, X4 Pro); chú thích dưới bản đồ dùng cùng icon; đạo hữu là
  đầu tu sĩ trong ô viền đậm. Thiếu ảnh thì ký hiệu cũ.
- **9.** Chỉ trên máy cảm ứng: hộ pháp bỏ khỏi danh sách, chạm thẻ hộ pháp để mở. Máy phím giữ dòng hộ pháp (thẻ
  không chọn được bằng phím, bỏ dòng thì mất đường vào trang của nó).
- **12.** Cả màn một món, Đệ tử, Linh điền, Tháp: danh sách nằm ngay dưới phần đầu.
- **14.** Cảnh 256 px trên Plus chỉ ở các trang danh sách ngắn (lò đan, linh điền, trận pháp, tháp, đệ tử); Tông
  môn, Tàng Kinh Các, Phường thị giữ 128 px để danh sách còn trên màn. Script ảnh ghi thêm `-lon1b-684`.
- **16.** Nhãn tab không vừa (có khoảng đệm 16 px) thì xuống hai dòng tại dấu cách ("Động / phủ"); nhãn tiếng Anh
  một từ giữ một dòng.
- **17.** Dòng không có dòng phụ thì tiêu đề dài xuống dòng thứ hai (chữ nhỏ); thanh tiến độ trong dòng còn 1/4.
- **19.** Tên trên nút cảm ứng không vừa thì xuống cỡ chữ nhỏ (mọi nút, không chỉ chiêu), rồi mới cắt.
- Gói ảnh: 123 icon và cảnh cho X3/X4 Pro, 134 cho Plus (thêm 4 icon bản đồ, bản 32 px của thảo dược và đầu
  yêu vương, `tusi-ra-chieu`, cảnh 256 px). Máy chỉ thấy khi gói ảnh trên thẻ được tạo lại (cùng v2.8.0).
- Flash: X3 96,7%, Plus 94,2%. Host test 2959 qua.

## H. Xem lại thêm (2026-12-10, PLAN 132)

Các màn chưa xem ở lần rà soát đầu, trên ba simulator. Simulator trước đó chụp sai hai chỗ (ảnh thu nhỏ trên Plus, ảnh
ngang bị cắt ở bề ngang màn dọc trên mọi máy); đã sửa trong fork (PLAN 135) nên ảnh ngang mới xem được.

- **Màn ngang** (X3, X4 Pro, Plus): ba ô Động phủ trong cột phải bị cắt chữ ("Linh...", "Luyệ...") - tên xuống chữ nhỏ,
  dòng phụ giữ từ cuối ("85%"); thẻ Công pháp bị cắt - xuống chữ nhỏ; dòng thời gian tu luyện ghép dòng kiếp thành
  hai dòng đè thanh tab (X4 Pro) - chỉ ghép khi vừa một dòng; thẻ Công pháp thò xuống thanh tab (X4 Pro) - linh căn
  tự thu gọn ở cả màn ngang; số trang "1/6" bị vạch kẻ của hàng cuối cắt (X3) - danh sách dài chừa một dòng cho số.
- **Ngày lễ** (thẻ thứ năm, thử bằng móc tạm giả ngày Trung thu): trên X3 linh căn bị đẩy xuống dưới phím và dòng
  Công pháp đè hàng Hỏa - linh căn xuống chữ nhỏ khi chật, công pháp thành một dòng hoặc nhường chỗ. Plus vừa.
- **Dòng Chiêu khóa** (móc tạm giả sách vừa đọc ở tầng 4, linh căn thấp): hiện đúng trên Động phủ và thẻ Công pháp.
- **Chuyển thế**: câu hỏi xác nhận, màn bão sét "Chân Tiên", Động phủ kiếp mới - đúng. Nhãn phím "Chuyển t..."
  trên X3 bị cắt: phím giờ ghi "Tái sinh" (`STR_VQ_REBIRTH_SHORT`), câu hỏi và màn bão giữ "Chuyển thế".
- **Thiên kiếp**: trận lôi kiếp (ảnh, nhật ký 4 dòng) đúng; màn đột phá thành công (ảnh bão, "Kết Đan", hai dòng) chụp
  được với một móc tạm cho lôi kiếp 1 HP: đúng. Màn thắng trận ghi "Thiên kiếp vào Nguyên Anh" vì cảnh giới đã lên:
  sửa, giờ ghi cảnh giới vừa vào. Ghi chú: save thử Trúc Cơ đại viên mãn với Băng Giao và ba pháp bảo Thượng phẩm
  (`VQ_EQUIP`) vẫn thua lôi kiếp vào Kết Đan (374 HP, ta 269) - save thử có linh thú cấp thấp, chưa phải lỗi cân bằng.
- Móc tạm (`CROSSINK_VQ_REVIEW`) đã gỡ, không commit.
