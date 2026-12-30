#!/bin/bash
# What drawing a text page costs on the X3 / X4: the real renderer and fonts, on this computer and as ESP32-C3 code in an
# interpreter (rv32sim.cpp; its cycle costs are a model). From the root of a checkout on Linux:
#   scripts/dev/draw_bench/run.sh <output folder>
# FLAGS=-D... adds defines, TOP=8 lists the functions that took the most time, MISS=<cycles> sets the cost of a flash
# cache miss (300: 32 bytes over 80 MHz DIO). BASE=<commit> builds the libraries of that commit instead, to compare with.
# FONTS="a.cpfont ..." adds card fonts to pixels.txt (pixels.cpp), which must be the same before and after a speed-up.
set -e
OUT=${1:?output folder}; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); B=$PWD/scripts/dev/draw_bench
if [ -n "$BASE" ]; then
  rm -rf "$OUT/tree"; mkdir "$OUT/tree"
  git archive "$BASE" lib include src/activities/reader freeink-sdk/libs/display/FreeInkDisplay test/epub_grayscale \
    test/memory_policy | tar x -C "$OUT/tree"
  cd "$OUT/tree"
fi
RV=${RV:-$HOME/.platformio/packages/toolchain-riscv32-esp/bin/riscv32-esp-elf}
SRC="lib/GfxRenderer/GfxRenderer.cpp lib/GfxRenderer/Bitmap.cpp lib/GfxRenderer/BitmapHelpers.cpp
  lib/GfxRenderer/FontCacheManager.cpp lib/EpdFont/EpdFont.cpp lib/EpdFont/EpdFontFamily.cpp
  lib/InflateReader/InflateReader.cpp lib/EpdFont/FontDecompressor.cpp lib/EpdFont/SdCardFont.cpp
  lib/Epub/Epub/blocks/TextBlock.cpp lib/Epub/Epub/RuledLineLayout.cpp lib/Epub/Epub/hyphenation/HyphenationCommon.cpp
  lib/Memory/BuildScratch.cpp lib/Utf8/Utf8.cpp lib/MiniBidi/BidiUtils.cpp lib/MiniBidi/minibidi.c
  lib/uzlib/src/tinflate.c lib/uzlib/src/uzlib_checksums.c"
INC="-Itest/epub_grayscale/raster_stubs -Iinclude -Isrc/activities/reader
  -Ifreeink-sdk/libs/display/FreeInkDisplay/include -Ilib/GfxRenderer -Ilib/ScreenCalibration -Itest/memory_policy/stubs
  -Ilib/Epub -Ilib/EpdFont -Ilib/Memory -Ilib/MemoryBudget -Ilib/Serialization -Ilib/Utf8 -Ilib/MiniBidi -Ilib/miniz/src
  -Ilib/InflateReader -Ilib/uzlib/src"
INC=$(echo $INC)
DEF="-DARDUINO_ARCH_ESP32=1 -DCROSSINK_MEMORY_TEST=1 -DCROSSINK_APP_CAP_TOUCH=0 -DCROSSINK_APP_CAP_USB_DRIVE=0
  -DCROSSINK_GRAY_PAIR=0 -DNDEBUG $FLAGS"
DEF=$(echo $DEF)
build() {  # <dir> <cc> <c++> <flags...>
  local d=$OUT/$1 cc=$2 cxx=$3 o; shift 3; mkdir -p "$d"
  for s in $SRC $EXTRA; do
    o=$d/$(basename "$s").o
    case $s in
      *.c) echo "$cc $INC $DEF $* -std=gnu17 -w -c $s -o $o" ;;
      *) echo "$cxx $INC $DEF $* -std=gnu++2a -w -c $s -o $o" ;;
    esac
  done | tr '\n' '\0' | xargs -0 -P 6 -n 1 sh -c
}
g++ -O2 -std=c++20 -o "$OUT/rv32sim" "$B/rv32sim.cpp"
EXTRA="$B/bench.cpp $B/pixels.cpp" build host gcc g++ -Os
for main in bench pixels; do
  g++ -o "$OUT/host/$main" $(ls "$OUT"/host/*.o | grep -v -e /bench.cpp.o -e /pixels.cpp.o) "$OUT/host/$main.cpp.o"
done
EXTRA="$B/bench.cpp $B/rt.cpp" build c3 $RV-gcc $RV-g++ -march=rv32imc_zicsr_zifencei -mabi=ilp32 -Os -ffunction-sections \
  -fdata-sections -fno-exceptions -fno-threadsafe-statics -fno-ipa-sra
$RV-g++ -march=rv32imc_zicsr_zifencei -mabi=ilp32 -nostartfiles -Wl,--gc-sections \
  -Wl,-e,_start -o "$OUT/c3/bench.elf" "$OUT"/c3/*.o 2>&1 | grep -E "undefined|error" || true
echo "##### host"; "$OUT/host/bench"
"$OUT/host/pixels" $FONTS > "$OUT/pixels.txt"; echo "pixels: $(wc -l < "$OUT/pixels.txt") cases, $(md5sum < "$OUT/pixels.txt")"
echo "##### ESP32-C3 code"
"$OUT/rv32sim" "$OUT/c3/bench.elf" "${MISS:-300}" \
  "lookup=9findGlyphE,8getGlyphE,13findGlyphDataE,12getGlyphDataE,20getFallbackCodepointE,16getSpaceAdvanceXE" \
  "search=7EpdFont9findGlyphE" "kerning=10getKerningE" "ligature=14applyLigaturesE" "bitmap=14getGlyphBitmapE" \
  "raster=15drawGlyphBitmapE"
