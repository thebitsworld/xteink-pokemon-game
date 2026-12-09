---
title: Vạn Quyển art prompts
parent: Development
nav_order: 33
---

# Vạn Quyển art prompts

The ChatGPT image prompts for the Vạn Quyển art, moved on 2026-12-09 from the inkdex repo's
`docs/hinh-can-lam.md` (items and scenes) and `docs/prompts-thu.md` (beasts and yêu vương), last
updated there on 2026-12-08. Only the text around the prompts is translated; **every prompt block is
kept exactly as it was pasted into ChatGPT**. The style rules and the pipeline are in
[vanquyen-art.md](vanquyen-art.md).

Pictures still to draw (the tâm ma, the lò đan tiers, small yêu vương icons, and drafts for the
approved ideas) are in [vanquyen-art-todo.md](vanquyen-art-todo.md).

Every picture below is drawn and in inkdex (2026-12-09). The prompts stay here to redraw one when
needed. **All paths on this page are in the inkdex repo** (`assets/game/ref/phong-cach-01.webp`,
`assets/game/src/`, `assets/game/src/manifest.json`, `assets/game/CREDITS.md`,
`tools/game_img.py`), except `scripts/generate_vanquyen_art.py`, which is in this repo.

## How to use

1. **One new chat per prompt.** Attach inkdex `assets/game/ref/phong-cach-01.webp` (the style
   reference).
2. Copy the whole block, paste it, send. The frame (landscape 3:2 for a sheet, square for a single
   picture) is written in the prompt.
3. Save the picture under the file name given above the block, in inkdex `assets/game/src/`.

Every beast faces right; the firmware mirrors it on the battle screen when needed. An icon sheet has
its items in one row, not touching; `game_img.py sheet` splits it left to right in the order of the
prompt.

**If ChatGPT gets it wrong**, send one of these in the same chat. For an icon sheet:

```
Same image, but move the icons further apart so there is clear white space between them.
```

```
Remove the shadows and any background, pure white background only.
```

```
Convert to pure grayscale, no color at all.
```

For a beast sheet:

```
Same image, but move the three stages further apart so there is clear white space between them.
```
```
Remove the ground, shadow and clouds, pure white background only.
```
```
Convert to pure grayscale, no color at all.
```

### After drawing

1. Put the file in inkdex `assets/game/src/` and add an entry to `manifest.json`: `sheet` with
   `names` as in the "Split into" line (for a beast sheet `["1", "2", "3"]`), `sprite` for a square
   picture. If a sheet splits into the wrong number of parts, add `"min_part": 0.03` or `"grow": 1`
   to its entry. Run `python tools/game_img.py all` in inkdex.
2. Add a line to inkdex `assets/game/CREDITS.md`, tool "ChatGPT (tạo ảnh)".
3. Run `scripts/generate_vanquyen_art.py` in this repo again. The firmware already looks for every
   item, scene, species and yêu vương in the game, so the art shows wherever it belongs once the file
   is there. Part names must match the "Split into" lines. A completely new species must first be
   added to `lib/VanQuyen`'s species table.

Grades (Hạ, Trung, Thượng, Cực phẩm of a pháp bảo) need no art of their own.

## The first prompts: style and content blocks

The first pictures (backgrounds, the cultivator, the first five linh thú, the eggs) were made on
2026-12-07 by joining a **style block** with a **content block**. The style block stays the same for
every picture, so the set matches. Image tools understand English best. Never put an artist's name,
a game, film or novel, or a copyrighted character's name in a prompt.

Style block:

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
chinese ink wash painting background, layered misty mountains fading into white
clouds, soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark
```

Content block, background (the last line is the landscape version, used instead of the portrait
line):

```
a young cultivator with long black hair in a topknot with a hairpin, layered
hanfu robes, meditating cross-legged on a rocky cliff edge, glowing spiritual
energy swirling around him, waterfall and a sect temple on a distant peak,
tall portrait 2:3 composition, subject in the center
(bản ngang: wide landscape 3:2 composition, subject in the center)
```

A landscape version of a background that has a portrait one: in a long chat ChatGPT tends to keep
the portrait frame. Open a **new chat** per background, attach its portrait version (and the style
reference if wanted), pick the **landscape** frame in the image box if the interface has one, and
paste the outpaint prompt:

```
Expand this image to a wide landscape 3:2 canvas (1536x1024). Keep the original
picture unchanged in the center at the same scale and extend the scenery to the
left and right in exactly the same style: grayscale pixel art over ink-wash
painting, white paper background, no color, no text, no frame.
```

If ChatGPT still returns a portrait frame, drop "expand" and ask for a redraw:
"Redraw this
same scene as a wide horizontal 3:2 image, 1536x1024, same style, subject in the
center."

Content block, linh thú (white background):

```
a spirit beast: [mô tả con thú], full body, side view facing right, standing,
plain pure white background, no ground, no shadow, no scenery, centered,
character sprite
```

The descriptions of the first five linh thú (drawn on 2026-12-07 as three-stage sheets):

- Kim Thử: `a small golden rat spirit holding an ancient square-holed coin, metal-like fur sheen`
- Phong Lang: `a lean wind wolf spirit with leaves swirling around its tail, howling`
- Băng Giao: `a serpentine water dragon spirit (jiao) with small horns and long whiskers, coiled over waves`
- Xích Diễm Điểu: `a phoenix-like fire bird spirit with flame-shaped feathers and a long flowing tail`
- Huyền Quy: `an ancient black tortoise spirit carrying a small mountain on its shell`

---

# Items and scenes

From inkdex `docs/hinh-can-lam.md`. Used on Bảo khố, Luyện đan, the Phường thị, the bí cảnh rows
and the battle screen (plan: "Art on the SD card").

## 1. Thảo dược (herbs) · save as `vatpham-thao-duoc.webp`

Split into: `thao-duoc-kim`, `-moc`, `-thuy`, `-hoa`, `-tho`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of five separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Five spirit herbs, in this order:
1. Kim Tinh Thao: a slender herb with sharp metallic sword-shaped leaves and a
   small shining star-like bud at the top.
2. Thanh Moc Chi: a lingzhi mushroom (reishi) with layered glossy caps and a
   curling stem, small leaves at its base.
3. Bang Tam Lien: a lotus flower with crystal-clear icy petals and a frosted
   seed pod in the center, a short stem.
4. Xich Viem Qua: a round spirit fruit with a flame-shaped leaf crown and a
   glowing ember pattern on its skin.
5. Hoang Tho Sam: a ginseng root shaped like a little person, earthy hairy
   roots and two leaves on top.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

## 2. Đan dược (pills) · save as `vatpham-dan.webp`

Split into: `dan-tu-khi`, `dan-linh-thu`, `dan-ho-mach`, `dan-boi-nguyen`, `dan-tay-tuy`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of five separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Five alchemy pills, each clearly different in shape and holder, in this order:
1. Tu Khi Dan: a round pill with swirling cloud lines of gathered energy
   around it.
2. Linh Thu Dan: a pill stamped with a small paw print, a tiny claw mark ring
   around it.
3. Ho Mach Dan: a pill wrapped in a thin line like a pulse or meridian, inside
   a small gourd-shaped bottle with a cork.
4. Boi Nguyen Dan: a pill sitting on a folded paper talisman (blank, no
   writing), a faint protective ring around it.
5. Tay Tuy Dan: a translucent pill with a visible spiral inside, two small
   droplets beside it.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

## 3. Pháp bảo (five sheets, one per element)

Each sheet has six items in the order Kiếm, Ấn, Thuẫn, Giáp, Ngoa, Châu. One kind has the same
shape in all five elements and only the motif changes, so the kind is seen first, then the element.

### 3.1. Canh Kim (Kim element) · save as `vatpham-phap-bao-kim.webp`

Split into: `phap-bao-kim-kiem`, `-an`, `-thuan`, `-giap`, `-ngoa`, `-chau`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of six separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Six magic treasures (fabao) of the same element, in this order:
1. Kiem: a straight flying sword, point up.
2. An: a square seal with a small beast-shaped knob on top.
3. Thuan: a round shield.
4. Giap: a set of lamellar chest armour.
5. Ngoa: a pair of cloud-tipped boots.
6. Chau: a single glowing pearl in a small claw-shaped holder.
All six share this element motif: polished metal, sharp angular edges, coin and blade patterns.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 3.2. Thanh Mộc (Mộc element) · save as `vatpham-phap-bao-moc.webp`

Split into: `phap-bao-moc-kiem`, `-an`, `-thuan`, `-giap`, `-ngoa`, `-chau`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of six separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Six magic treasures (fabao) of the same element, in this order:
1. Kiem: a straight flying sword, point up.
2. An: a square seal with a small beast-shaped knob on top.
3. Thuan: a round shield.
4. Giap: a set of lamellar chest armour.
5. Ngoa: a pair of cloud-tipped boots.
6. Chau: a single glowing pearl in a small claw-shaped holder.
All six share this element motif: carved wood and jade, leaf and vine patterns, small sprouting leaves.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 3.3. Huyền Thủy (Thủy element) · save as `vatpham-phap-bao-thuy.webp`

Split into: `phap-bao-thuy-kiem`, `-an`, `-thuan`, `-giap`, `-ngoa`, `-chau`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of six separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Six magic treasures (fabao) of the same element, in this order:
1. Kiem: a straight flying sword, point up.
2. An: a square seal with a small beast-shaped knob on top.
3. Thuan: a round shield.
4. Giap: a set of lamellar chest armour.
5. Ngoa: a pair of cloud-tipped boots.
6. Chau: a single glowing pearl in a small claw-shaped holder.
All six share this element motif: dark lacquer with wave patterns, water droplets and frost.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 3.4. Liệt Hỏa (Hỏa element) · save as `vatpham-phap-bao-hoa.webp`

Split into: `phap-bao-hoa-kiem`, `-an`, `-thuan`, `-giap`, `-ngoa`, `-chau`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of six separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Six magic treasures (fabao) of the same element, in this order:
1. Kiem: a straight flying sword, point up.
2. An: a square seal with a small beast-shaped knob on top.
3. Thuan: a round shield.
4. Giap: a set of lamellar chest armour.
5. Ngoa: a pair of cloud-tipped boots.
6. Chau: a single glowing pearl in a small claw-shaped holder.
All six share this element motif: red-gold bronze, flame-shaped edges, small embers.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

### 3.5. Hậu Thổ (Thổ element) · save as `vatpham-phap-bao-tho.webp`

Split into: `phap-bao-tho-kiem`, `-an`, `-thuan`, `-giap`, `-ngoa`, `-chau`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of six separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Six magic treasures (fabao) of the same element, in this order:
1. Kiem: a straight flying sword, point up.
2. An: a square seal with a small beast-shaped knob on top.
3. Thuan: a round shield.
4. Giap: a set of lamellar chest armour.
5. Ngoa: a pair of cloud-tipped boots.
6. Chau: a single glowing pearl in a small claw-shaped holder.
All six share this element motif: heavy stone and earthenware, mountain and rock patterns.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

## 4. Loose items (vật phẩm lẻ) · save as `vatpham-le.webp`

Split into: `yeu-dan`, `linh-thach`, `bua-ho-phap`.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of three separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 48 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Three items, in this order:
1. Yeu dan: a demon core, a round glossy bead with a slit-pupil eye pattern
   inside and a faint dark aura.
2. Linh thach: a cluster of three faceted spirit crystals, glowing softly.
3. Bua ho phap: a vertical paper talisman with a string tassel, decorated
   only with abstract swirl patterns, no letters, no characters.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

## 5. Lò đan (alchemy furnace) · save as `lo-dan.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A chinese alchemy furnace (dan lu): a round bronze cauldron on three legs with
two handles and a domed lid with a small finial, soft smoke and a little fire
glowing underneath, front view, centered.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. Square image, 1024x1024. Match the style of the attached
reference image.
```

## 6. Lôi kiếp (the thiên kiếp boss) · save as `loi-kiep.webp`

The boss before every breakthrough, of no element. Square, facing right like every beast (the
code mirrors it when needed).

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A heavenly tribulation spirit: a towering thunder dragon made of storm clouds
and branching lightning, its body coiling out of a dark swirling cloud vortex,
glowing white eyes, crackling lightning bolts for whiskers and claws, sparks
and small thunderbolts around it, majestic and terrifying, full body,
side view facing right, filling most of the frame. Not gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. Square image, 1024x1024. Match the style of the attached
reference image.
```

## 7. Lệnh thú (beast commands) · save as `chien-lenh.webp`

Split into: `lenh-ho-the`, `lenh-tro-cong`, `lenh-hop-kich`, `lenh-thu-phuc`. Small icons beside the
command names, readable at 32 px.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of four separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 32 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Four battle command icons, in this order:
1. Ho the (guard): a round shield with a small paw print in its center and a
   faint protective ring around it.
2. Tro cong (assist): a beast claw slash, three curved claw marks with a
   motion burst.
3. Hop kich (combo): a fist and a beast paw striking together, a bright star
   burst where they meet.
4. Thu phuc (tame): a glowing contract talisman circle, a ring of abstract
   swirl runes (no letters) with a small chain loop.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

## 8. The five element emblems · save as `ngu-hanh.webp`

Split into: `he-kim`, `he-moc`, `he-thuy`, `he-hoa`, `he-tho`. Used beside moves, linh căn and a
beast's element; readable at 24-32 px, so each is one simple shape.

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, clean 2 px dark outlines, no text, no logo, no signature,
no watermark.

An item sheet of five separate game icons for a chinese cultivation game,
arranged in a single row from left to right, each icon the same size, simple
bold shapes that stay readable when shrunk to 24 px, slight 3/4 view. The
icons must NOT touch or overlap: leave wide empty white space between them.

Five round element emblems of the chinese five phases (wu xing), each a
circle badge with one bold simple symbol inside, in this order:
1. Kim (metal): a sharp sword blade crossed with an ancient coin.
2. Moc (wood): a sprouting branch with three leaves.
3. Thuy (water): a single curling wave with a droplet.
4. Hoa (fire): a rising three-tongued flame.
5. Tho (earth): a mountain with two peaks over a flat stone.

Plain pure white background, no ground, no shadow, no scenery, no labels, no
numbers, no letters. Wide landscape 3:2 image, 1536x1024. Match the style of
the attached reference image.
```

## 9. Phường thị (market stall) · save as `phuong-thi.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background, clean 1-2 px dark
outlines, no text, no logo, no signature, no watermark.

A small chinese cultivation market stall: a wooden counter under a cloth
awning with hanging lanterns (blank, no writing), shelves of pill bottles,
spirit crystals, a basket of eggs and scrolls, a little abacus on the counter,
no people, front view, centered.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. Square image, 1024x1024. Match the style of the attached
reference image.
```

---

# Linh thú, thú quý, yêu thú and yêu vương

From inkdex `docs/prompts-thu.md`. Three-stage sheets in landscape 3:2; the yêu vương are square.
The first five linh thú have no block of their own (see "The first prompts" above).

### Thú quý (ngũ phương thần thú, landscape)

The five thú quý (2026-12-08): an egg now and then hatches its element's thú quý instead of the
common linh thú (odds by grade in the plan). They must look nobler and gentler than a common
linh thú.

#### T1. Bạch Hổ (Kim element) · save as `linhthu-bach-ho.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic. This is a rare divine beast: noble, calm and radiant, never evil.

Stage 1: a small white tiger cub with soft fur and faint silver stripes, big
bright eyes, oversized paws.
Stage 2: a lean young white tiger whose stripes look like engraved silver
runes, claws gleaming like polished metal, a calm proud gaze.
Stage 3: a majestic sacred white tiger, stripes shining like lines of light
on a blade, a ring of small floating swords behind its shoulders, a regal
mane of fur, serene and powerful.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### T2. Thanh Long (Mộc element) · save as `linhthu-thanh-long.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic. This is a rare divine beast: noble, calm and radiant, never evil.

Stage 1: a small baby eastern dragon coiled like a ribbon, leaf-shaped fins,
two tiny branch-like horn buds, big round eyes.
Stage 2: a young long-bodied eastern dragon, antlers like young branches with
a few leaves, scales shaped like leaves, long whiskers, floating in an S curve.
Stage 3: a majestic eastern dragon coiling through the air, antlers like an
old blossoming tree, mane like willow leaves, holding a glowing pearl in one
claw, petals and small swirl lines drifting around it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### T3. Huyền Vũ (Thủy element) · save as `linhthu-huyen-vu.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic. This is a rare divine beast: noble, calm and radiant, never evil.

Stage 1: a small baby tortoise with a smooth dark shell and a tiny snake
curled on its back, both with big eyes.
Stage 2: a tortoise with a hexagon shell carved with wave runes, a slim
serpent wrapped once around the shell, water drops around them.
Stage 3: a vast ancient tortoise with a shell like a dark mountain etched with
waves, a great serpent coiled around it with its head raised beside the
tortoise's head, a slow ring of flowing water around them.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### T4. Phượng Hoàng (Hỏa element) · save as `linhthu-phuong-hoang.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic. This is a rare divine beast: noble, calm and radiant, never evil.

Stage 1: a small fluffy phoenix chick with a crest of three flame-tipped
feathers, big bright eyes, stubby wings.
Stage 2: an elegant young phoenix with long tail plumes marked with eye
patterns like a peacock, wing edges like soft flames, a graceful neck.
Stage 3: a majestic phoenix with wings spread wide, five long flowing tail
plumes, a crown of flame feathers, embers and small sparks drifting around it,
radiant and noble (finer and grander than a common fire bird).

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### T5. Kỳ Lân (Thổ element) · save as `linhthu-ky-lan.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic. This is a rare divine beast: noble, calm and radiant, never evil.

Stage 1: a small qilin foal with a soft single horn bud, a body of tiny
amber scales, a curly mane, deer-like legs and little hooves.
Stage 2: a young qilin with a dragon-like head, one curved horn, a deer body
covered in stone-and-amber scales, a mane like flowing sand, hooves glowing
faintly.
Stage 3: a majestic qilin with a wise gentle face, a tall branching horn,
scales like polished amber and jade stone, a long mane and tail like drifting
sand, faint earth-light rising from its hooves.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

### Linh thú, second set (drawn, not used in the game)

#### Ngân Giáp Tê (Kim element) · `linhthu-ngan-giap-te.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic.

Stage 1: a tiny round baby pangolin spirit curled half into a ball, small
shiny metal-like scales, big curious eyes.
Stage 2: an adult pangolin spirit with overlapping silver armour scales edged
like blades, a long armoured tail, a small ancient coin hanging from its neck.
Stage 3: a huge majestic pangolin spirit beast, scales like polished sword
blades, a crest of metal spikes along its back, faint golden aura lines.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Thanh Lộc (Mộc element) · `linhthu-thanh-loc.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic.

Stage 1: a small spotted fawn spirit with tiny budding antlers that sprout two
little leaves, big gentle eyes.
Stage 2: a slender young deer spirit whose branching antlers grow leaves and
small plum blossoms, a few petals drifting around it.
Stage 3: a tall majestic stag spirit with vast tree-like antlers full of
blossoms and hanging vines, flowing mane, faint glowing leaf patterns on its
body.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Tuyết Hồ (Thủy element) · `linhthu-tuyet-ho.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic.

Stage 1: a fluffy fox kit spirit with one short tail that ends in a curl of
water, big round eyes.
Stage 2: an elegant fox spirit with three long tails made of flowing water and
ice crystals, frost patterns on its fur.
Stage 3: a large regal fox spirit with five sweeping tails of waves and
icicles, a small crescent mark on its forehead, snowflakes around it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Hỏa Kỳ Lân (Hỏa element) · `linhthu-hoa-ky-lan.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic.

Stage 1: a small chubby qilin cub spirit with a stubby single horn and a tiny
flame mane, scaled legs, playful pose.
Stage 2: a strong qilin spirit with dragon-like head, deer-like body covered in
scales, hooves wreathed in fire, a mane and tail of flames.
Stage 3: a towering majestic qilin spirit beast, a long antler-like horn,
blazing flame mane and tail streaming behind, embers rising around it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Thạch Viên (Thổ element) · `linhthu-thach-vien.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE spirit beast in three growth stages, drawn left to
right in a single row, all at the same art quality, the same creature clearly
recognisable in every stage, each stage full body, side view facing right,
standing. The three figures must NOT touch or overlap: leave a wide band of
empty white between them. Stage 1 small, stage 2 medium, stage 3 large and
majestic.

Stage 1: a small baby ape spirit with patches of pebble-like stone on its
shoulders and back, sitting upright, wide eyes.
Stage 2: a muscular ape spirit with rocky stone plates on its arms and back,
moss in the cracks, knuckles on the ground.
Stage 3: a giant stone ape spirit beast, body like a cliff with crystal
shards growing from its shoulders, glowing cracks, standing tall and
powerful.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

### Yêu thú, Kim and Mộc

#### Kim Đao Đường Lang (Kim element) · `yeuthu-kim-dao-duong-lang.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small praying mantis demon with two little sickle arms of bright
metal, oversized eyes.
Stage 2: a large mantis demon with long sword-blade forearms, armoured
segmented body with steel sheen, raised in a striking stance.
Stage 3: a huge ancient mantis demon, four blade arms like curved sabres,
jagged metal wings half open, scars on its carapace.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Thiết Bối Hùng (Kim element) · `yeuthu-thiet-boi-hung.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a stocky bear cub demon with a few iron plates on its back, small
claws like nails.
Stage 2: a big bear demon whose back is covered in riveted iron armour plates,
claws like iron hooks, roaring.
Stage 3: a colossal iron-backed bear demon standing on its hind legs, armour
plates like a fortress wall, chains wrapped around its forearms.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Kim Sí Ưng (Kim element) · `yeuthu-kim-si-ung.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small fierce eaglet demon with stubby wings whose feathers end in
metal tips, sharp hooked beak.
Stage 2: a large eagle demon with wings of overlapping blade-like metal
feathers, talons like daggers, wings spread wide.
Stage 3: a giant eagle demon king of the sky, wingspan of sword feathers, a
crest of spikes, golden glowing eyes, hovering mid-strike.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Ngân Giác Ngưu (Kim element) · `yeuthu-ngan-giac-nguu.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a young calf demon with two short silver horns, metal rings on its
legs, stamping a hoof.
Stage 2: a heavy bull demon with long gleaming silver horns, steel-plated
shoulders, steam snorting from its nostrils, lowering its head to charge.
Stage 3: a massive bull demon with huge forward-curving silver horns like
spears, armour of metal plates, cracked silver hide, charging pose.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Thanh Mãng (Mộc element) · `yeuthu-thanh-mang.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small green snake demon with leaf-shaped scales and a forked
tongue, coiled and hissing.
Stage 2: a thick python demon with bark-textured scales, vines and moss along
its body, mouth open showing fangs, raised to strike.
Stage 3: an enormous ancient python demon, body like a twisted tree trunk with
branches and leaves growing from it, a horn-like ridge on its head.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Đằng Yêu Chu (Mộc element) · `yeuthu-dang-yeu-chu.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small spider demon with a leafy body and thin vine legs, many
little glowing eyes.
Stage 2: a large spider demon whose legs are thorny vines, a body like a
seed pod with a skull-like pattern, threads of web like roots.
Stage 3: a giant ancient spider demon, legs like gnarled tree roots, flowers
and thorns on its back, long silk strands hanging from it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Lâm Trư (Mộc element) · `yeuthu-lam-tru.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a striped wild boar piglet demon with tiny tusks and leaves stuck in
its bristles.
Stage 2: a big wild boar demon with curved tusks, moss and ferns growing on
its back, bristles like thorns, pawing the air.
Stage 3: a huge ancient boar demon with massive branching tusks like roots,
a back covered in a small forest of shrubs, charging pose.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### Độc Phong (Mộc element) · `yeuthu-doc-phong.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small hornet demon with leaf-vein wings and a short stinger,
striped body.
Stage 2: a large hornet demon the size of a dog, sharp mandibles, thorn-like
stinger dripping, wings like dry leaves, hovering.
Stage 3: a giant queen hornet demon with a long armoured abdomen, crown of
thorns on its head, four tattered leaf wings, hovering menacingly.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

### Yêu thú, Thủy

#### 1. Hắc Thủy Ngạc · save as `yeuthu-hac-thuy-ngac.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small dark crocodile demon hatchling with water dripping from its
jaws, ridged back.
Stage 2: a long black crocodile demon with heavy armoured scales, jaws open
with rows of teeth, water splashing around its feet.
Stage 3: a colossal ancient crocodile demon, spiked ridges like reefs, barnacles
on its scales, a wave curling over its back, jaws gaping.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 2. Hàn Băng Thiềm · save as `yeuthu-han-bang-thiem.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small warty toad demon with frost crystals on its back, bulging
eyes.
Stage 2: a big toad demon with icicles hanging from its chin, a frozen
crystal-covered back, cheeks puffed to spit freezing breath.
Stage 3: a huge ancient toad demon with a back like a glacier of jagged ice,
cold mist pouring from its wide mouth, a third eye on its forehead.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 3. Thủy Mẫu Yêu · save as `yeuthu-thuy-mau-yeu.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small floating jellyfish demon with a translucent bell and a few
stinging tentacles, two dark eyes.
Stage 2: a large floating jellyfish demon with a ghostly face pattern on its
bell and many long trailing tentacles with barbs, drifting in the air.
Stage 3: a giant ancient jellyfish demon hovering, a crown-like frilled bell,
dozens of whip tentacles, small water orbs orbiting it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 4. Băng Tê Ngưu · save as `yeuthu-bang-te-nguu.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small rhino calf demon with a stubby ice horn and frosted skin.
Stage 2: a heavy rhino demon with a long horn of ice, armour plates crusted
with frost, cold breath from its nostrils, head lowered.
Stage 3: a massive rhino demon with a huge crystal ice horn and a second horn
behind it, glacier plates on its back, frozen spikes along its spine, charging.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

### Yêu thú, Hỏa

#### 5. Hỏa Diện Hầu · save as `yeuthu-hoa-dien-hau.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small monkey demon with a burning red-hot face (shown as bright
glow), a flame at the tip of its tail, mischievous grin.
Stage 2: a lanky monkey demon with fur like flickering flames, a fiery face
with fangs, holding a burning stick, crouched to leap.
Stage 3: a large ape-like fire monkey demon, a mane of roaring flames, fire
pouring from its mouth, long arms with burning claws.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 6. Liệt Diễm Sư · save as `yeuthu-liet-diem-su.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small lion cub demon with a tiny mane of flames and glowing paws.
Stage 2: a powerful lion demon with a mane of blazing fire, ember-lit eyes,
paws leaving sparks, roaring.
Stage 3: a giant lion demon with a towering mane of inferno, horns of flame,
cracks of glowing magma in its body, mid-roar.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 7. Hỏa Nha · save as `yeuthu-hoa-nha.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small crow demon with smouldering feathers and ember eyes, perched
with wings half spread.
Stage 2: a large crow demon whose wing feathers end in flames, a hooked beak
glowing, trailing smoke.
Stage 3: a huge crow demon with wings of fire spread wide, a burning crest,
long fiery tail feathers, ash swirling around it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 8. Dung Nham Tích · save as `yeuthu-dung-nham-tich.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small lizard demon with cracked rock skin and glowing magma lines,
tongue flicking.
Stage 2: a big salamander demon with a back of volcanic rock plates, lava
dripping from its jaws, glowing cracks along its body.
Stage 3: a giant lava lizard demon like a small volcano, smoking vents on its
back, molten cracks across its body, jaws full of fire.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

### Yêu thú, Thổ

#### 9. Sa Trùng · save as `yeuthu-sa-trung.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small segmented sandworm demon rearing up, a round mouth with tiny
teeth, sand trickling off it.
Stage 2: a large armoured sandworm demon with rocky segments, a gaping round
maw of spiral teeth, rearing high.
Stage 3: a colossal ancient sandworm demon with stone plates and spikes, a
huge flower-like opening mouth with rings of teeth, sand pouring from it.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 10. Thổ Long · save as `yeuthu-tho-long.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small wingless earth drake demon hatchling with rocky scales and
two stubby horns.
Stage 2: a heavy wingless earth drake demon with boulder-like armour, thick
legs, a spiked tail, growling.
Stage 3: a massive ancient earth drake demon with a back like a mountain
ridge, stone horns, crystal veins, stomping.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 11. Bàn Sơn Tượng · save as `yeuthu-ban-son-tuong.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small elephant calf demon with stone-plated skin and short tusks.
Stage 2: a big elephant demon with rocky armour, long cracked tusks, raising
its trunk to trumpet.
Stage 3: a colossal elephant demon with a small rocky hill and boulders on its
back, huge tusks like stone pillars, trunk raised.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

#### 12. Động Huyệt Bức · save as `yeuthu-dong-huyet-buc.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
soft diffused light, high contrast subject against a light background,
clean 1-2 px dark outlines on characters, no text, no logo, no signature,
no watermark.

A character sheet of ONE wild demon beast (yao beast) in three growth stages,
drawn left to right in a single row, the same creature clearly recognisable in
every stage, each stage full body, side view facing right, in a fierce hostile
pose. Wild and dangerous: narrowed glowing eyes, bared fangs or claws, dark
markings, darker overall tone than a friendly spirit beast, but not gory, no
blood. The three figures must NOT touch or overlap: leave a wide band of empty
white between them. Stage 1 small young beast, stage 2 grown beast, stage 3
huge ancient beast.

Stage 1: a small cave bat demon with oversized ears, leathery wings and tiny
fangs, wings spread.
Stage 2: a large bat demon with stone-grey wings, clawed thumbs, glowing eyes
and long fangs, swooping.
Stage 3: a giant cave bat demon with a wingspan of tattered stone-like wings,
stalactite spikes on its back, a screeching open mouth.

Plain pure white background, no ground, no shadow, no scenery, no clouds under
the feet, no labels, no numbers. Faces and eyes drawn with bold dark lines so
they stay readable when shrunk to 256 px. Wide landscape 3:2 image, 1536x1024.
Match the style of the attached reference image.
```

### Yêu vương, Kim (square)

#### 13. Kim Giác Yêu Vương (Kim element) · save as `yeuvuong-kim-giac-yeu-vuong.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background,
clean 1-2 px dark outlines, no text, no logo, no signature, no watermark.

A single boss monster: a giant demon wolf king with one huge curved golden horn on its brow, fur like bristling iron needles, armour of riveted metal plates, sword-like fangs and claws, broken chains hanging from its neck, full body, side view facing right, towering and
menacing, taking about two thirds of the frame with a wide band of empty white
around it on every side, a clear readable silhouette, only a faint thin aura,
not gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 256 px. Square image, 1024x1024.
Match the style of the attached reference image.
```

### Yêu vương, Mộc, Thủy, Hỏa, Thổ (square)

#### 14. Thiên Niên Thụ Yêu (Mộc element) · save as `yeuvuong-thien-nien-thu-yeu.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background,
clean 1-2 px dark outlines, no text, no logo, no signature, no watermark.

A single boss monster: an ancient walking tree demon with a twisted face in its trunk, root legs, branch arms with thorny claws, glowing eyes, vines hanging from its crown, full body, side view facing right, towering and
menacing, filling most of the frame, intricate detail, a dark aura of spiritual
energy around it, but not gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 256 px. Square image, 1024x1024.
Match the style of the attached reference image.
```

#### 15. Cửu Đầu Thủy Xà (Thủy element) · save as `yeuvuong-cuu-dau-thuy-xa.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background,
clean 1-2 px dark outlines, no text, no logo, no signature, no watermark.

A single boss monster: a giant nine-headed water serpent demon rising from a swirl of water (the water belongs to its body), each head with fangs and fins, full body, side view facing right, towering and
menacing, filling most of the frame, intricate detail, a dark aura of spiritual
energy around it, but not gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 256 px. Square image, 1024x1024.
Match the style of the attached reference image.
```

#### 16. Viêm Ma Bằng (Hỏa element) · save as `yeuvuong-viem-ma-bang.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background,
clean 1-2 px dark outlines, no text, no logo, no signature, no watermark.

A single boss monster: a colossal fire roc demon bird with burning wings spread wide, a hooked beak, talons like molten iron, feathers trailing flames, full body, side view facing right, towering and
menacing, filling most of the frame, intricate detail, a dark aura of spiritual
energy around it, but not gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 256 px. Square image, 1024x1024.
Match the style of the attached reference image.
```

#### 17. Hoàng Tuyền Cự Hạt (Thổ element) · save as `yeuvuong-hoang-tuyen-cu-hat.webp`

```
detailed grayscale pixel art, modern 16-bit style, monochrome, no color,
dramatic lighting, high contrast subject against a light background,
clean 1-2 px dark outlines, no text, no logo, no signature, no watermark.

A single boss monster: a gigantic armoured scorpion demon with stone carapace, huge pincers, a segmented tail ending in a crystal stinger, rocks embedded in its shell, full body, side view facing right, towering and
menacing, filling most of the frame, intricate detail, a dark aura of spiritual
energy around it, but not gory, no blood.

Plain pure white background, no ground, no shadow, no scenery, centered,
character sprite. The face and eyes drawn with bold dark lines so they stay
readable when shrunk to 256 px. Square image, 1024x1024.
Match the style of the attached reference image.
```
