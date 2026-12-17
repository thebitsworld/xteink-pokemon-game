#!/bin/bash

set -e

cd "$(dirname "$0")"

case "${1:-}" in
  ""|--ui-only) ;;
  *) echo "Usage: $0 [--ui-only]" >&2; exit 2 ;;
esac

SYMBOLS_FONT="../builtinFonts/source/NotoSymbols/NotoSansSymbols-Regular.ttf"
PHM_FONT="../builtinFonts/source/NotoSansCJKsc/NotoSansCJKsc-Regular.otf"

# Additional Unicode intervals to include beyond the default Latin/Cyrillic/math set.
# 0x2669-0x266F: Music notes and accidentals (♩♪♫♬♭♮♯)
# 0x03BB: Greek lambda (λ)
# 0x0410-0x0414, 0x0418, 0x041B, 0x041D-0x0423, 0x0425, 0x0427,
# 0x042B-0x042C, 0x042E-0x0432, 0x0434-0x0435, 0x0437, 0x043A,
# 0x043D-0x043E, 0x0440, 0x0442, 0x0446, 0x044C, 0x044E: Cyrillic subset
# 0x2113: Script small l (ℓ)
COMMON_FALLBACK_INTERVALS=(
  --additional-intervals 0x03BB,0x03BB
  --additional-intervals 0x0410,0x0414
  --additional-intervals 0x0418,0x0418
  --additional-intervals 0x041B,0x041B
  --additional-intervals 0x041D,0x0423
  --additional-intervals 0x0425,0x0425
  --additional-intervals 0x0427,0x0427
  --additional-intervals 0x042B,0x042C
  --additional-intervals 0x042E,0x0432
  --additional-intervals 0x0434,0x0435
  --additional-intervals 0x0437,0x0437
  --additional-intervals 0x043A,0x043A
  --additional-intervals 0x043D,0x043E
  --additional-intervals 0x0440,0x0440
  --additional-intervals 0x0442,0x0442
  --additional-intervals 0x0446,0x0446
  --additional-intervals 0x044C,0x044C
  --additional-intervals 0x044E,0x044E
  --additional-intervals 0x2113,0x2113
)

MUSIC_SYMBOL_INTERVALS=(
  --additional-intervals 0x2669,0x266F
)

READING_FALLBACK_INTERVALS=(
  "${COMMON_FALLBACK_INTERVALS[@]}"
  "${MUSIC_SYMBOL_INTERVALS[@]}"
)

# CJK for PHM
PHM_INTERVALS=(
  --additional-intervals 0x4F1A,0x4F1A
  --additional-intervals 0x53BB,0x53BB
  --additional-intervals 0x5458,0x5458
  --additional-intervals 0x59DA,0x59DA
  --additional-intervals 0x5B98,0x5B98
  --additional-intervals 0x5BA4,0x5BA4
  --additional-intervals 0x5E26,0x5E26
  --additional-intervals 0x6211,0x6211
  --additional-intervals 0x62C9,0x62C9
  --additional-intervals 0x653E,0x653E
  --additional-intervals 0x6746,0x677F
  --additional-intervals 0x7532,0x7532
  --additional-intervals 0x7684,0x7684
  --additional-intervals 0x8BAE,0x8BAE
  --additional-intervals 0x8BF7,0x8BF7
  --additional-intervals 0x91CA,0x91CA
)

CHAREINK_FALLBACK_RANGES=(
  0x03BB,0x03BB
  0x0410,0x0414
  0x0418,0x0418
  0x041B,0x041B
  0x041D,0x0423
  0x0425,0x0425
  0x0427,0x0427
  0x042B,0x042C
  0x042E,0x0432
  0x0434,0x0435
  0x0437,0x0437
  0x043A,0x043A
  0x043D,0x043E
  0x0440,0x0440
  0x0442,0x0442
  0x0446,0x0446
  0x044C,0x044C
  0x044E,0x044E
  0x2113,0x2113
)

SYMBOL_FALLBACK_RANGES=(
  0x2669,0x266F
)

# CJK for PHM
PHM_FALLBACK_RANGES=(
  0x4F1A,0x4F1A
  0x53BB,0x53BB
  0x5458,0x5458
  0x59DA,0x59DA
  0x5B98,0x5B98
  0x5BA4,0x5BA4
  0x5E26,0x5E26
  0x6211,0x6211
  0x62C9,0x62C9
  0x653E,0x653E
  0x6746,0x677F
  0x7532,0x7532
  0x7684,0x7684
  0x8BAE,0x8BAE
  0x8BF7,0x8BF7
  0x91CA,0x91CA
)

READING_FONT_SIZES=(10 12 14 16)
# Italic and Bold Italic left the firmware (2026-12-04) to save flash: book italics draw upright unless the reader
# picks a font from the SD card.
READING_FONT_STYLES=("Regular" "Bold")
READING_FONT_RENDER_ARGS=(--2bit --compress --pnum --darken-aa --zopfli)

font_include_args() {
  local face_index="$1"
  shift
  for range in "$@"; do
    printf '%s\n' --font-include-intervals "${face_index}:${range}"
  done
}

# Noto Sans is the firmware's one typeface: the UI and the built-in reading font. Regular and Bold carry every
# script the UI is translated into (Latin, Vietnamese, Cyrillic, Azerbaijani, Hebrew, Arabic), so a menu, a book
# title or a file name in any of those languages draws in the same face.
NOTO="../builtinFonts/source/NotoSans/NotoSans"
NOTO_HEBREW="../builtinFonts/source/NotoSansHebrew/NotoSansHebrew"
NOTO_ARABIC="../builtinFonts/source/NotoSansArabic/NotoSansArabic"

# Azerbaijani schwa lies outside the default Latin ranges.
AZERBAIJANI_INTERVALS=(
  --additional-intervals 0x018F,0x018F
  --additional-intervals 0x0259,0x0259
)

# Arabic glyphs for UI text (menus, file browser titles). The built-in fonts
# must cover the *output* of MiniBidi's do_shape() — contextual presentation
# forms — not base letters, or shaped UI text silently drops glyphs.
# Curated for firmware-size budget: core Arabic (Presentation Forms-B,
# incl. the Lam-Alef ligature forms) plus the Farsi/Urdu extra letters'
# Presentation Forms-A blocks, the few characters shaping leaves at their
# base codepoint, Arabic punctuation, both digit sets, and marks used by the
# shipped Persian UI. Additional harakat and Sindhi/Pashto/Kurdish forms
# remain in the SD-card reading fonts.
ARABIC_INTERVALS=(
  --additional-intervals 0x060C,0x060C  # Arabic comma
  --additional-intervals 0x061B,0x061B  # Arabic semicolon
  --additional-intervals 0x061F,0x061F  # Arabic question mark
  --additional-intervals 0x0621,0x0621  # hamza (non-joining, never shaped)
  --additional-intervals 0x0640,0x0640  # tatweel
  --additional-intervals 0x064B,0x064B  # fathatan
  --additional-intervals 0x0650,0x0650  # kasra
  --additional-intervals 0x0654,0x0654  # combining hamza above (Persian)
  --additional-intervals 0x0660,0x0669  # Arabic-Indic digits
  --additional-intervals 0x066A,0x066A  # Arabic percent sign
  --additional-intervals 0x06BA,0x06BA  # noon ghunna base (initial/medial keep base cp)
  --additional-intervals 0x06D4,0x06D4  # Urdu full stop
  --additional-intervals 0x06F0,0x06F9  # extended Arabic-Indic digits (Farsi/Urdu)
  --additional-intervals 0xFB56,0xFB59  # peh (Farsi)
  --additional-intervals 0xFB66,0xFB69  # tteh (Urdu)
  --additional-intervals 0xFB7A,0xFB7D  # tcheh (Farsi)
  --additional-intervals 0xFB88,0xFB95  # ddal, jeh, rreh (Urdu), keheh, gaf (Farsi/Urdu)
  --additional-intervals 0xFB9E,0xFB9F  # noon ghunna isolated/final (Urdu)
  --additional-intervals 0xFBA6,0xFBB1  # heh goal, heh doachashmee, yeh barree(+hamza) (Urdu)
  --additional-intervals 0xFBFC,0xFBFF  # farsi yeh (Farsi/Urdu)
  --additional-intervals 0xFE80,0xFEFC  # Presentation Forms-B: core Arabic + Lam-Alef
)

HEBREW_INTERVALS=(--additional-intervals 0x05D0,0x05EA)

# Noto Sans at size $1 in style $2 ("Regular", "Bold", "Italic", "BoldItalic") with its fallbacks, 2-bit and
# compressed like every reading font.
generate_noto_face() {
  local size="$1" style="$2"
  local style_lower
  style_lower="$(echo $style | tr '[:upper:]' '[:lower:]')"
  local font_name="notosans_${size}_${style_lower}"
  local font_stack=("${NOTO}-${style}.ttf")
  local interval_args=("${READING_FALLBACK_INTERVALS[@]}" "${AZERBAIJANI_INTERVALS[@]}")
  local include_args=()
  if [[ "$style" == "Regular" || "$style" == "Bold" ]]; then
    font_stack+=("${NOTO_HEBREW}-${style}.ttf" "${NOTO_ARABIC}-${style}.ttf")
    interval_args+=("${HEBREW_INTERVALS[@]}" "${ARABIC_INTERVALS[@]}")
  fi
  font_stack+=("$SYMBOLS_FONT")
  include_args+=($(font_include_args $(( ${#font_stack[@]} - 1 )) "${SYMBOL_FALLBACK_RANGES[@]}"))
  if [[ "$style" == "Regular" ]]; then
    interval_args+=("${PHM_INTERVALS[@]}")
    font_stack+=("$PHM_FONT")
    include_args+=($(font_include_args $(( ${#font_stack[@]} - 1 )) "${PHM_FALLBACK_RANGES[@]}"))
  fi
  python fontconvert.py $font_name $size "${font_stack[@]}" "${interval_args[@]}" "${include_args[@]}" \
    "${READING_FONT_RENDER_ARGS[@]}" > ../builtinFonts/${font_name}.h
  echo "Generated ../builtinFonts/${font_name}.h"
}

# The Metalio Plus's UI set: the same faces in 1-bit (the 2-bit set run together when drawn in black and white on
# its panel), at its larger sizes.
generate_noto_ui_face() {
  local size="$1" style="$2"
  local style_lower
  style_lower="$(echo $style | tr '[:upper:]' '[:lower:]')"
  local font_name="notoui_${size}_${style_lower}"
  python fontconvert.py $font_name $size "${NOTO}-${style}.ttf" "${NOTO_HEBREW}-${style}.ttf" "${NOTO_ARABIC}-${style}.ttf" \
    "${AZERBAIJANI_INTERVALS[@]}" "${HEBREW_INTERVALS[@]}" "${ARABIC_INTERVALS[@]}" --pnum | python compress_whole.py - \
    > ../builtinFonts/${font_name}.h
  echo "Generated ../builtinFonts/${font_name}.h"
}

generate_noto_lua_face() {
  local size="$1" style="$2"
  local style_lower
  style_lower="$(echo $style | tr '[:upper:]' '[:lower:]')"
  local font_name="notoui_${size}_${style_lower}"
  python fontconvert.py $font_name $size "${NOTO}-${style}.ttf" "${AZERBAIJANI_INTERVALS[@]}" --pnum | \
    python compress_whole.py - > ../builtinFonts/${font_name}.h
  echo "Generated ../builtinFonts/${font_name}.h"
}

if [[ "${1:-}" != "--ui-only" ]]; then
  echo "Generating Noto Sans..."
  for size in ${READING_FONT_SIZES[@]}; do
    for style in ${READING_FONT_STYLES[@]}; do
      generate_noto_face $size $style
    done
  done
  # SMALL_FONT_ID: the reader's status bar at its smallest text size.
  generate_noto_face 8 Regular

  # Shared fixed-size UI symbols
  bash ./generate-ui-symbols.sh
fi

# Compressed whole (compress_whole.py): the Plus inflates them into PSRAM at boot (ResidentFont). No 22 pt and no
# 8 pt since PLAN 185 (screen titles take 18 pt bold, Lua's small font 10 pt).
for spec in 12:Regular 12:Bold 14:Regular 14:Bold 16:Regular 16:Bold 18:Bold; do
  generate_noto_ui_face ${spec%%:*} ${spec##*:}
done
# Lua apps on the Plus get the X3/X4 UI sizes (their layouts are drawn in those pixels; 12 pt is the UI face above).
# They draw no Hebrew or Arabic, so these carry Noto Sans alone.
for spec in 10:Regular 10:Bold; do
  generate_noto_lua_face ${spec%%:*} ${spec##*:}
done

echo ""
echo "Running compression verification..."
python verify_compression.py ../builtinFonts/
