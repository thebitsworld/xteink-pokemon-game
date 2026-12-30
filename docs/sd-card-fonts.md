---
title: SD Card Fonts
nav_order: 4
---

# SD Card Fonts

Inkdex can load extra fonts from the SD card, including fonts that cover other
writing systems (Chinese/Japanese/Korean, Cyrillic, Greek, and more).

- **Every reader** can use `.cpfont` font packs. These are fonts converted for
  CrossInk, with one file per size.
- The **X4 Classic, X4 Pro and Metalio Plus** also read static TrueType (`.ttf`)
  and OpenType (`.otf`) files as they are, at any size from 8 to 22 pt: put a
  family's files in a folder of its own under `/.fonts` (see
  [Scalable Fonts](./scalable-fonts.md)). The X3 and X4 need `.cpfont` files.

The built-in font is Noto Sans Regular and Bold, with no italic faces: a book's
italics are drawn upright unless you read in an SD-card font that has them.

## Available Pre-Built Fonts

This firmware downloads its fonts from its own release-only repository,
[thebitsworld/xteink-pokemon-fonts](https://github.com/thebitsworld/xteink-pokemon-fonts/releases).
The [Fonts page](https://inkdex.thebitsworld.com/fonts.html) of the project site lists
them per reader, with a ZIP per family for copying to the SD card.

| Reader | Catalog | Sizes | ZIP |
|---|---|---|---|
| X3, X4, X4 Pro, X4 Classic | `fonts.json` | 8, 9, 10, 12, 14, 16, 18, 20 pt | `<Family>.zip` |
| Metalio E-Ink4 Plus (297 PPI) | `fonts-plus.json` | 16, 18, 20, 22, 24, 26, 28, 32 pt | `<Family>-plus.zip` |

The Plus reads only `fonts-plus.json` and always downloads its whole set, so it has
no **Download Font Size Range** setting.

### Publishing the font release (maintainers)

`lib/EpdFont/scripts/sd-fonts.yaml` lists the families; its `size_profiles` adds
the Plus's sizes. `build-sd-fonts.py` builds every family once at the union of
the sizes, then writes one catalog and one ZIP per size set
(`scripts/generate-font-manifest.py --size-profile`). All files share one release
folder, `sd-fonts-m<manifest>-b<cpfont>` (from `cpfont_version.py`), which is where
the firmware reads its catalog (`FontDownloadActivity.h`).

Run the **Fonts** workflow (`.github/workflows/release-fonts.yml`, by hand) to
build and publish; it replaces the files of that release. It needs the secret
`FONTS_REPO_TOKEN`: a fine-grained token with Contents read and write on the
fonts repository. The **Site** workflow runs after it and copies both catalogs
into the site. Locally (WSL, a Linux clone):

    python3 lib/EpdFont/scripts/build-sd-fonts.py --output-dir ~/fonts-out --clean \
      --manifest --base-url https://github.com/thebitsworld/xteink-pokemon-fonts/releases/download/sd-fonts-m1-b4/

When a published family changes, raise its `revision` in `sd-fonts.yaml`. **Download Fonts** offers an update only
when a file's size differs from the catalog, and cached chapters are laid out again only when a font file's header or
style table differs; new kerning values alone can leave both as they were. The revision changes the header and adds
that many bytes to the file. The release tag stays: a new one (another version in `cpfont_version.py`) is for a changed
file format, and released firmware would never look there. Compare the new files with the published ones first:
`python3 scripts/dev/compare_cpfonts.py <published> <new>` (needs numpy).

Publish only fonts whose license allows it (SIL OFL, Apache 2.0). Never publish
fonts taken from other devices, such as Bookerly.

## Converting Custom Fonts with CrossPoint's Font Builder

To make `.cpfont` packs from your own TrueType/OpenType fonts, use CrossPoint's
[Font Builder](https://crosspointreader.com/fonts).

The local `fontconvert_sdcard.py --intervals latin-ext` preset includes combining
accent marks (U+0300–U+036F). Regenerate older latin-ext packs from their original
source fonts to add these glyphs; the source font must contain them. Preserve the
source font license when distributing regenerated packs. Built-in and `reading`
presets already include this range and do not need regeneration for this fix.
The maintained `build-sd-fonts.py` pipeline adds `builtin`, so its existing packs
also already request these marks.

## Installing Fonts

There are three ways to install fonts:

### Option 1: Manual SD card copy (Fastest)

1.  Download a family's ZIP from the project site's
    [Fonts page](https://inkdex.thebitsworld.com/fonts.html) (pick your reader
    first: the Metalio Plus has its own sizes), or use `.cpfont` files you made.
    - If you downloaded a `.zip`, extract it first.
2.  Copy font family folders to one of two locations on your SD card:
    - `/.fonts/` - hidden folder (preferred; keeps the SD card tidy when
      hidden files are not shown on your device)
    - `/fonts/` - visible folder (use this if your computer hides folders that
      start with a dot and you would rather see it in your file manager)

    Both folders are checked when the reader starts and the results are
    combined: a family installed in `/fonts/` shows up even when `/.fonts/` also
    exists, and the other way round. If the same family name appears in both,
    the copy in `/.fonts/` wins and the duplicate in `/fonts/` is ignored. Put
    each font family in its own folder.

        SD Card Root/
        ├── .fonts/                     <- Hidden folder (preferred)
        │   └── Literata/
        │       ├── Literata_12.cpfont
        │       ├── Literata_14.cpfont
        │       ├── Literata_16.cpfont
        │       └── Literata_18.cpfont
        └── fonts/                      <- Visible folder (equally valid)
            └── Merriweather/
                ├── Merriweather_12.cpfont
                └── ...

>>>

3.  Insert the SD card and power on your Inkdex device. If it was already on,
    restart it so the new fonts are found.

### Option 2: Download from device

This option downloads pre-built `.cpfont` packs straight to the reader.

1. Go to **Settings > Reader > Font Options > Download Fonts**
2. Connect to Wi-Fi if asked
3. Browse the available font families and select one to download
4. Downloaded fonts appear in **Settings > Reader > Font Options > Font Family**

> [!NOTE]
> To change which font sizes are downloaded, change **Download Font Size Range**
> (in the same **Font Options** menu) _before_ downloading. The Metalio Plus has no
> such setting: it downloads 16 to 32 pt, 12 to 20 MB a family. When that is too
> much for the reader's Wi-Fi, copy the family's ZIP to the card (Option 1).

### Option 3: Upload via web browser

1. Start **File Transfer** (Library tab > **More**) and connect through **Join a Network** or **Create Hotspot**
2. Open the web address shown on the reader (see the [Web Server Guide](./webserver.md))
3. Open the **Fonts** tab
4. Select a folder containing one font family, then upload its `.cpfont` files.
   (The page offers `.ttf` and `.otf` uploads only on builds with scalable fonts,
   which this firmware does not have.)

## Menu Font

On the **X4 Classic, X4 Pro and Metalio Plus** the menus can use an installed
family too: **Settings > Display > UI font**. **Default** is the built-in Noto
Sans. Books are not affected; their font stays in **Reader > Font Options**.

- `.ttf` and `.otf` families work on all three. Regular is required; without a
  bold file, bold text is drawn as wider regular letters.
- A `.cpfont` family needs sizes that fit the menus: 10, 12, 14 and 16 pt on the
  X4 Classic and X4 Pro, 12, 14, 16 and 18 pt on the Plus. A missing size is
  replaced by the next smaller one, down to two thirds of it; 8, 10 and 12 pt are
  enough on the X4 readers. The pre-built Plus packs start at 16 pt and do not
  fit: use a `.ttf` there.
- Choosing a font copies Latin and Vietnamese letters into
  `/.crosspoint/ui-font.bin`, which can take a while for a `.ttf`. The reader
  uses only that copy, so choose the font again after replacing its files.
  Letters and symbols the font lacks, and other scripts, are drawn in the
  built-in and language fonts.
- When the copy is missing (another card, a damaged file), the menus are in Noto
  Sans and the setting says **choose again** next to the name.
- **UI text size** works with it. Line heights stay those of Noto Sans, so a font
  with very tall letters may touch the lines above. Lua apps keep Noto Sans.

The X3 and X4 do not have this setting: they have no PSRAM, and the letters need
more memory than those readers have free.

## Dictionary Fonts

EPUB books can use a different installed SD-card family for dictionary definitions.
Set it for all books in **Settings > Reader > Font Options > Dictionary Font**, or for
one book from the reader menu's font options. If a saved point size is no longer
available, Inkdex chooses the closest size from the dictionary family. When the
reader is low on memory, the dictionary may show in your reader font instead. This
is normal. See [Dictionary](./dictionary.md) for more.

Choose a font that includes pronunciation symbols if you use a dictionary.
Prepared dictionary fonts are available from [Inky](https://inky.crossink.dev/#downloads).

### Damaged font files

If the EPUB reader shows **Damaged font file**, a `.cpfont` file is damaged. Some characters may appear blank. Delete the font family folder and install it again. Clear the affected book’s reading cache if its spacing was built using the damaged font.
