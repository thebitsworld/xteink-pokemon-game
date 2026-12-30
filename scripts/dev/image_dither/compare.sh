# compare.sh <worktree name> [width height]: book pictures through the reader's own JPEG decoder, the 4x4 matrix against
# kinds of error diffusion; sheets and numbers in <Windows home>/wsl/shots/261/<width>x<height>. Pictures: pictures.py.
#   bash scripts/dev/wsl/run.sh display ../image_dither/compare.sh [528 792]
HERE=$(cd "$(dirname "$0")" && pwd); . "$HERE/../wsl/env.sh"; cd ~/b9-$1 || exit 1
W=${2:-528} H=${3:-792} B=$TMPDIR/image-dither; rm -rf $B; mkdir -p $B/in $B/out
C=lib/Epub/Epub/converters; PNG=$(ls -d .pio/libdeps/*/PNGdec/src | head -1); JPG=~/deps/jpegdec-src/src
export MPL_SAMPLES=$(ls -d /mnt/c/Users/*/AppData/Local/Programs/Python/*/Lib/site-packages/matplotlib/mpl-data/sample_data 2>/dev/null | head -1)
D=scripts/dev/image_dither
I="-I$D -I$C -I$JPG -I$PNG -Itest/memory_policy/jpeg_decoder_stubs -Itest/memory_policy/stubs -Ilib/Memory -Ilib/MemoryBudget
 -Ilib/GfxRenderer -Ifreeink-sdk/libs/assets/ImageToneMapper/include"
# The readers' code paths: on a 64-bit PC JPEGDEC's SSE filter and PNGdec's 4-byte copies (off with RP2040) spoil some
# pictures, in the simulators too.
F="-O2 -DNO_SIMD -DARDUINO_ARCH_ESP32=1 -DCROSSINK_MEMORY_TEST=1 -D__LINUX__ -DPNG_MAX_BUFFERED_PIXELS=16416"
for f in $PNG/*.c; do gcc $F -w -DARDUINO_ARCH_RP2040 -I$PNG -c $f -o $B/$(basename $f).o & done
g++ $F -w -I$PNG -c $PNG/PNGdec.cpp -o $B/png.o & g++ $F -w -I$JPG -c $JPG/JPEGDEC.cpp -o $B/jpg.o &
g++ $F -std=c++20 $I -c freeink-sdk/libs/assets/ImageToneMapper/src/ImageToneMapper.cpp -o $B/tone.o &
/usr/bin/python3 $D/pictures.py $B/in $W $H & wait
build() { g++ $F -std=c++20 -w -I$2 $I $D/decode.cpp $2/{Jpeg,Png}ToFramebufferConverter.cpp $2/ImageToFramebufferDecoder.cpp $B/*.o -o $B/$1; }
mkdir $B/old; git archive cbd979954 $C | tar x -C $B/old  # the last commit with the matrix
build decode $C || exit 1; build decode-old $B/old/$C
for p in $B/in/*; do n=$(basename $p); $B/decode $p $W $H $B/out/${n%.*} >/dev/null || echo "$n: $?"; done
S=$WIN_HOME/wsl/shots/261/${W}x$H; mkdir -p $S; /usr/bin/python3 $D/sheets.py $B/out $S | tee $S/numbers.txt
for n in $B/out/*_fs_*.pgm; do cmp -s $n ${n/_fs_/_reader_} || echo "the reader differs from fs: $(basename $n)"; done | tee $S/differs.txt
for turn in 1 2 3; do for p in portrait scan landscape-x150; do for v in decode-old decode; do
  $B/$v $B/in/$p.jpg $W $H x 60 | sed "s|$B/in/||; s/^/turn $turn $v  /"; done; done; done | tee $S/time.txt
