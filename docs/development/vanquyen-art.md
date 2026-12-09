---
title: Vạn Quyển art (style and pipeline)
parent: Development
nav_order: 32
---

# Vạn Quyển art (style and pipeline)

The style guide for the Vạn Quyển art, moved on 2026-12-09 from the inkdex repo's
`docs/game-art.md` (style decided 2026-12-07), and how the art gets from inkdex onto the SD card.
The game design is in [vanquyen-design.md](vanquyen-design.md); which file each screen draws is in
[vanquyen-plan.md](vanquyen-plan.md), "Art on the SD card". The ChatGPT prompts for every picture
are in [vanquyen-art-prompts.md](vanquyen-art-prompts.md).

The art sources, the conversion tools and the credits stay in the inkdex repo (`assets/game/`,
`tools/`). This repo has only the last step, `scripts/generate_vanquyen_art.py`, and its output is
never committed.

## Style

**Detailed grayscale pixel art on ink-wash backgrounds.** The reference picture: a cultivator
meditating on a cliff, layered rocky mountains sinking into clouds behind him, a waterfall, a sect
temple on a peak, linh khí curling around him like a ribbon of smoke.

- **Characters and beasts** in modern pixel art: visible pixels but rich detail, bold 1-2 px dark
  outlines to stand out from the background.
- **Backgrounds** like an ink-wash painting: mountain layers fade as they recede, white cloud and
  mist between them, plenty of white paper.
- **Linh khí** as thin bright curling bands, lighter than the background.
- **Light** soft, no hard shadows.

## Rules for e-ink

The X4 Pro, X4 and X3 show 4 gray levels and fast refresh is black and white; the Metalio Plus
shows 16 levels. So:

1. **Dark subject, light background.** The character or beast is the darkest, most contrasted part
   of the picture; the background stays in the light half of the gray scale.
2. **No wide mid-gray areas.** At 4 levels a large gray area dithers into a dot grid. Use white
   (cloud, mist) or a clearly dark area.
3. **Faces readable at 256 px.** Eyes, brows and mouth are bold lines, not a slight change of gray.
4. **No text, logo, signature or watermark in a picture.** The firmware draws all text in its own
   font, so a language change needs no new art.
5. **Draw in gray from the start.** A color picture still converts, but two different colors can
   end up the same gray and lose detail.

## The cultivator and the beasts

The cultivator must look the same in every picture. A **character sheet** came first (standing
front, side, meditating, sword strike: inkdex `src/tusi-bang.webp`), and every later picture used it
as reference. The cultivator: a young man, long black hair in a high topknot with a hairpin and the
rest falling down his back; a layered cross-collar robe with wide sleeves, dark inner robe, light
outer robe; a belt with a round jade pendant; a calm face.

Each beast is one sheet of three growth stages (forms 1-3, by level), the same creature and
markings in each, bigger and more detailed as it grows. Linh thú and thú quý look noble and gentle;
yêu thú darker and fierce, never gory. Every beast faces right; the firmware mirrors when needed.

## Source sizes

| Kind | Source | Notes |
|---|---|---|
| Full-screen backgrounds (Động phủ, sleep screen, thiên kiếp, battle) | **Two versions:** portrait 2:3 (1024×1536) and landscape 3:2 (1536×1024), ChatGPT's two largest frames | The subject in the middle, at least 1/6 from every edge, so 3:5 (X4 Pro), 2:3 (X3) and 9:16 (Metalio) crops work in both orientations. Without a landscape version the tool crops the portrait one and loses a lot at the top and bottom |
| Cultivator, beasts, yêu vương, scenes | Square 1024×1024 or a 3:2 sheet, **pure white background** | No ground, shadow or cloud under the feet: the tool makes the white connected to the edges transparent |
| Icons (items, elements, commands) | A 3:2 sheet of icons in one row, white background | Simple shapes, readable at 48 px (32 px for battle icons, 24 px for elements) |

Getting a landscape version of a portrait background from ChatGPT: open a **new chat** per
background, attach the portrait version, pick the landscape frame if the interface offers it, and
ask it to extend the canvas (the outpaint prompt is in
[vanquyen-art-prompts.md](vanquyen-art-prompts.md)). Until a landscape version exists, `"landscape":
"pad"` in the manifest (or `--landscape-src pad`) builds one from the portrait picture with white
mist fading in at both sides.

## File naming

In inkdex `assets/game/src/` (lower case, no diacritics, words joined by `-`):

| Pattern | What |
|---|---|
| `<scene>-doc.webp`, `<scene>-ngang.webp` | Backgrounds, portrait (dọc) and landscape (ngang): `dong-phu`, `ngu`, `thien-kiep`, `nen-tran-danh` |
| `linhthu-<species>.webp` | A linh thú or thú quý sheet, three stages |
| `yeuthu-<species>.webp` | A yêu thú sheet, three stages |
| `yeuvuong-<slug>.webp` | A yêu vương, one square picture |
| `vatpham-<group>.webp` | An icon sheet (herbs, pills, pháp bảo per element, loose items) |
| `trung.webp`, `tusi-bang.webp` | The five eggs; the cultivator's sheet |
| `lo-dan.webp`, `loi-kiep.webp`, `phuong-thi.webp`, `chien-lenh.webp`, `ngu-hanh.webp` | Single scenes and the battle and element icon sheets |

`<species>` and `<slug>` are the slugs of `lib/VanQuyen`'s species table and yêu vương names (for
example `kim-thu`, `xich-diem-dieu`, `cuu-dau-thuy-xa`). A sheet's parts get the names in the
"Split into" lines of [vanquyen-art-prompts.md](vanquyen-art-prompts.md) (for example
`phap-bao-kim-kiem`), which the firmware looks for; keep them, and the element and kind orders, as
they are.

On the SD card the names are those of the plan's table: `<name>-<width>.bmp`, with suffixes for the
size and depth (`-1b`, `-nho`, `-nho1b`, `-icon`, `-icon32`) and `-ngang` for landscape backgrounds.

## From inkdex to the SD card

1. **Draw** in ChatGPT with the prompts, save the picture in inkdex `assets/game/src/` (compressed
   WebP; the original PNG goes to `assets/game/goc/`), add an entry to `assets/game/src/manifest.json`
   (`bg`, `sprite` or `sheet` with `names`) and a line to `assets/game/CREDITS.md`.
2. **Convert** in inkdex: `python inkdex/tools/game_img.py all` (needs Pillow) writes `.ixi` files per
   device into `assets/game/build/<name>/`: backgrounds as `x4pro-portrait-2bit.ixi`,
   `x4pro-landscape-2bit.ixi`, `x3-...`, `metalio-portrait-4bit.ixi`, plus 1-bit versions; sprites
   with a transparency mask, 256 px on the X3 and X4 Pro, 352 px on the Metalio. The tones are
   stretched, lightly sharpened, then dithered with Floyd-Steinberg for 4 and 16 levels and Atkinson
   for 1 bit (fewer stray dots on faces and sky). Sprites get `--gamma 1.6` by default to darken
   mid-tones against light backgrounds. `game_img.py sheet` splits a sheet into its parts by the
   white space between them, left to right. The `.ixi` format is described at the top of the
   script. `inkdex/tools/game_art.py` made the temporary SVG set and `inkdex/tools/game_balance.py`
   the first balance tables (superseded by `VanQuyenPace` here).
3. **Build the BMPs** here:

   ```
   python3 scripts/generate_vanquyen_art.py --build ../inkdex/assets/game/build --out vanquyen-art-output
   ```

   `--build` is the inkdex `assets/game/build` folder, `--out` the folder that gets `vanquyen/`. The
   script composites the cultivator onto the cave (the renderer leaves white pixels transparent, so
   sprites cannot cover a background on the device), cuts the storm windows and white text bands,
   and writes every file for three widths: **480** (X4 Pro, X4), **528** (X3) and **684** (Metalio
   Plus). The width is the portrait one, also for the landscape files. The X4 Pro and X3 get 2-bit
   BMPs; the Metalio Plus gets 4-bit backgrounds and beasts from inkdex's 4-bit Metalio art, and the
   X4 Pro's 1-bit files and icons. A species or item not drawn yet in inkdex is skipped.
4. **Copy** `vanquyen-art-output/vanquyen/` to the SD card root as `/vanquyen/` (or to `fs_/` for
   the simulator). Without the files every screen falls back to text.

The released art is the ZIP `xteink-pokemon-vanquyen-art.zip`, not git (see
[Third-party assets](../third-party-assets.md)).

## Credits and rights

Only art that may be used and distributed with the firmware goes in: drawn by the owner, given by
an artist, or made with a tool whose terms allow it (commercial use included). Nothing from the web
without a clear source.

| Art | Made by | Date | Licence |
|---|---|---|---|
| Style reference `ref/phong-cach-01.webp` | Repo owner, ChatGPT image generation | 2026-12-07 | User-generated; OpenAI's terms let the user use it, commercially too |
| Cultivator sheet, backgrounds (Động phủ, sleep, thiên kiếp, battle; portrait and landscape), eggs, first five linh thú | Repo owner, ChatGPT image generation | 2026-12-07 | as above |
| Twenty yêu thú, second linh thú set, four yêu vương | Repo owner, ChatGPT image generation | 2026-12-08 | as above |
| Five thú quý, Kim Giác Yêu Vương, every item and scene (herbs, pills, 30 pháp bảo, loose items, lò đan, lôi kiếp, battle commands, elements, Phường thị) | Repo owner, ChatGPT image generation | 2026-12-09 | as above |
| Original PNGs of all of the above (`goc/`) | Repo owner, ChatGPT image generation | 2026-12-07 to 2026-12-09 | as the matching WebP |
| Temporary ink-wash SVG set (`svg/`, five beasts, cultivator, element badges, two mock screens) | Claude, generated by `inkdex/tools/game_art.py` | 2026-12-07 | as the inkdex repo; placeholders only |

AI-generated pictures may not be protected by copyright, so others could copy them too; for open
source firmware that does not matter. The full list, one line per source file, is inkdex
`assets/game/CREDITS.md`.

The original PNGs, exactly as ChatGPT exported them, stay in inkdex `assets/game/goc/` as an
archive (`goc/README.md` lists each with the name ChatGPT gave it). The game never reads them;
redraw or recompress from there.
