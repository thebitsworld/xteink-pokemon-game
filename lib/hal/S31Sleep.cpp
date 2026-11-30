// ESP32-S31 light-sleep fixes, see S31Sleep.h. The MPLL part is inkdesk-metalio's
// components/metalio_bsp/sleep/s31_sleep.cc (MIT); the PSRAM clock handoff is the code inkdesk-metalio's
// s31_sleep_sdk.cmake patches into pmu_sleep.c, run here from wraps at the same two points of pmu_sleep_start() and
// pmu_sleep_finish() instead of rebuilding that object. Everything here may run with the flash cache off and the
// other CPU stalled: IRAM code, DRAM data, no logging, no allocation, no locks.
#include "S31Sleep.h"

#if defined(ESP_PLATFORM) && FREEINK_MCU_S31
#include <esp_attr.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <esp_sleep.h>
#include <sdkconfig.h>

extern "C" {
#include <esp_private/regi2c_ctrl.h>
#include <esp_private/rtc_clk.h>
#include <hal/psram_ctrlr_ll.h>
#include <hal/regi2c_ctrl_ll.h>
#include <hal/regi2c_impl.h>
#include <soc/hp_sys_clkrst_reg.h>
#include <soc/lp_clkrst_reg.h>
#include <soc/regi2c_bias.h>
#include <soc/rtc.h>
}

namespace {
DRAM_ATTR bool s_sdkSleep = false;     // inside s31_sleep::lightSleep()
DRAM_ATTR bool s_pmuSleep = false;     // inside pmu_sleep_start() for a light sleep
DRAM_ATTR bool s_handedOff = false;    // PSRAM clocks went to XTAL in this sleep
DRAM_ATTR bool s_regdmaBackup = false;  // mirror of pmu_sleep.c's s_pmu_sleep_regdma_backup_enabled
}  // namespace

extern "C" {
uint32_t __real_pmu_sleep_start(uint32_t, uint32_t, uint32_t, bool);
void __real_pmu_sleep_enable_regdma_backup(void);
void __real_pmu_sleep_disable_regdma_backup(void);
uint32_t __real_rtc_clk_mpll_get_freq(void);
void __real_rtc_clk_mpll_configure(uint32_t, uint32_t, bool);

void IRAM_ATTR __wrap_pmu_sleep_enable_regdma_backup(void) {
  s_regdmaBackup = true;
  __real_pmu_sleep_enable_regdma_backup();
}

void IRAM_ATTR __wrap_pmu_sleep_disable_regdma_backup(void) {
  s_regdmaBackup = false;
  __real_pmu_sleep_disable_regdma_backup();
}

uint32_t IRAM_ATTR __wrap_pmu_sleep_start(uint32_t wake, uint32_t reject, uint32_t mem, bool deep) {
  s_pmuSleep = !deep;
  s_handedOff = false;
  const uint32_t result = __real_pmu_sleep_start(wake, reject, mem, deep);
  s_pmuSleep = false;
  return result;
}

// pmu_sleep_start() reads the MPLL frequency once, after PSRAM entered half-sleep and its pins are held: the point
// where current ESP-IDF hands the PSRAM clocks to XTAL and turns the MPLL off.
uint32_t IRAM_ATTR __wrap_rtc_clk_mpll_get_freq(void) {
  const uint32_t mhz = __real_rtc_clk_mpll_get_freq();
  if (s_pmuSleep && s_sdkSleep && !s_handedOff && mhz != 0) {
#if CONFIG_SPIRAM
    _psram_ctrlr_ll_select_clk_source(PSRAM_CTRLR_LL_MSPI_ID_2, PSRAM_CLK_SRC_XTAL);
    _psram_ctrlr_ll_select_clk_source(PSRAM_CTRLR_LL_MSPI_ID_3, PSRAM_CLK_SRC_XTAL);
    if (!s_regdmaBackup) {
      _psram_ctrlr_ll_enable_core_clock(PSRAM_CTRLR_LL_MSPI_ID_2, false);
      _psram_ctrlr_ll_enable_module_clock(PSRAM_CTRLR_LL_MSPI_ID_2, false);
    }
#endif
    rtc_clk_mpll_disable();
    s_handedOff = true;
  }
  return mhz;
}

// pmu_sleep_finish() re-enables and reconfigures the MPLL first thing after a light sleep. Before its calibration:
// the startup bias and analog init the wake overwrote (Espressif 9726078b, as inkdesk-metalio); after it: the PSRAM
// clocks back to the MPLL, before PSRAM leaves half-sleep.
void IRAM_ATTR __wrap_rtc_clk_mpll_configure(uint32_t xtal, uint32_t frequency, bool clockOwned) {
  if (!s_pmuSleep || !s_sdkSleep) {
    __real_rtc_clk_mpll_configure(xtal, frequency, clockOwned);
    return;
  }
  const bool gateWasEnabled = regi2c_ctrl_ll_master_is_clock_enabled();
  _regi2c_ctrl_ll_master_enable_clock(true);
  _regi2c_impl_write_mask(I2C_BIAS, 0, I2C_BIAS_DREG_1P1, 7, 4, 12);
  _regi2c_impl_write_mask(I2C_BIAS, 0, I2C_BIAS_DREG_1P1_PVT, 3, 0, 12);
  esp_rom_delay_us(10);
  constexpr uint8_t kMpllBlock = 0x0b;
  _regi2c_impl_write_mask(kMpllBlock, 0, 1, 1, 0, 3);  // IR_CAL_EXT_CAP
  _regi2c_impl_write_mask(kMpllBlock, 0, 1, 2, 2, 1);  // IR_CAL_ENX_CAP
  REG_SET_FIELD(LP_AONCLKRST_MSPI_DIV_REG, LP_AONCLKRST_MSPI_FB_DIV, 9);
  _regi2c_impl_write_mask(kMpllBlock, 0, 3, 5, 4, 3);  // DHREF
  _regi2c_impl_write_mask(kMpllBlock, 0, 1, 2, 2, 0);  // IR_CAL_ENX_CAP
  __real_rtc_clk_mpll_configure(xtal, frequency, true);
  _regi2c_ctrl_ll_master_enable_clock(gateWasEnabled);
#if CONFIG_SPIRAM
  if (s_handedOff) {
    if (!s_regdmaBackup) {
      _psram_ctrlr_ll_enable_core_clock(PSRAM_CTRLR_LL_MSPI_ID_2, true);
      _psram_ctrlr_ll_enable_module_clock(PSRAM_CTRLR_LL_MSPI_ID_2, true);
    }
    _psram_ctrlr_ll_select_clk_source(PSRAM_CTRLR_LL_MSPI_ID_2, PSRAM_CLK_SRC_MPLL);
    _psram_ctrlr_ll_select_clk_source(PSRAM_CTRLR_LL_MSPI_ID_3, PSRAM_CLK_SRC_MPLL);
  }
#endif
}
}  // extern "C"

namespace s31_sleep {

void init() {
  REGI2C_WRITE_MASK(I2C_BIAS, I2C_BIAS_DREG_1P1, 12);
  REGI2C_WRITE_MASK(I2C_BIAS, I2C_BIAS_DREG_1P1_PVT, 12);
  ESP_LOGI("S31SLP", "MPLL calibration bias dreg=%u pvt=%u", REGI2C_READ_MASK(I2C_BIAS, I2C_BIAS_DREG_1P1),
           REGI2C_READ_MASK(I2C_BIAS, I2C_BIAS_DREG_1P1_PVT));
}

esp_err_t lightSleep() {
  s_sdkSleep = true;
  const esp_err_t err = esp_light_sleep_start();
  // CPU retention may resume outside the PMU wrapper: never let the wake-only paths leak into normal clock use.
  s_pmuSleep = false;
  s_sdkSleep = false;
  return err;
}

}  // namespace s31_sleep
#endif
