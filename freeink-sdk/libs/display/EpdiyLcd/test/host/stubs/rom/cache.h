#pragma once
#include <stdint.h>
// The fake's feeder delay (virtual_panel.h vp_feed_delay): every line a feeder converts starts with this preload.
void vp_feed_line(void);
static inline void Cache_Start_L1_DCache_Preload(uint32_t a, uint32_t s, uint32_t o) { (void)a; (void)s; (void)o; vp_feed_line(); }
