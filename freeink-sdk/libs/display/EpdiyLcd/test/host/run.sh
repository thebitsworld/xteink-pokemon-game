#!/bin/sh
# Host tests of the epdiy LCD path. VIRTUAL_PANEL_OUT=<dir> also writes the virtual
# panel's images there.
set -eu
cd "$(dirname "$0")"
SRC=../../src/epdiy
E=../../src/e0470
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-epdiylcd.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
cc -std=gnu11 -w -include assert.h -DCONFIG_IDF_TARGET_ESP32S31=1 \
  -Istubs -I$SRC/include -I$SRC/src \
  test_pixel_order.c $SRC/src/output_common/lut.c $SRC/src/output_common/render_context.c \
  $SRC/src/output_common/line_queue.c \
  $SRC/src/epdiy_riscv_ve_stub.c -o "$BUILD_DIR/test_pixel_order"
"$BUILD_DIR/test_pixel_order"
# Line queue: one block per queue (a block per line cost 8 KB of heap headers on the S31).
cc -std=gnu11 -w -DCONFIG_IDF_TARGET_ESP32S31=1 -Istubs -I$SRC/include -I$SRC/src test_line_queue.c -o "$BUILD_DIR/test_line_queue"
"$BUILD_DIR/test_line_queue"
# test_power and test_virtual_panel also cover the 4 bpp door's measurement tables, built only with TENOR_PRESS_PROBE;
# test_driver builds the glue without it, as a release does.
c++ -std=c++17 -w -DTENOR_PRESS_PROBE -DFREEINK_EPDIY_GLASS_NVS=1 -Istubs -I../../include -I../../src -I$SRC/include -I$SRC/src \
  -I../../src/e0470/include test_power.cpp ../../src/EpdiyLcd.cpp -o "$BUILD_DIR/test_power"
"$BUILD_DIR/test_power"
# The same suite with the record in RTC memory, the way tenor/reader builds the glue (no NVS).
c++ -std=c++17 -w -DTENOR_PRESS_PROBE -Istubs -I../../include -I../../src -I$SRC/include -I$SRC/src \
  -I../../src/e0470/include test_power.cpp ../../src/EpdiyLcd.cpp -o "$BUILD_DIR/test_power_rtc"
"$BUILD_DIR/test_power_rtc"

# Run-class tables (A3, clean) against the reference model and the two gates.
cc -std=gnu11 -O2 -w -include assert.h -DCONFIG_IDF_TARGET_ESP32S31=1 -Istubs -I. -I$SRC/include -I$SRC/src \
  -I$E/include -I$E/waveforms test_g1.c $E/e0470_epaper_waveform.c $E/e0470_waveform_trim.c -o "$BUILD_DIR/test_g1"
"$BUILD_DIR/test_g1"
# A table longer than its declared phases, asserts off: init must return false.
for d in -DE0470_PHI_K=6 -DE0470_CLEAN_FRAMES=49; do
  cc -std=gnu11 -O2 -w -include assert.h -DCONFIG_IDF_TARGET_ESP32S31=1 -DNDEBUG -DG1_INIT_MUST_FAIL $d \
    -Istubs -I. -I$SRC/include -I$SRC/src -I$E/include -I$E/waveforms test_g1.c $E/e0470_epaper_waveform.c \
    $E/e0470_waveform_trim.c -o "$BUILD_DIR/test_g1_fail"
  "$BUILD_DIR/test_g1_fail"
done

# Virtual panel: the glue and the real core, with virtual_panel.c in place of the S31
# LCD driver and FreeRTOS.
DEFS="-DCONFIG_IDF_TARGET_ESP32S31=1 -DFREEINK_DEVICE_METALIO_PLUS=1 -DVP_LOG_ERRORS -DVP_HOST -DFREEINK_EPDIY_GLASS_NVS=1"
INC="-Istubs -I. -I$SRC/include -I$SRC/src -I$E/include -I$E/waveforms"
for f in virtual_panel.c $SRC/src/epdiy.c $SRC/src/highlevel.c $SRC/src/render.c $SRC/src/displays.c \
  $SRC/src/board/epd_board.c $SRC/src/output_common/lut.c $SRC/src/output_common/render_context.c \
  $SRC/src/output_common/line_queue.c $SRC/src/output_lcd/render_lcd.c $SRC/src/epdiy_riscv_ve_stub.c \
  $E/e0470_epaper_waveform.c $E/e0470_waveform_trim.c; do
  cc -std=gnu11 -O2 -w -include assert.h $DEFS $INC -c "$f" -o "$BUILD_DIR/vp_$(basename "$f" .c).o"
done
# The difference image on both cores against a one-pass reference, with the real core and FreeRTOS on pthreads.
cc -std=gnu11 -O2 -w -include assert.h $DEFS $INC test_difference_two_cores.c "$BUILD_DIR"/vp_*.o -lpthread \
  -o "$BUILD_DIR/test_difference_two_cores"
"$BUILD_DIR/test_difference_two_cores"
# The core with TENOR_PRESS_PROBE (the tail cut of the bench door TextCut), for the glue built with it.
cc -std=gnu11 -O2 -w -include assert.h -DTENOR_PRESS_PROBE $DEFS $INC -c $SRC/src/render.c -o "$BUILD_DIR/cut_render.o"
NO_RENDER=$(ls "$BUILD_DIR"/vp_*.o | grep -v vp_render.o)
c++ -std=c++17 -O2 -w -DTENOR_PRESS_PROBE $DEFS $INC -I../../include -I../../src \
  test_virtual_panel.cpp ../../src/EpdiyLcd.cpp $NO_RENDER "$BUILD_DIR/cut_render.o" -o "$BUILD_DIR/test_virtual_panel"
# The board's prefill (250) and the suite's first one (32).
for p in 250 32; do
  VIRTUAL_PANEL_PREFILL=$p "$BUILD_DIR/test_virtual_panel" ${VIRTUAL_PANEL_OUT:-}
  # The wiring over a reading session: 200 pages, menus, library, sleeps and wakes, clean passes.
  VIRTUAL_PANEL_PREFILL=$p "$BUILD_DIR/test_virtual_panel" --chain
done
# The page-turn hang: frames the LCD ends short, at both prefills.
c++ -std=c++17 -O2 -w -DFREEINK_READPICO_DIAGNOSTICS=1 $DEFS $INC -I../../include -I../../src \
  test_hang.cpp ../../src/EpdiyLcd.cpp "$BUILD_DIR"/vp_*.o -o "$BUILD_DIR/test_hang"
for p in 250 32; do "$BUILD_DIR/test_hang" $p; done
# The hang probe itself: its verdict, and a case blocked for good reported within a 2 s window.
"$BUILD_DIR/test_hang" --probe
# The bench build's [EPDT] line: the fake driver and render_lcd.c again with TENOR_PRESS_PROBE.
for f in virtual_panel.c $SRC/src/output_lcd/render_lcd.c; do
  cc -std=gnu11 -O2 -w -include assert.h -DTENOR_PRESS_PROBE $DEFS $INC -c "$f" -o "$BUILD_DIR/probe_$(basename "$f" .c).o"
done
c++ -std=c++17 -O2 -w -DTENOR_PRESS_PROBE -DFREEINK_READPICO_DIAGNOSTICS=1 $DEFS $INC -I../../include -I../../src \
  test_hang.cpp ../../src/EpdiyLcd.cpp "$BUILD_DIR"/probe_*.o "$BUILD_DIR/cut_render.o" \
  $(ls "$BUILD_DIR"/vp_*.o | grep -v -e vp_virtual_panel.o -e vp_render_lcd.o -e vp_render.o) \
  -o "$BUILD_DIR/test_hang_probe"
"$BUILD_DIR/test_hang_probe" 250
# A3 cut at its tail (the bench door TextCut), with the same bench objects.
c++ -std=c++17 -O2 -w -DTENOR_PRESS_PROBE -DFREEINK_READPICO_DIAGNOSTICS=1 $DEFS $INC -I../../include -I../../src \
  test_a3_cut.cpp ../../src/EpdiyLcd.cpp "$BUILD_DIR"/probe_*.o "$BUILD_DIR/cut_render.o" \
  $(ls "$BUILD_DIR"/vp_*.o | grep -v -e vp_virtual_panel.o -e vp_render_lcd.o -e vp_render.o) \
  -o "$BUILD_DIR/test_a3_cut"
"$BUILD_DIR/test_a3_cut"

# FreeInkDisplay's driver of this panel over the same glue, core and glass, in a copy of its include
# tree with FreeInkDisplay's host stubs.
F=../../../FreeInkDisplay
D="$BUILD_DIR/fid"
mkdir -p "$D/src/driver" "$D/src/bus" "$D/include"
cp $F/src/driver/PanelDriver.h $F/src/driver/EpdiyLcdDriver.h $F/src/driver/EpdiyLcdDriver.cpp "$D/src/driver/"
cp $F/include/GrayscaleCapabilities.h "$D/include/"
cp $F/test/host/pro_stubs/EpdBus.h "$D/src/bus/"
for f in Arduino.h BoardConfig.h SPI.h esp_heap_caps.h sdkconfig.h; do cp $F/test/host/pro_stubs/$f "$D/"; done
# xteink-pokemon: the driver logs a failed grey plane allocation and frees its planes (not in the shared stubs: other
# FreeInkDisplay suites bring their own Serial).
cat >> "$D/Arduino.h" <<'EOF'
struct FakeSerial { template <class... A> void printf(const char*, A...) {} };
inline FakeSerial Serial;
EOF
echo 'inline void heap_caps_free(void* p) { free(p); }' >> "$D/esp_heap_caps.h"
DRV="-DFREEINK_DRIVER_EPDIY_LCD=1 -DFREEINK_EPDIY_LCD_CONFIG=testEpdiyConfig"
c++ -std=c++17 -O2 -w $DEFS $INC -I../../include -I../../src -c ../../src/EpdiyLcd.cpp -o "$BUILD_DIR/drv_glue.o"
c++ -std=c++17 -O2 -w $DRV -I"$D" -I../../include -c "$D/src/driver/EpdiyLcdDriver.cpp" -o "$BUILD_DIR/drv_driver.o"
c++ -std=c++17 -O2 -w $DRV $DEFS -I"$D" -I. -Istubs -I../../include -I$SRC/include -I$SRC/src -I$E/include \
  test_driver.cpp "$BUILD_DIR/drv_glue.o" "$BUILD_DIR/drv_driver.o" "$BUILD_DIR"/vp_*.o -o "$BUILD_DIR/test_driver"
"$BUILD_DIR/test_driver"
