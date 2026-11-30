// Virtual panel for the host build of the epdiy LCD path (Metalio E-Ink4 Plus).
//
// man_ao.c stands in for the two things the host does not have: the S31 LCD_CAM /
// GDMA / RMT driver (lcd_driver.c) and FreeRTOS. Everything above them runs as
// shipped. The fake LCD pulls every line through the line-source callback the
// core installed and hands the bytes to a virtual 1216x684 glass, which reads
// them the way the vendor firmware drives this panel and rebuilds the gray level
// of each pixel from the phases it received. Each feeder (epd_prep) counts as one
// core at the highest priority: while both run, no other task leaves a semaphore wait.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "epd_waveform.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MA_W 1216
#define MA_H 684
#define MA_UNKNOWN (-1)

/// Forget the glass and start watching the given XOE / MODE GPIOs. Levels start
/// unknown, as a panel that kept an old image across a reset.
void ma_reset(int xoe_pin, int mode_pin);

/// Waveform the controller is expected to drive from the next update on, used to
/// decode each pixel's phase sequence back to its target level. NULL decodes with
/// the rail model only; a uniform push (epd_clear) always does.
void ma_expect(const EpdWaveformPhases* phases);

/// Net push a native-frame pixel received since ma_net_reset() (or ma_reset()): black
/// pushes count +1, white pushes -1, the unit of the potential Φ.
int ma_net(int x, int y);
void ma_net_reset(void);

/// Decoded level of a native-frame pixel (x < 1216, y < 684): 0 black .. 15 white,
/// MA_UNKNOWN when the phases it received match no row of the expected table.
int ma_level(int x, int y);

/// Same pixel addressed in the portrait 684x1216 frame, mapped the way the vendor
/// firmware maps it (epd_font24.h epd_logical_to_physical: xP = yL, yP = 683 - xL).
int ma_level_portrait(int xL, int yL);

/// Whether the pixel received any drive (not only holds) in the last update.
bool ma_driven(int x, int y);

/// Phase frames in the last update, and updates seen since ma_reset().
int ma_last_frames(void);
int ma_updates(void);

/// Bus faults since ma_reset(): frames sent while XOE or MODE was low, drive on the
/// padding lines past row 683, a data pin outside the panel's D0..D7.
int ma_faults(void);

/// The fake LCD runs as the S31 driver: two bounce buffers of 8 lines, both filled from the line source
/// before the frame starts, each EOF counting 8 lines scanned and refilling the buffer it freed with the
/// bounce two ahead. Fault knob: after `skip` more frames of the update path, one frame sends `eofs`
/// bounces and ends on VSYNC (86 is a whole frame), its last `late` EOFs after it, where the driver drops
/// them: neither counted nor refilled. A bounce sent before it was refilled carries what the buffer held.
void ma_short_frame(int skip, int eofs, int late);

/// Fault knob: after `skip` more frames of the update path, the DMA of one frame waits a bounce before
/// bounce `at`: the EOF that refills its buffer (two before) comes late, with the one after it, and both
/// are handled at the end of that wait. The LCD sends nothing on those 8 rows and the rest of the frame
/// one bounce lower; VSYNC, on the line count, ends it before the last bounce, whose EOF never comes.
/// Every line still leaves the queues. EOF times are virtual, 128 us a bounce (8 lines of 16 us).
void ma_dma_stall(int skip, int at);

/// Fault knob: after `skip` more frames of the update path, line `row` of one frame reads an empty queue, as the
/// ISR records an underrun (retrieve_line_isr): the line goes out undriven and the core's error flag is set.
void ma_scan_underrun(int skip, int row);

/// Fault knob: after `skip` more wakes, core 1's feeder wakes only once the frame of that phase is done; the
/// other feeder claims every line and starts the frame alone (a prefill up to one queue's room, 127 lines).
void ma_late_feeder(int skip);
/// Late wakes taken by ma_late_feeder since the program began.
int ma_late_fired(void);
/// Frames of the update path started with the core's error flag set (render_lcd.c, the error path), since the
/// program began.
int ma_error_starts(void);

/// Called by the core's feeder (render_lcd.c, built with MA_HOST) once it has written the owner of line l.
void ma_line_claimed(int l);

/// Real-time mode for the next frames of the update path (bounce_us > 0): the fake LCD sends one bounce
/// every bounce_us of wall time and takes a line the way the ISR does, without waiting for its feeder;
/// a line not yet committed is an underrun. 0 goes back to the virtual clock.
void ma_realtime(int bounce_us);
/// Wall time each feeder spends on every line it converts (the preload stub sleeps it), 0 for none.
void ma_feed_delay(int us);
void ma_feed_line(void);
/// The ESP_LOGE lines of the code under test since ma_errors_clear(), "tag: text\n" each (built with
/// MA_LOG_ERRORS; stubs/esp_log.h).
const char* ma_errors(void);
void ma_errors_clear(void);
/// Frames of the update path started, and starts dropped because a frame was out, since the program began.
int ma_frames_started(void);
int ma_double_starts(void);

/// The core's feeder state, read without locks by a hang probe.
typedef struct {
    int lines_prepared, lines_consumed, lines_total, error, current_frame;
    int queued[2];
    bool frame_out;
} ma_feed_state_t;
void ma_feed_state(ma_feed_state_t* st);

/// Write the decoded image as a binary PPM (unknown pixels red). portrait selects
/// the 684x1216 frame. Returns false if the file cannot be written.
bool ma_write_ppm(const char* path, bool portrait);

#ifdef __cplusplus
}
#endif
