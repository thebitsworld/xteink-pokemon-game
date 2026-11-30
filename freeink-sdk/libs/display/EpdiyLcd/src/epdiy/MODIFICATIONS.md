# Modifications to epdiy

This directory is a modified copy of [epdiy](https://github.com/vroland/epdiy) v2.0.0,
licensed under the GNU Lesser General Public License v3.0 or later (`COPYING`,
`COPYING.LESSER`). It is linked into firmware as a library; the full source of this
modified copy ships with the firmware source.

## Sources

- Base tree: the trimmed epdiy fork from the Read Pico FreeInk SDK
  (`github.com/0x1abin/freeink-sdk`, `libs/display/EpdiyLcd/src/epdiy`, 2026-10-27),
  which already carries recoverable initialization and allocation checks.
- `src/output_lcd/lcd_driver.c`, `src/output_lcd/epdiy_idf6_compat.h`,
  `src/epdiy_riscv_ve_stub.c`: from the mogo-e4p epdiy fork
  (`github.com/chopper1026/mogo-e4p`, `components/epdiy`, 2026-10-27), which adds the
  ESP32-S31 LCD output path (IOMUX data pins, AXI-GDMA, IDF 6 RMT for CKV, C in place
  of the Xtensa vector routines).

## Changes made here (2026-10-28)

- `lcd_driver.c`: one interrupt handler for VSYNC and TRANS_DONE (two separate
  registrations let one handler clear the other's event); `epd_lcd_init()` returns
  `esp_err_t` and tears down a partial initialization instead of calling `abort()`;
  the bounce-buffer size check returns an error instead of asserting; teardown is
  safe after a partial init; the S31 clock calls pass the LCD group id.
- `highlevel.c`: framebuffers aligned to 64 bytes on ESP32-S31 (AXI-GDMA).
- `output_common/lut.c`, `lut.h`: ESP32-S31 byte order inside a 4-pixel group;
  `epd_pixel_order_selftest()` checks the fast lookup against the scalar one.
- `output_lcd/render_lcd.c`: L1 data-cache preload call on ESP32-S31; the push-pixels line
  mask uses `epd_line_mask_bits()`.
- `output_common/render_context.c`, `render_context.h`: line-mask bit order for ESP32-S31
  (`epd_line_mask_bits()`), as the Metalio Plus vendor fork.
- `render.c`: clear cycle of 10 dark / 10 white / 3 neutral pushes, as the Metalio Plus
  vendor fork (2026-10-28).
- `output_common/render_method.h`: accepts ESP32-S31.
- `diff.S`, `output_common/lut.S`: Xtensa headers included only on ESP32-S3.
- `epdiy_riscv_ve_stub.c`: compiled only off ESP32-S3.
- `epd_board.h`, `board/epd_board.c`: cycle-counter delay without Xtensa macros.
- `displays.c`: 8-bit bus at 20 MHz for Metalio E-Ink4 Plus.

## Changes made here (2026-10-29)

- `render.c`: 128-line queues per feeder on ESP32-S31, so the 250-line prefill fits; the
  Metalio Plus underran every frame with 32-line queues and a 32-line prefill.
- `render.c`, `render_lcd.c`, `render_context.h`, `epdiy.h`: `epd_min_queued_lines()` and
  `epd_feed_stats()`: the fewest lines left in both queues while the feeders were working, the
  first line the scan found missing, and the CPU cycles one line's conversion took, per update.

## Changes made here (2026-10-31)

- `output_lcd/render_lcd.c`, `output_lcd/lcd_driver.c`, `lcd_driver.h`: a frame of an update the LCD
  ends before it took every line out of the queues (`lines_consumed`: lines scanned trail it by the two
  bounce buffers, and the last EOF of a normal frame may come after VSYNC) sets
  `EPD_DRAW_EMPTY_LINE_QUEUE` in the frame-done interrupt, where the feeders spinning on a full queue at
  the top priority on both cores see it; an update with the flag set stops after that phase instead of
  taking the error path, in which both feeders start a frame. The Metalio Plus hung on the third turn
  of a book (30/10).
- `output_common/render_context.c`: both line queues are emptied before every frame; lines a short
  frame left behind kept the next frame from ever claiming its trigger line.
- `render.c`: the clear no longer stops on `render_context.error`. No push sets it; it still held
  the failure of the update the clear retries after, so the blind clear ran one push.
- `render.c`, `render_lcd.c`, `render_context.h`, `epdiy.h`: `epd_short_frame()`: the frame of the
  last update the LCD ended short and its counters at the end (lines claimed, fed, scanned, VSYNC
  batches, EOF interrupts), for the `[EPDF]` line. Over the update it also counts frames that took
  every line and scanned fewer (the last EOF after VSYNC, or a DMA held up mid-frame) and keeps the
  longest time between two EOFs and from the last EOF to VSYNC (`epd_lcd_frame_counts()`).
- `render.c`: on the Metalio Plus a frame the LCD ended short logs `frame ended short at phase N`; `line
  buffer underrun occurred!` is left to a line queue read empty (`underrun_row`). Both set
  `EPD_DRAW_EMPTY_LINE_QUEUE`, and the fourth session on the unit (31/10) read a short frame as an underrun.
- `lcd_driver.c`, `lcd_driver.h`, `render_lcd.c`, `epdiy.h`: bench builds only (`TENOR_PRESS_PROBE`):
  `epd_eof_dt_max_mark()`, the `esp_timer` time at which the longest gap between two EOFs of the last
  update ended and its frame, to set against other events timed on the unit's own clock.
- `lcd_driver.c`, `output_lcd/line_timing.h`: the line width prints in raw counts (line clocks, pixel clock in Hz, CKV period,
  high and low in RMT ticks, RMT rate); a rounded "16.4us" hid a 327-clock line against a 164-tick CKV. When the line in
  pixel clocks and the CKV period in RMT ticks differ in length (integer cross product), it prints `LINE_TIMING_MISMATCH` with the counts.
  Both go to the ROM console (`esp_rom_printf`): ESP_LOG does not reach the serial port in this build.
