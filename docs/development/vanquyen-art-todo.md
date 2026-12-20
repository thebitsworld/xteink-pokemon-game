---
title: Vạn Quyển art to draw
parent: Development
nav_order: 34
---

# Vạn Quyển: ảnh cần vẽ thêm (2026-12-09)

**Cập nhật 2026-12-10: cả 13 mục đã vẽ và có trong game** (mục 12 icon tháp và bế quan, mục 13 bản đồ bí cảnh, thêm cùng ngày) (inkdex `assets/game/src`, bản gốc trong `goc/src`). Mục
1-7 đã hiện trong game: tâm ma trong trận tâm ma kiếp, icon riêng của ba lò (Luyện đan, Phường thị),
đầu yêu vương trên hàng Bí cảnh (file `yeuvuong-<tên>-dau-icon`, để không đè ảnh yêu vương lớn), tông
môn, Tàng Kinh Các, bí tịch, vật phẩm nhiệm vụ. Mục 11 (trận pháp) vẽ lại với ba trận cùng ảnh cảnh
`tran-phap` (2026-12-10), đã hiện trong game. Mục 8-10: Trấn Yêu Tháp đã có trong game (cảnh
`tran-yeu-thap` trên đầu trang tháp), đệ tử đã có trong game (`de-tu` là cảnh trên trang Đệ tử và icon
của dòng Đệ tử trên trang Tông môn), linh điền đã có trong game (cảnh `linh-dien` trên đầu danh sách ô,
2026-12-10). Gói ảnh trên thẻ SD cần tạo lại (bản
release sau) thì máy mới có ảnh; thiếu ảnh mới thì màn hình dùng icon cũ.

Rà soát sau giao diện mới, lò đan, đốn ngộ, đạo tâm và tâm ma. Mọi ảnh code đang gọi đều đã có trong
gói ảnh (đối chiếu tên file với `~/vq-art/vanquyen`); danh sách dưới đây là **chỗ còn trống** hoặc
**đang dùng tạm ảnh khác**.

Cách dùng giống [vanquyen-art-prompts.md](vanquyen-art-prompts.md) ("How to use" và "After
drawing"): **mỗi prompt một chat mới**, đính kèm ảnh phong cách inkdex `assets/game/ref/phong-cach-01.webp`,
dán nguyên khối prompt, lưu ảnh đúng tên file ghi trên khối vào inkdex `assets/game/src/`, thêm vào
`manifest.json` (`sheet` với `names` như dòng "Tách thành", hoặc `sprite` cho ảnh vuông), chạy
`python tools/game_img.py all` trong inkdex rồi `scripts/generate_vanquyen_art.py` ở repo này.

Khác với các ảnh cũ: **ảnh mới chưa có chỗ trong code**. Khi ảnh về, cần thêm tên vào
`scripts/generate_vanquyen_art.py` (danh sách `ICONS` / `SCENES`) và cho màn hình gọi ảnh (ghi ở
dòng "Code cần làm" của từng mục).

Nếu ChatGPT vẽ sai: dùng các câu sửa trong "If ChatGPT gets it wrong" của file prompt cũ (giãn
khoảng cách giữa các icon, bỏ bóng và nền, chuyển hẳn sang ảnh xám).

---

## Phần 1: cho những gì đã có trong game

### 1. Tâm ma · lưu `tam-ma.webp` (**đã vẽ, có trong game**)

**Ở đâu:** trận tâm ma kiếp (trước Nguyên Anh, Hợp Thể, Phi Thăng). Hiện trận này không có hình,
chỉ có thẻ chữ.
**Kiểu:** vuông, như lôi kiếp; quay mặt sang phải.
**Code cần làm:** thêm `tam-ma` vào `SCENES` (1-bit 128 px, `tam-ma-nho1b`), và
`renderBattle` gọi `tam-ma-nho1b` khi `BattleKind::TamMa` (cạnh chỗ gọi `loi-kiep-nho1b`).

Nên đính kèm thêm ảnh nền Động phủ có đạo hữu (`dong-phu`) để tâm ma giống chính nhân vật.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A heart demon (inner demon) of a young cultivator: a dark mirror image of the
cultivator in the second attached picture, the same long black hair in a topknot
with a hairpin and the same layered hanfu robes, but its body made of swirling
black smoke that frays into wisps at the hem and sleeves, hollow glowing white
eyes, a cold faint smile, one hand raised in a sword-finger gesture, a thin
broken halo of dark mist behind its head, standing in a fighting stance, full
body, side view facing right, taking about two thirds of the frame with a wide
band of empty white around it, a clear readable silhouette, eerie but not
gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 128 px. Square image, 1024x1024. Match the style of the
first attached reference image.
```

### 2. Ba cấp lò đan · lưu `vatpham-lo-dan-cap.webp` (**đã vẽ, có trong game**)

**Ở đâu:** hàng Luyện đan (Bảo khố) và các hàng bán lò ở Phường thị. Hiện cả ba lò dùng chung icon
`lo-dan`.
**Tách thành:** `lo-dan-tho-thiet`, `lo-dan-thanh-dong`, `lo-dan-tu-kim`.
**Code cần làm:** thêm ba tên vào `ICONS` (48 px); hàng Luyện đan dùng icon của lò đang có, hàng
Phường thị dùng icon của lò đang bán.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of three separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Three chinese alchemy furnaces (dan lu), from humble to precious, each clearly
different in shape, in this order:
1. Tho Thiet Lo: a small rough cast-iron pot on three stubby legs, dented and
   plain, a simple flat lid, a thin wisp of smoke.
2. Thanh Dong Lo: a round bronze cauldron on three legs with two ring handles
   and a domed lid with a small finial, cloud patterns on its belly, a little
   fire glowing underneath.
3. Tu Kim Lo: a tall elegant tripod furnace of violet gold, a tiered pagoda-like
   lid, dragon-head handles, glowing inlaid gems, bright flames and rising
   spirit vapour.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 3. Năm yêu vương cỡ icon · lưu `yeuvuong-icon.webp` (**đã vẽ, có trong game**)

**Ở đâu:** năm hàng bí cảnh trên trang Bí cảnh. Bản thiết kế đã duyệt có chân dung yêu vương ở
đây, nhưng ảnh yêu vương 1-bit thu nhỏ còn 64 px thành mảng đen, nên hiện dùng tạm icon ngũ hành.
Ảnh này vẽ riêng cho cỡ nhỏ: chỉ phần đầu, nét to.
**Tách thành:** `yeuvuong-kim-giac-yeu-vuong`, `yeuvuong-thien-nien-thu-yeu`,
`yeuvuong-cuu-dau-thuy-xa`, `yeuvuong-viem-ma-bang`, `yeuvuong-hoang-tuyen-cu-hat`.
**Code cần làm:** thêm năm tên vào `ICONS` (48 px, thành `yeuvuong-<tên>-icon`); `buildBiCanhRows`
dùng icon này thay `he-<hệ>` khi có file.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of five separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px. The icons must NOT touch
or overlap: leave wide empty white space between them.

Five boss monster head portraits, head and shoulders only, facing right, big
bold features and few details so each stays recognisable when tiny, in this
order:
1. A demon wolf king with one huge curved golden horn on its brow and bristling
   iron-needle fur, bared sword-like fangs.
2. An ancient tree demon, a twisted face in its bark, glowing eyes, a crown of
   branches with hanging vines.
3. A water serpent demon with several fanged heads fanning out on long necks,
   fins on each head.
4. A fire roc demon bird head with a hooked beak and a crest of burning
   feathers.
5. A giant scorpion demon face with stone carapace, huge pincers raised beside
   it.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

---

## Phần 2: cho các ý đã duyệt nhưng chưa làm (dự kiến)

Mục 4-7 (ý 5, tông môn) **đã có trong game, vẽ được ngay**. Các ý 6-10 trong
[vanquyen-ideas.md](vanquyen-ideas.md) chưa có đề xuất chi tiết, nên tên, số lượng và chỗ đặt ảnh có
thể đổi: **chỉ nên vẽ phần đó sau khi đề xuất của ý được duyệt**; vẽ trước thì có thể phải vẽ lại. Ảnh cảnh vuông dùng như lò đan và Phường thị (1-bit 128 px trên đầu
danh sách).

### 4. Tông môn · lưu `tong-mon.webp` (ý 5, **đã có trong game**)

Code đã gọi `tong-mon-nho1b` (ảnh cảnh 128 px trên đầu trang Tông môn) và `tong-mon-icon`; tên đã có
trong `generate_vanquyen_art.py`. Chưa có ảnh thì trang không có ảnh.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A chinese cultivation sect gate on a mountain: a grand stone paifang archway
with curved tiled roofs, a blank plaque (no writing), long stone stairs leading
up to temple halls on misty peaks behind it, two small lanterns, no people,
front view, centered.

Plain pure white background, no ground, no shadow, no scenery beyond the gate
and its peaks, centered, character sprite. Square image, 1024x1024. Match the
style of the attached reference image.
```

### 5. Tàng Kinh Các · lưu `tang-kinh-cac.webp` (ý 5, **đã có trong game**)

Code đã gọi `tang-kinh-cac-nho1b` (ảnh cảnh trên đầu danh sách bí tịch) và `tang-kinh-cac-icon` (dòng
Tàng Kinh Các trên trang Tông môn); tên đã có trong `generate_vanquyen_art.py`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A chinese sect scripture library pavilion: a three-storey wooden tower with
curved roofs, its open front showing shelves stacked with bamboo scrolls and
thread-bound books, a few glowing scrolls floating in the air, a blank plaque
(no writing), no people, front view, centered.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. Square image, 1024x1024. Match the style of the attached
reference image.
```

### 6. Bí tịch · lưu `vatpham-bi-tich.webp` (ý 5, **đã có trong game**)

Tông môn đợt 2 đã làm (2026-12-09). **Vẽ được ngay**: danh sách Tàng Kinh Các gọi
`bi-tich-<hệ>-icon` (tên đã có trong `generate_vanquyen_art.py`); chưa có ảnh thì dùng icon của hệ.

**Tách thành:** `bi-tich-kim`, `-moc`, `-thuy`, `-hoa`, `-tho` (một cuốn mỗi hệ, khớp với điều kiện
linh căn theo hệ).

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of five separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Five secret technique manuals, each a closed thread-bound book with a blank
cover label (no writing), each wrapped in its own element, in this order:
1. Metal: a book with a sword lying across it and a coin clasp.
2. Wood: a book bound with a living vine and two leaves.
3. Water: a book with a wave curling around it and a droplet charm.
4. Fire: a book with flames licking its edges and an ember seal.
5. Earth: a book resting on a flat stone with a small mountain-shaped clasp.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 7. Vật phẩm nhiệm vụ theo phẩm · lưu `vatpham-nhiem-vu.webp` (ý 5, **đã có trong game**)

Tông môn đợt 1 đã làm (2026-12-09): ba loại, mỗi loại Hạ, Trung, Thượng phẩm. **Vẽ được ngay**: code
đã gọi các icon này (hàng nhiệm vụ, Nộp thêm, Phường thị) và `generate_vanquyen_art.py` đã có tên;
chưa có ảnh thì hàng không có icon.
**Tách thành:** `khoang-thach-1`, `khoang-thach-2`, `khoang-thach-3`, `yeu-cot-1`,
`yeu-cot-2`, `yeu-cot-3`, `linh-moc-1`, `linh-moc-2`, `linh-moc-3`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of nine separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Three crafting materials, each in three grades from plain to precious (the
higher the grade, the larger, more ornate and more radiant), in this order:
1-3. Spirit ore: a rough grey rock chunk; a rock with veins of shining crystal;
     a perfect faceted crystal ore glowing with light.
4-6. Demon bone: a plain small bone; a large carved horn-like bone; a glowing
     dragon-like bone with rune-like swirl patterns (no letters).
7-9. Spirit wood: a short plain branch; a polished branch with a few leaves; a
     radiant golden-grained log with a sprouting jade leaf.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 8. Trấn Yêu Tháp · lưu `tran-yeu-thap.webp` (ý 6, **đã có trong game**: cảnh `tran-yeu-thap-nho1b` trên đầu trang tháp)

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A demon-sealing pagoda: a tall many-storied stone pagoda with curved eaves on
every floor, heavy chains wrapped around it, small glowing talismans (blank, no
writing) on its doors, dark demonic mist leaking from the windows, storm clouds
around its spire, no people, front view, centered.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. Square image, 1024x1024. Match the style of the attached
reference image.
```

### 9. Đệ tử · lưu `de-tu.webp` (ý 7, **đã có trong game**: cảnh `de-tu-nho1b` trên trang Đệ tử, icon `de-tu-icon` trên trang Tông môn)

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A young sect disciple of a chinese cultivation sect: a teenage apprentice in
simple layered robes with a sash, hair in a small bun, holding a bamboo scroll
under one arm and bowing slightly with hands clasped in salute, eager and
respectful, full body, side view facing right.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. Square image, 1024x1024. Match the style of the attached
reference image.
```

### 10. Linh điền · lưu `linh-dien.webp` (ý 8, **đã có trong game**: cảnh `linh-dien-nho1b` trên danh sách ô)

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A small spirit herb garden: a terraced plot with neat rows of glowing spirit
herbs (a lingzhi mushroom, an icy lotus, a ginseng plant, a flame fruit bush, a
sword-leaf herb), a little stone spring channel watering it, a wooden fence and
a bamboo watering ladle, no people, slight top-down 3/4 view, centered.

Plain pure white background, no ground beyond the plot, no shadow, no scenery,
centered, character sprite. Square image, 1024x1024. Match the style of the
attached reference image.
```

### 11. Trận pháp · lưu `vatpham-tran-phap.webp` và `tran-phap.webp` (ý 9, **đã vẽ, có trong game**)

Code đã gọi `tran-tu-linh-icon`, `tran-ho-son-icon`, `tran-thanh-tam-icon` (dòng mỗi trận) và
`tran-phap-nho1b` (ảnh cảnh 128 px trên đầu trang Trận pháp); tên đã có trong
`generate_vanquyen_art.py`. Chưa có ảnh thì dòng và trang không có ảnh.
**Tách thành:** `tran-tu-linh`, `tran-ho-son`, `tran-thanh-tam` (theo thứ tự trái sang phải).

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of three separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, seen from slightly above.
The icons must NOT touch or overlap: leave wide empty white space between them.

Three magic formation arrays, each a glowing circle of concentric rings with
abstract swirl runes (no letters, no characters), in this order:
1. Spirit gathering array: rings with energy streams spiralling inward to a
   bright core, small spirit crystals at four points of the circle.
2. Mountain guarding array: a hexagonal ring with a translucent dome shield
   rising over it, small mountain-peak marks around the edge.
3. Clear heart array: a calm round ring with a lotus flower at its center and
   soft ripples spreading outward, a few small floating candle flames.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

Ảnh cảnh `tran-phap.webp` (vuông, như lò đan):

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A formation platform in a mountain cave dwelling: a round stone floor carved
with concentric rune rings (abstract swirls, no letters), small array flags on
poles at its edge, spirit stones set at four points glowing softly, a faint
dome of light over it, no people, slight top-down 3/4 view, centered.

Plain pure white background, no ground beyond the platform, no shadow, no
scenery, centered, character sprite. Square image, 1024x1024. Match the style
of the attached reference image.
```

### 12. Icon tháp và bế quan · lưu `vatpham-thap-be-quan.webp` (**đã vẽ, có trong game**)

**Ở đâu:** dòng **Trấn Yêu Tháp** cuối trang Bí cảnh (năm dòng bí cảnh phía trên có đầu yêu vương, dòng
tháp chưa có gì) và việc **Bế quan** trên trang một đệ tử (ba việc kia có icon thảo dược, yêu đan, linh
thạch). Code gọi `tran-yeu-thap-nho-icon` và `be-quan-icon`; tên đã có trong `ICONS` của
`generate_vanquyen_art.py`. Chưa có ảnh thì hai dòng không có icon.
**Tách thành:** `tran-yeu-thap-nho`, `be-quan` (theo thứ tự trái sang phải).

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of two separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px. The icons must NOT touch
or overlap: leave wide empty white space between them.

In this order:
1. A tall narrow demon-sealing pagoda tower seen from the front: many stacked
   tiers with upturned eaves, heavy iron chains wrapped around it, a glowing
   seal talisman on its door, a few dark wisps escaping from the top.
2. A young cultivator in secluded meditation, seen from the front: sitting
   cross-legged on a round straw cushion, eyes closed, hands resting in a
   meditation gesture, a soft ring of spirit energy circling the body.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 13. Bản đồ bí cảnh · lưu `vatpham-ban-do.webp` (**đã vẽ, có trong game**)

Từ rà soát màn hình ([vanquyen-ui-review.md](vanquyen-ui-review.md) C1). Tách thành `ban-do-ruong`,
`ban-do-linh-tuyen`, `ban-do-yeu-thu`, `ban-do-dao-huu` (manifest `grow` 7: ba vết vuốt rời nhau). Trên bản đồ ở
48 px (Plus) hoặc 32 px (X3, X4 Pro), cùng thảo dược và đầu yêu vương; prompt ở mục C1 của bản rà soát.

Ý 10 (tiết khí và lễ Tết) chưa cần ảnh riêng: dùng chữ trên thẻ Tu luyện như rằm và mùng một.

---

## Phần 3: hình tượng nữ (PLAN 199, 2026-12-20)

Người chơi chọn nam hay nữ. Bản nữ mặc **cùng bộ áo** với bản nam (áo giao lĩnh nhiều lớp, tay rộng, áo trong
sẫm, áo ngoài sáng, đai có ngọc bội âm dương tròn, ủng) để hai bộ ảnh hợp nhau; chỉ khác người. Ảnh nữ thiếu thì
game dùng ảnh nam, nên vẽ dần cũng được.

**Thứ tự vẽ:** 14.1 trước (tờ nhân vật), rồi đính kèm nó vào mọi ảnh sau để nhân vật giống nhau.

Ảnh nền hang Động phủ không có người (code ghép hình ngồi thiền lên), nên không cần vẽ lại. Các nền có người vẽ
liền (bão thiên kiếp, màn ngủ) thì **sửa trên ảnh cũ**: đính kèm ảnh cũ, bảo ChatGPT chỉ thay người, giữ nguyên
mọi thứ khác, như vậy nền giống hệt bản nam.

### 14.1. Tờ nhân vật nữ · lưu `tusi-nu-bang.webp`

**Đính kèm:** ảnh phong cách, và `tusi-bang.webp` (tờ nhân vật nam) làm mẫu bố cục.
**Tách thành** (manifest: `sheet`, `"name": "tusi"`, `"gamma": 1.2`): `dung-truoc-nu`, `dung-nghieng-nu`,
`thien-nu`, `ra-chieu-nu` (ra `tusi-thien-nu`, `tusi-ra-chieu-nu`).

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE adult woman cultivator, laid out exactly like the
second attached picture: four poses from left to right, the same size and
spacing, not touching. 1. standing, front view. 2. standing, side view facing
right. 3. meditating cross-legged, front view, hands resting on the knees.
4. a sword strike: lunging forward to the right, a straight sword in her right
hand, a swirl of white spiritual energy around the blade.

NOT chibi, NOT a child, NOT super-deformed: realistic adult proportions, about
7.5 heads tall, a small head and long legs, exactly the same height, scale and
proportions as the man in the second attached picture. The woman: about 25,
an adult face with mature features, calm and determined, long black hair with
the top part tied in a high bun held by a hairpin and the rest falling straight
down her back. A womanly adult figure: a fuller bust, a defined waist under the
sash, slightly wider hips. She wears the SAME clothes as the man: a layered
cross-collar hanfu robe with wide sleeves, a dark inner robe and a light outer
robe, a wide dark sash with a round yin-yang jade pendant at the front, dark
trousers and boots. The robes fully cover her, modest, nothing revealing.

Plain pure white background, no ground, no shadow, no scenery, no labels.
Wide landscape 3:2 image, 1536x1024. Match the style of the first attached
reference image.
```

Lần đầu (2026-12-20) ChatGPT vẽ thành chibi (đầu to, dáng trẻ con). Nếu vẫn bị, gửi tiếp trong cùng chat:

```
Redraw the same four poses, but NOT chibi and NOT a child: an adult woman of
about 25 with realistic adult proportions, about 7.5 heads tall, a small head,
long legs, an adult face with mature features. Exactly the same height, scale
and proportions as the man in the reference character sheet, so the two could
stand side by side. A womanly adult figure: a fuller bust, a defined waist under
the sash, slightly wider hips; the robes still fully cover her, modest, nothing
revealing. Keep her clothes, hair, hairpin, yin-yang pendant, sword and the
four poses as they are. Same grayscale pixel art style, white background.
```

### 14.2. Bão thiên kiếp, dọc · lưu `thien-kiep-nu-doc.webp`

**Đính kèm:** `thien-kiep-doc.webp` (ảnh cũ) và `tusi-nu-bang.webp`.
**Manifest:** `bg`, `"name": "thien-kiep-nu"`, `"landscape": "thien-kiep-nu-ngang.webp"`.

```
Edit the first attached picture. Replace the man standing on the rock with
the young woman from the second attached picture: the same pose (standing
firm, looking up at the storm, fists at her sides, robes and hair blown by
the wind), the same place, the same size. Keep EVERYTHING else exactly as it
is: the lightning storm, the glowing sphere around the figure, the rock, the
mountains, the clouds, the framing. Grayscale pixel art over ink wash, no
color, no text. Tall portrait 2:3 image, 1024x1536.
```

### 14.3. Bão thiên kiếp, ngang · lưu `thien-kiep-nu-ngang.webp`

**Đính kèm:** `thien-kiep-ngang.webp` (ảnh cũ) và `tusi-nu-bang.webp`. Chọn khung **ngang** nếu ô ảnh có.

```
Edit the first attached picture. Replace the man standing on the rock with
the young woman from the second attached picture: the same pose (standing
firm, looking up at the storm, fists at her sides, robes and hair blown by
the wind), the same place, the same size. Keep EVERYTHING else exactly as it
is: the lightning storm, the glowing sphere around the figure, the rock, the
mountains, the clouds, the framing. Grayscale pixel art over ink wash, no
color, no text. Wide landscape 3:2 image, 1536x1024.
```

### 14.4. Màn ngủ, dọc · lưu `ngu-nu-doc.webp`

**Đính kèm:** `ngu-doc.webp` (ảnh cũ) và `tusi-nu-bang.webp`.
**Manifest:** `bg`, `"name": "ngu-nu"`, `"landscape": "ngu-nu-ngang.webp"`.

```
Edit the first attached picture. Replace the man meditating on the rock with
the young woman from the second attached picture: the same pose (sitting
cross-legged, eyes closed, hands resting open on her knees, wisps of
spiritual energy around her), the same place, the same size. Keep EVERYTHING
else exactly as it is: the rock, the waterfall, the temple on the peak, the
mountains, the clouds, the framing. Grayscale pixel art over ink wash, no
color, no text. Tall portrait 2:3 image, 1024x1536.
```

### 14.5. Màn ngủ, ngang · lưu `ngu-nu-ngang.webp`

**Đính kèm:** `ngu-ngang.webp` (ảnh cũ) và `tusi-nu-bang.webp`. Chọn khung **ngang** nếu ô ảnh có.

```
Edit the first attached picture. Replace the man meditating on the rock with
the young woman from the second attached picture: the same pose (sitting
cross-legged, eyes closed, hands resting open on her knees, wisps of
spiritual energy around her), the same place, the same size. Keep EVERYTHING
else exactly as it is: the rock, the waterfall, the temple on the peak, the
mountains, the clouds, the framing. Grayscale pixel art over ink wash, no
color, no text. Wide landscape 3:2 image, 1536x1024.
```

### 14.6. Icon đạo hữu trên bản đồ · lưu `ban-do-dao-huu-nu.webp`

**Đính kèm:** ảnh phong cách, `vatpham-ban-do.webp` (bộ icon bản đồ: lấy icon thứ tư làm mẫu) và
`tusi-nu-bang.webp`.
**Manifest:** `sprite`, `"name": "ban-do-dao-huu-nu"`, `"gamma": 1.2`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

One game icon: the head and shoulders of the adult woman cultivator (about 25,
not chibi, not a child) from the
third attached picture, drawn exactly like the fourth icon (the man's head
and shoulders) in the second attached picture: the same framing, size, angle
and simple bold shapes. Her high bun with the hairpin and the cross-collar
robe clearly readable when shrunk to 32 px.

Plain pure white background, no shadow, no scenery, centered. Square image,
1024x1024. Match the style of the first attached reference image.
```

### 14.7. Tâm ma bản nữ · lưu `tam-ma-nu.webp`

**Đính kèm:** ảnh phong cách, `tam-ma.webp` (tâm ma bản nam) và `tusi-nu-bang.webp`.
**Manifest:** `sprite`, `"name": "tam-ma-nu"`, `"gamma": 1.2`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A heart demon (inner demon) of an adult woman cultivator (about 25, realistic adult
proportions, not chibi), drawn exactly like the
second attached picture (the same pose, size, smoke and framing) but as a dark
mirror image of the woman in the third attached picture: her long black hair
with the high bun and hairpin, the same layered hanfu robes, but her body made
of swirling black smoke that frays into wisps at the hem and sleeves, hollow
glowing white eyes, a cold faint smile, one hand raised in a sword-finger
gesture, a thin broken halo of dark mist behind her head, standing in a
fighting stance, full body, side view facing right, eerie but not gory, no
blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 128 px. Square image, 1024x1024. Match the style of the
first attached reference image.
```
