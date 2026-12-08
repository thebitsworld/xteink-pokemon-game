#pragma once
// ESP32-S31 light sleep for the Metalio Plus standby. The IDF 6.1 in the prebuilt Arduino libraries (release/v6.1
// 94639ab7251) lacks two fixes the vendor firmware and inkdesk-metalio rely on, so S31Sleep.cpp adds them by linker
// wraps (pmu_sleep_start, rtc_clk_mpll_get_freq, rtc_clk_mpll_configure, pmu_sleep_enable/disable_regdma_backup):
//  - the MPLL analog initialisation before its calibration on every wake (Espressif commit 9726078b);
//  - the PMU PSRAM clock handoff: PSRAM clocks to XTAL before the sleep, back to MPLL right after the MPLL returns.
// scripts/metalio_plus/check_idf_commit.py stops the build when the libraries move to another IDF commit, since
// both depend on that commit's pmu_sleep.c.
#include <BoardConfig.h>

#if defined(ESP_PLATFORM) && FREEINK_MCU_S31
#include <esp_err.h>

namespace s31_sleep {

// Once at boot: the startup bias the MPLL calibration needs (DREG/PVT 12).
void init();
// esp_light_sleep_start() with the wraps above active for this one sleep.
esp_err_t lightSleep();

}  // namespace s31_sleep
#endif
