#!/bin/bash

set -e

cd "$(dirname "$0")"

case "${1:-}" in
  ""|--ui-only) ;;
  *) echo "Usage: $0 [--ui-only]" >&2; exit 2 ;;
esac

SYMBOLS_FONT="../builtinFonts/source/NotoSymbols/NotoSansSymbols-Regular.ttf"

# English and Vietnamese only (PLAN 200, 2026-12-20): the built-in faces carry Latin (with Vietnamese and the Latin
# letters the other Latin-script UI languages use), and every other script comes from the font a language pack
# installs (LanguageFontStore). Cyrillic, Hebrew, Arabic and the Project Hail Mary CJK left; so did the Latin
# Extended-B letters no UI language writes (Croatian digraphs, Pinyin carons...). Romanian's comma-below letters stay.
BUILTIN_EXCLUDED_DEFAULTS=(
  --exclude-default-intervals 0x01C4,0x0217
  --exclude-default-intervals 0x021C,0x021F
  --exclude-default-intervals 0x0400,0x04FF
)

# 0x03BB: Greek lambda (λ), 0x2113: script small l (ℓ)
COMMON_FALLBACK_INTERVALS=(
  --additional-intervals 0x03BB,0x03BB
  --additional-intervals 0x2113,0x2113
)

# 0x2669-0x266F: Music notes and accidentals (♩♪♫♬♭♮♯)
MUSIC_SYMBOL_INTERVALS=(
  --additional-intervals 0x2669,0x266F
)

READING_FALLBACK_INTERVALS=(
  "${COMMON_FALLBACK_INTERVALS[@]}"
  "${MUSIC_SYMBOL_INTERVALS[@]}"
)

SYMBOL_FALLBACK_RANGES=(
  0x2669,0x266F
)

# The language list names every language in its own script, so the letters of those names stay built in:
# Cyrillic from lib/I18n/languages.json (Русский, Українська, Беларуская, Қазақша, Български), Hebrew עברית, and
# العربية / فارسی as MiniBidi's do_shape() draws them (presentation forms, not base letters). Recompute when a
# language is added.
LANGUAGE_NAME_INTERVALS=(
  --additional-intervals 0x0411,0x0411
  --additional-intervals 0x0420,0x0420
  --additional-intervals 0x0423,0x0423
  --additional-intervals 0x0430,0x0430
  --additional-intervals 0x0433,0x0433
  --additional-intervals 0x0435,0x0435
  --additional-intervals 0x0437,0x0439
  --additional-intervals 0x043A,0x043B
  --additional-intervals 0x043D,0x043D
  --additional-intervals 0x0440,0x0441
  --additional-intervals 0x0443,0x0443
  --additional-intervals 0x0448,0x0448
  --additional-intervals 0x044A,0x044A
  --additional-intervals 0x044C,0x044C
  --additional-intervals 0x044F,0x044F
  --additional-intervals 0x0457,0x0457
  --additional-intervals 0x049A,0x049B
  --additional-intervals 0x05D1,0x05D1
  --additional-intervals 0x05D9,0x05D9
  --additional-intervals 0x05E2,0x05E2
  --additional-intervals 0x05E8,0x05E8
  --additional-intervals 0x05EA,0x05EA
  --additional-intervals 0xFBFD,0xFBFD
  --additional-intervals 0xFE8D,0xFE8E
  --additional-intervals 0xFE91,0xFE91
  --additional-intervals 0xFE94,0xFE94
  --additional-intervals 0xFEAD,0xFEAE
  --additional-intervals 0xFEB3,0xFEB3
  --additional-intervals 0xFECC,0xFECC
  --additional-intervals 0xFED3,0xFED3
  --additional-intervals 0xFEDF,0xFEDF
  --additional-intervals 0xFEF4,0xFEF4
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

# Noto Sans is the firmware's one typeface: the UI and the built-in reading font. Regular and Bold carry Latin and
# Vietnamese; Noto Sans Hebrew / Arabic stay in the stack only for the language names above.
NOTO="../builtinFonts/source/NotoSans/NotoSans"
NOTO_HEBREW="../builtinFonts/source/NotoSansHebrew/NotoSansHebrew"
NOTO_ARABIC="../builtinFonts/source/NotoSansArabic/NotoSansArabic"

# Azerbaijani schwa lies outside the default Latin ranges.
AZERBAIJANI_INTERVALS=(
  --additional-intervals 0x018F,0x018F
  --additional-intervals 0x0259,0x0259
)

# Noto Sans at size $1 in style $2 ("Regular", "Bold", "Italic", "BoldItalic") with its fallbacks, 2-bit and
# compressed like every reading font.
generate_noto_face() {
  local size="$1" style="$2"
  local style_lower
  style_lower="$(echo $style | tr '[:upper:]' '[:lower:]')"
  local font_name="notosans_${size}_${style_lower}"
  local font_stack=("${NOTO}-${style}.ttf")
  local interval_args=("${BUILTIN_EXCLUDED_DEFAULTS[@]}" "${READING_FALLBACK_INTERVALS[@]}" "${AZERBAIJANI_INTERVALS[@]}")
  local include_args=()
  if [[ "$style" == "Regular" || "$style" == "Bold" ]]; then
    font_stack+=("${NOTO_HEBREW}-${style}.ttf" "${NOTO_ARABIC}-${style}.ttf")
    interval_args+=("${LANGUAGE_NAME_INTERVALS[@]}")
  fi
  font_stack+=("$SYMBOLS_FONT")
  include_args+=($(font_include_args $(( ${#font_stack[@]} - 1 )) "${SYMBOL_FALLBACK_RANGES[@]}"))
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
    "${BUILTIN_EXCLUDED_DEFAULTS[@]}" "${AZERBAIJANI_INTERVALS[@]}" "${LANGUAGE_NAME_INTERVALS[@]}" --pnum | \
    python compress_whole.py - \
    > ../builtinFonts/${font_name}.h
  echo "Generated ../builtinFonts/${font_name}.h"
}

generate_noto_lua_face() {
  local size="$1" style="$2"
  local style_lower
  style_lower="$(echo $style | tr '[:upper:]' '[:lower:]')"
  local font_name="notoui_${size}_${style_lower}"
  python fontconvert.py $font_name $size "${NOTO}-${style}.ttf" "${BUILTIN_EXCLUDED_DEFAULTS[@]}" \
    "${AZERBAIJANI_INTERVALS[@]}" --pnum | \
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
