#include "HalPowerManager.h"

#include <BoardConfig.h>
#include <Logging.h>
#include <PowerManager.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <soc/soc_caps.h>

#include <cassert>

#include "HalGPIO.h"
#if SOC_PM_SUPPORT_EXT0_WAKEUP
#include <driver/rtc_io.h>
#endif

static bool s_chargeWake = false;
void HalPowerManager::setChargeWake(const bool on) { s_chargeWake = on; }

#if FREEINK_DEVICE_METALIO_PLUS
#include <BoardMetalioPlus.h>
#include <HalFrontlight.h>
#include <PlusBatteryLogic.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_rom_sys.h>
#include <esp_task_wdt.h>
#include <esp_rtc_time.h>
#include <esp_timer.h>

#include "S31Sleep.h"
#include <esp_attr.h>
#include <esp_system.h>
#include <hal/usb_serial_jtag_ll.h>
#include <hal/wdt_hal.h>
#include <soc/reg_base.h>
#include <soc/soc.h>

#include "PlusUsbRoute.h"
#include <soc/rtc.h>
#include <PlusCpuPolicy.h>
#include <esp_private/esp_clk_utils.h>

// xteink-pokemon: Metalio Plus, from thebitsworld/reader. Its power-off (15 pulses on the expander's P1.3) returns
// only while USB holds the unit up. Deep sleep would then have no wake source (the power key is on the expander,
// input.power is -1) and the rails would stay up, so it stays awake with the panel already off instead: Power
// restarts the firmware, and once the charger reports no input it powers off again. A charger read that fails
// counts as input present: never cut on a glitch. A reminder due at `alarmAtUs` by the RTC clock (0: none) restarts it as Power does.
// Returns only when the cable is gone and the standby waits for the reminder: within a day, or without a power-off
// (`offS` 0), as charging_layout::standbyRingsFor().
static void plusHoldWhileUsbPowered(const uint64_t alarmAtUs, const uint32_t offS) {
  namespace plus = freeink::metalio_plus;
  const auto powerDown = [] { return !(plus::readButtons() & plus::pinMask(plus::PIN_POWER_KEY)); };
  const auto inputPresent = [] {
    uint8_t status = 0;
    return !plus::readRegister8(plus::CHARGER_ADDR, plus::CHARGER_REG_STATUS1, status) ||
           (plus::vbusStatFromStatus1(status) != 0 &&
           plus::vbusStatFromStatus1(status) != plus::CHARGER_VBUS_STAT_OTG);  // 7: our own boost (USB-C audio)
  };
  LOG_INF("PWR", "Plus: USB holds the unit up; awake with the panel off until Power or unplug");
  while (powerDown()) delay(20);  // the press that asked for sleep
  for (;;) {
    const uint64_t nowUs = esp_rtc_get_time_us();
    if (alarmAtUs != 0 && nowUs >= alarmAtUs) esp_restart();
    for (int i = 0; i < 100; ++i) {  // 2 s between charger reads
      if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_reset();
      if (powerDown()) esp_restart();
      delay(20);
    }
    if (inputPresent()) continue;
    if (alarmAtUs != 0 && (offS == 0 || alarmAtUs - nowUs <= 24ULL * 3600 * 1000000ULL)) return;
    plus::powerOff();  // returns only if the cable came back
  }
}

// A charger read that fails counts as input present, as in plusHoldWhileUsbPowered().
static bool plusUsbInputPresent() {
  namespace plus = freeink::metalio_plus;
  uint8_t status = 0;
  return !plus::readRegister8(plus::CHARGER_ADDR, plus::CHARGER_REG_STATUS1, status) ||
         (plus::vbusStatFromStatus1(status) != 0 &&
           plus::vbusStatFromStatus1(status) != plus::CHARGER_VBUS_STAT_OTG);  // 7: our own boost (USB-C audio)
}

// The standby's look for a charger (setChargeWake), at a wake it makes anyway. As HalGPIO::isUsbConnected() decides, but
// a read that fails is no charger.
static bool plusChargerFound() {
  namespace plus = freeink::metalio_plus;
  uint8_t status = 0;
  if (plus::readRegister8(plus_battery::CHARGER_ADDR, plus_battery::CHARGER_STATUS1, status) &&
      plus_battery::cableFromStatus1(status))
    return true;
  uint8_t c[2] = {};
  return plus::readRegisters(plus_battery::GAUGE_ADDR, plus_battery::BQ_CURRENT, c, 2) &&
         static_cast<int16_t>(c[0] | (c[1] << 8)) > plus_battery::CURRENT_DEADBAND_MA;
}

// xteink-pokemon: light-sleep standby on battery, after inkdesk-metalio's metalio_standby.cc (CloudZao v2.0.83
// power_hw_light_sleep_once). enterDeepSleep() has already drawn the sleep screen, saved the state, shut the SD card
// down and put the panel to sleep (epdiyLcdEnd, TPS65185 to SLEEP). Here: frontlight off, SD and panel bus pins low,
// the expander's port 1 left with only the power key (and the RTC INT) as inputs so no other pin pulls the shared INT
// (GPIO2), the P5 rail cut, the bus latched, then light-sleep slices until Power (EXT1 on GPIO2). Power restarts the
// firmware, which reopens the book as after any wake; a timer slice keeps everything parked. Returns, with P5 back
// up, when the standby cannot start or after s_plusStandbyPowerOffS asleep (0: never): the caller then powers the unit off.
// What the last standby did, kept in RTC memory through its soft restart and printed after the next boot
// (plusStandbyReport): its serial lines are lost while USB re-enumerates.
struct PlusStandbyRecord {
  uint32_t magic;
  uint32_t slices;
  uint32_t sleptS;
  int32_t lastErr;
  uint32_t lastCause;
  uint32_t result;  // 0 running, 1 Power wake, 2 long standby -> power-off, 3 could not park, 4 Desk tick ran out,
                    // 5 a reminder came due (xteink-pokemon), 6 a charger was found (setChargeWake)
  uint32_t timerWakes;  // slices that ran out
  uint32_t strayWakes;  // EXT1 (GPIO2 low) without the power key down: the RTC INT, the accelerometer, a bounce
  uint32_t heldMs;      // how long Power was held on a Power wake (result 1)
  // xteink-pokemon: the deep-sleep standby (plusDeepStandbySleep). deep 1 while it runs; the times are the RTC clock's,
  // which keeps counting through deep sleep. deadlineUs 0 = no power-off.
  uint32_t deep;
  uint64_t sleepStartUs;
  uint64_t deadlineUs;
  uint64_t alarmUs;  // xteink-pokemon: a reminder due then (RTC clock), 0 none: the deep standby wakes for it
  uint32_t strayInputs;  // xteink-pokemon: the expander's inputs (port 1 << 8 | port 0) at the last stray wake
  uint32_t chargeWake;   // setChargeWake, for the boots of the deep standby
};
static constexpr uint32_t PLUS_STANDBY_MAGIC = 0x50535442;
RTC_NOINIT_ATTR static PlusStandbyRecord g_plusStandby;

#if defined(CROSSINK_PLUS_POWEROFF_TEST)
static constexpr uint32_t PLUS_STANDBY_SLICE_S = 60;  // test builds: the 2-minute power-off comes on time
#else
static constexpr uint32_t PLUS_STANDBY_SLICE_S = 600;
#endif
// After this long asleep the standby powers the unit off (then Power cold-boots it). The vendor firmware and
// inkdesk-metalio use 30 min; the owner picks it in Settings (setPlusStandbyPowerOffSeconds, 0 = never).
static uint32_t s_plusStandbyPowerOffS = 30 * 60;
// xteink-pokemon: a reminder due this long after the standby starts (setPlusStandbyAlarmMs); 0 none.
static uint64_t s_plusStandbyAlarmMs = 0;

// GPIO36 on the V1.4 boards this build drives (panel MODE on GPIO19) is ANA_SW, the analog switch that routes the
// USB-C data lines: high to the chip's USB-Serial/JTAG, low to the virtual-disk path. The vendor firmware and
// inkdesk-metalio drive it high at every boot and release any gpio_hold another firmware left on it; a light sleep
// let it drop and the port never came back after the standby's restart (30/11).
// Order as thebitsworld/reader's Gpio36.cpp (vendor metalio_hw.c): level first, then direction with the pull-up, then
// the old hold released, so the pin never dips low on the way (a dip drops the USB port). Then held, so a light sleep
// cannot let it fall in the first place; the next call releases and re-holds it.
static void plusUsbSwitchToSerial() {
  constexpr auto ANA_SW = GPIO_NUM_36;
  gpio_set_level(ANA_SW, 1);
  gpio_config_t c{};
  c.pin_bit_mask = 1ULL << ANA_SW;
  c.mode = GPIO_MODE_INPUT_OUTPUT;  // output only would read back 0 whatever the pin does
  c.pull_up_en = GPIO_PULLUP_ENABLE;
  gpio_config(&c);
  gpio_hold_dis(ANA_SW);
  gpio_set_level(ANA_SW, 1);
  esp_rom_delay_us(50);  // reader measured a false 0 when reading straight after raising it
  const int level = gpio_get_level(ANA_SW);
  gpio_hold_en(ANA_SW);
  if (level != 1) esp_rom_printf("[PWR] Plus: GPIO36 (ANA_SW) set high but reads %d\n", level);
}

// esp_restart() on the S31 resets the CPU only: after a light sleep the USB-Serial/JTAG then enumerated but did not
// answer ("device not functioning", 30/11). The RTC watchdog's RESET_SYSTEM resets the peripherals too and keeps
// RTC memory (the glass record, the standby record), as thebitsworld/reader's system restart does: stage 0 after
// 1 s, stage 1 RESET_RTC 10 s later as the net, guarding the flash boot as esp_restart_noos does. The next boot's
// IDF startup turns the RWDT off before setup().
[[noreturn]] static void plusSystemRestart() {
  wdt_hal_context_t w = RWDT_HAL_CONTEXT_DEFAULT();
  wdt_hal_init(&w, WDT_RWDT, 0, false);
  wdt_hal_write_protect_disable(&w);
  wdt_hal_config_stage(&w, WDT_STAGE0, rtc_clk_slow_freq_get_hz(), WDT_STAGE_ACTION_RESET_SYSTEM);
  wdt_hal_config_stage(&w, WDT_STAGE1, 10 * rtc_clk_slow_freq_get_hz(), WDT_STAGE_ACTION_RESET_RTC);
  wdt_hal_set_flashboot_en(&w, true);
  wdt_hal_enable(&w);
  wdt_hal_write_protect_enable(&w);
  for (;;) {
  }
}

static void plusSdPins(const bool low, const bool latch) {
  const auto& s = BoardConfig::ACTIVE.sdmmc;
  for (const int8_t pin : {s.clk, s.cmd, s.d0, s.d1, s.d2, s.d3}) {
    if (pin < 0) continue;
    const auto g = static_cast<gpio_num_t>(pin);
    if (low) {
      gpio_hold_dis(g);
      gpio_reset_pin(g);
      gpio_set_level(g, 0);
      gpio_set_direction(g, GPIO_MODE_OUTPUT);
      gpio_set_level(g, 0);
    }
    if (latch) gpio_hold_en(g);
  }
}

static void plusRestoreIntPin() {
  // IDF 6.1's EXT1 setup moves GPIO2 to the LP IO mux and holds it; give it back to the digital GPIO (inkdesk).
  const auto intPin = static_cast<gpio_num_t>(freeink::metalio_plus::EXPANDER_INT_GPIO);
  rtc_gpio_hold_dis(intPin);
  rtc_gpio_deinit(intPin);
  gpio_set_direction(intPin, GPIO_MODE_INPUT);
  gpio_pullup_en(intPin);
  gpio_pulldown_dis(intPin);
}

// xteink-pokemon: the expander while asleep, as inkdesk-metalio's ioexp_mask_for_sleep (from the vendor's): the power key
// and the RTC INT stay inputs, every other pin is driven - port 0 low (TPS control, its nINT and PWR_GOOD: inputs left
// there floated once the rails were cut and kept pulling the shared INT, ~3 stray EXT1 wakes a second in the owner's
// Desk log of 2026-12-06), the volume keys high (their idle level). The RTC INT must not be driven low: on 2026-12-07
// that (9c8628851) turned every deep-sleep tick after the first into an ESP_RST_PWR_GLITCH reset, so Desk redrew each
// minute with a clean (the owner saw the screen flash every minute). plusSleepExpander() sets the latch first, then the
// directions; plusWakeExpander() puts both back.
static constexpr uint16_t PLUS_SLEEP_INPUTS = static_cast<uint16_t>(
    freeink::metalio_plus::pinMask(freeink::metalio_plus::PIN_POWER_KEY) |
    freeink::metalio_plus::pinMask(freeink::metalio_plus::PIN_RTC_INT));
// The output register while asleep: the latch with the volume keys high. Written again after the rails are cut
// (setOutput writes the latch alone).
static bool plusSleepLatch() {
  namespace plus = freeink::metalio_plus;
  const uint16_t keysIdle = plus::pinMask(plus::PIN_VOLUME_UP) | plus::pinMask(plus::PIN_VOLUME_DOWN);
  return plus::expanderWrite16(2, static_cast<uint16_t>(plus::outputLatch() | keysIdle));
}
static bool plusSleepExpander() {
  return plusSleepLatch() && freeink::metalio_plus::expanderWrite16(6, PLUS_SLEEP_INPUTS);
}
static void plusWakeExpander() {
  namespace plus = freeink::metalio_plus;
  plus::expanderWrite16(6, static_cast<uint16_t>(~plus::OUTPUT_MASK));
  plus::expanderWrite16(2, plus::outputLatch());
}

// xteink-pokemon: the 4G + Bluetooth chip + amplifier rail (TCA P1.4) and the amplifier off while a standby sleeps,
// back on at the wake (the boot's expander init raises it again anyway: BOOT_OUTPUTS). It stayed on through every
// standby before: the owner's Desk battery log (2026-12-06) showed ~55 mA average, ~45 mA of it while asleep.
static void plusRadioRail(const bool on) {
  namespace plus = freeink::metalio_plus;
  if (!on) plus::setOutput(plus::PIN_AMP_ENABLE, false);
  plus::setOutput(plus::PIN_RADIO_POWER, on);
}

// tickMs > 0: Desk's battery loop (plusDeskTick) - the slices end when tickMs has passed, which restarts the firmware
// like Power does (result 4), and the long-standby power-off does not apply.
static void plusStandby(const uint32_t tickMs = 0) {
  namespace plus = freeink::metalio_plus;
  const auto powerDown = [] {
    uint16_t in = 0xFFFF;
    return plus::readInputs(in) && !(in & plus::pinMask(plus::PIN_POWER_KEY));
  };
  const auto intPin = static_cast<gpio_num_t>(plus::EXPANDER_INT_GPIO);

  Frontlight.setOn(false);
  plusSdPins(true, false);
  plus::panelBusHoldLow();
  delay(120);  // the TPS65185 needs >= 100 ms in SLEEP (datasheet 8.4)
  for (unsigned long t = millis(); powerDown() && millis() - t < 5000;) delay(20);  // the press that asked for sleep
  const bool pressOver = !powerDown();
  if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_delete(nullptr);

  uint32_t asleepS = 0;
  bool railCut = false;
  // Back to the firmware's own boot: P5 up for the touch controller, the keys as inputs again, and the press
  // released first, so the restarted firmware does not read it as a new Power press. Desk's tick judges a short
  // press from a long one by the time measured here (its own wait sees the key already up).
  const auto restart = [&](const uint32_t result) {
    const bool power = result == 1;
    g_plusStandby.result = result;
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (railCut) plus::setOutput(plus::PIN_CAM_SCREEN_POWER, true);
    if (railCut) plusRadioRail(true);
    plusWakeExpander();
    plusUsbSwitchToSerial();
    const unsigned long heldStart = millis();
    while (power && powerDown() && millis() - heldStart < 5000) delay(20);
    g_plusStandby.heldMs = power ? static_cast<uint32_t>(millis() - heldStart) : 0;
    plusSystemRestart();
  };
  g_plusStandby = {PLUS_STANDBY_MAGIC, 0, 0, 0, 0, 0, 0, 0, 0};
  const uint64_t tickStartUs = esp_rtc_get_time_us();
  for (;;) {
    if (!plusSleepExpander()) {
      LOG_ERR("PWR", "Plus standby: expander config failed");
      break;
    }
    delay(10);
    if (powerDown()) {  // pressed while parking, also between two slices
      if (tickMs != 0) {
        g_plusStandby.result = 1;  // a Desk tick: the press is Desk's (plusDeskTick measures it)
      } else if (pressOver) {
        restart(1);  // a wake: powering off here lost a reminder the standby waits for
      }
      break;
    }
    bool intHigh = false;
    for (int i = 0; i < 30 && !(intHigh = gpio_get_level(intPin) != 0); ++i) delay(20);
    if (!intHigh) {
      LOG_ERR("PWR", "Plus standby: GPIO2 stays low");
      break;
    }
    uint64_t sliceUs = static_cast<uint64_t>(PLUS_STANDBY_SLICE_S) * 1000000ULL;
    // A reminder due before the slice ends: wake for it (xteink-pokemon, PLAN 40).
    const uint64_t alarmUs = tickMs == 0 ? s_plusStandbyAlarmMs * 1000ULL : 0;
    if (alarmUs != 0) {
      const uint64_t goneUs = esp_rtc_get_time_us() - tickStartUs;
      const uint64_t leftUs = goneUs + 20000ULL < alarmUs ? alarmUs - goneUs : 20000ULL;
      if (leftUs < sliceUs) sliceUs = leftUs;
    }
    if (tickMs != 0) {
      // What is left of the tick by the RTC clock (stray EXT1 wakes come back here with less to go).
      const uint64_t goneUs = esp_rtc_get_time_us() - tickStartUs;
      const uint64_t tickUs = static_cast<uint64_t>(tickMs) * 1000ULL;
      const uint64_t leftUs = goneUs + 20000ULL < tickUs ? tickUs - goneUs : 20000ULL;
      if (leftUs < sliceUs) sliceUs = leftUs;
    }
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (esp_sleep_enable_ext1_wakeup_io(1ULL << plus::EXPANDER_INT_GPIO, ESP_EXT1_WAKEUP_ANY_LOW) != ESP_OK ||
        esp_sleep_enable_timer_wakeup(sliceUs) != ESP_OK) {
      LOG_ERR("PWR", "Plus standby: wake sources refused");
      break;
    }
    if (!railCut) {
      // xteink-pokemon: P5 (touch / camera / screen rail) stays ON while asleep. Cut, as the vendor firmware
      // and inkdesk-metalio do, the unit drew ~52 mA asleep; kept on, ~28 mA (owner's unit 2026-12-08, standby
      // load probe, four rounds each: the parts on P5 are likely fed back through their pins when it is cut).
      // Nothing else the probe tried moved the drain by more than 1-3 mA.
      railCut = plus::setOutput(plus::PIN_CAM_SCREEN_POWER, true);
      plusRadioRail(false);
      plusSleepLatch();
      plusSdPins(false, true);
      plus::panelBusLatch(true);
      // USB off for the whole standby: a cable plugged in while the chip sleeps then sees no device, instead of one
      // that enumerated and never answered ("device not functioning", 30/11). The wake's system reset turns it back on.
      usb_serial_jtag_ll_phy_enable_pad(false);
    }
    // The RTC clock: esp_timer does not advance through these light sleeps (measured 30/11: 1 s for ~30 s asleep).
    const uint64_t t0 = esp_rtc_get_time_us();
    const esp_err_t err = s31_sleep::lightSleep();
    const uint32_t sleptS = static_cast<uint32_t>((esp_rtc_get_time_us() - t0) / 1000000);
    plusRestoreIntPin();
    const bool power = powerDown();
    esp_rom_printf("[PWR] Plus standby: wake err=%d cause=%d power=%d slept=%us\n", static_cast<int>(err),
                   static_cast<int>(esp_sleep_get_wakeup_cause()), power ? 1 : 0, static_cast<unsigned>(sleptS));
    ++g_plusStandby.slices;
    g_plusStandby.sleptS += sleptS;
    g_plusStandby.lastErr = err;
    g_plusStandby.lastCause = static_cast<uint32_t>(esp_sleep_get_wakeup_cause());
    if (err != ESP_OK) break;
    if (!power) {
      if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER) {
        ++g_plusStandby.timerWakes;
      } else {
        ++g_plusStandby.strayWakes;
        uint16_t in = 0;
        if (plus::readInputs(in)) g_plusStandby.strayInputs = in;
      }
    }
    const bool tickDone = tickMs != 0 && !power && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER &&
                          esp_rtc_get_time_us() - tickStartUs + 50000ULL >= static_cast<uint64_t>(tickMs) * 1000ULL;
    const bool alarmDue = tickMs == 0 && alarmUs != 0 && !power &&
                          esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER &&
                          esp_rtc_get_time_us() - tickStartUs + 50000ULL >= alarmUs;
    const bool charger = s_chargeWake && tickMs == 0 && !power && !alarmDue && plusChargerFound();
    if (power || tickDone || alarmDue || charger) restart(power ? 1 : alarmDue ? 5 : charger ? 6 : 4);
    asleepS += sleptS;
    // Not before a reminder due within a day: the unit would be off when it comes.
    const bool alarmAhead = alarmUs != 0 && alarmUs <= 24ULL * 3600 * 1000000ULL;
    if (tickMs == 0 && !alarmAhead && s_plusStandbyPowerOffS != 0 && asleepS >= s_plusStandbyPowerOffS) break;
  }
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  plusRestoreIntPin();
  if (g_plusStandby.result != 1) {  // 1: Power while a Desk tick parked (kept for plusDeskTick)
    g_plusStandby.result = s_plusStandbyPowerOffS != 0 && asleepS >= s_plusStandbyPowerOffS ? 2 : 3;
  }
  // xteink-pokemon: the power-off deadline leaves P5 and the radio rail cut - the unit is about to power off, and
  // raising them there reset the chip with ESP_RST_PWR_GLITCH (owner's unit 2026-12-07, twice: the "off" unit came
  // back on and opened Desk). Any boot raises them again (BOOT_OUTPUTS).
  if (railCut && g_plusStandby.result != 2) {
    plus::setOutput(plus::PIN_CAM_SCREEN_POWER, true);
    plusRadioRail(true);
  }
  plusWakeExpander();
  LOG_INF("PWR", "Plus standby over after %us: powering off", static_cast<unsigned>(asleepS));
}

// xteink-pokemon: the deep-sleep standby (Settings > System > Device > Standby type: Deep sleep). The same parking as
// plusStandby (frontlight off, SD and panel bus pins low and held, the expander's port 1 down to the power key and the
// RTC INT, P5 cut, USB pad off), then esp_deep_sleep_start() woken by EXT1 on GPIO2 (the expander's INT, any low) or
// by the timer at the power-off deadline. Every wake is a fresh boot: plusDeepStandbyBoot() sorts it out before the
// panel or the card start - Power goes on as a standby wake (the book and the glass record, which lives in RTC memory,
// come back as after the light-sleep standby's restart), the deadline powers the unit off, anything else (the RTC or
// accelerometer INT, a bounce) parks and sleeps again. The RMT memory is forced on at epdiy's init (rmt_compat.c):
// after a deep sleep it stayed off and the panel stayed blank (Mikeung/metalio-4plus-firmware PATCHES.md #35).
// Returns only when it cannot park; the caller then powers off as after the light-sleep standby.
static bool s_plusDeepStandby = false;
// tickMs > 0 (first entry only): a Desk battery tick (deep = 3). The timer wakes it after tickMs and the boot goes on
// as a tick (result 4, plusDeskTickWake) - no power-off deadline, no reminder (Desk sizes the tick to the next one).
static void plusDeepStandbySleep(const bool firstEntry, const uint32_t tickMs = 0) {
  namespace plus = freeink::metalio_plus;
  const auto powerDown = [] {
    uint16_t in = 0xFFFF;
    return plus::readInputs(in) && !(in & plus::pinMask(plus::PIN_POWER_KEY));
  };
  const auto intPin = static_cast<gpio_num_t>(plus::EXPANDER_INT_GPIO);

  gpio.prepareForDeepSleep();  // a boot back into the standby comes here directly
  if (firstEntry) Frontlight.setOn(false);  // a boot back into the standby has not started the light
  plusSdPins(true, false);
  plus::panelBusHoldLow();
  if (firstEntry) delay(120);  // the TPS65185 needs >= 100 ms in SLEEP (datasheet 8.4)
  for (unsigned long t = millis(); powerDown() && millis() - t < 5000;) delay(20);
  if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_delete(nullptr);

  auto& r = g_plusStandby;
  if (firstEntry) {
    const uint64_t now = esp_rtc_get_time_us();
    r = {PLUS_STANDBY_MAGIC, 0, 0, 0, 0, 0, 0, 0, 0, 1, now, 0};
    r.chargeWake = s_chargeWake && tickMs == 0 ? 1 : 0;
    if (tickMs != 0) {
      r.deep = 3;
      r.alarmUs = now + static_cast<uint64_t>(tickMs) * 1000ULL;
    } else if (s_plusStandbyPowerOffS != 0) r.deadlineUs = now + static_cast<uint64_t>(s_plusStandbyPowerOffS) * 1000000ULL;
    // A reminder within a day (PLAN 40): wake for it, and no power-off before it.
    if (tickMs == 0 && s_plusStandbyAlarmMs != 0 && s_plusStandbyAlarmMs <= 24ULL * 3600 * 1000) {
      r.alarmUs = now + s_plusStandbyAlarmMs * 1000ULL;
      if (r.deadlineUs != 0 && r.deadlineUs < r.alarmUs) {
        r.deadlineUs = r.alarmUs + static_cast<uint64_t>(s_plusStandbyPowerOffS) * 1000000ULL;
      }
    }
  }
  const auto wakeNow = [&] {  // Power while parking: back as a Power wake, through the restart the light path uses
    r.result = 1;
    r.deep = 0;
    plusWakeExpander();
    plusUsbSwitchToSerial();
    plusSystemRestart();
  };
  if (!plusSleepExpander()) {
    LOG_ERR("PWR", "Plus deep standby: expander config failed");
    return;
  }
  delay(10);
  if (powerDown()) wakeNow();
  bool intHigh = false;
  for (int i = 0; i < 30 && !(intHigh = gpio_get_level(intPin) != 0); ++i) delay(20);
  if (!intHigh) {
    LOG_ERR("PWR", "Plus deep standby: GPIO2 stays low");
    plusWakeExpander();
    return;
  }
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  if (esp_sleep_enable_ext1_wakeup_io(1ULL << plus::EXPANDER_INT_GPIO, ESP_EXT1_WAKEUP_ANY_LOW) != ESP_OK) {
    LOG_ERR("PWR", "Plus deep standby: EXT1 refused");
    plusRestoreIntPin();
    plusWakeExpander();
    return;
  }
  // Keep GPIO2's pull-up through the sleep (the board has an external one too).
  rtc_gpio_pullup_en(intPin);
  rtc_gpio_pulldown_dis(intPin);
#if SOC_PM_SUPPORT_RTC_PERIPH_PD
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
#endif
  const uint64_t now = esp_rtc_get_time_us();
  const uint64_t wakeAtUs = r.alarmUs != 0 && (r.deadlineUs == 0 || r.alarmUs < r.deadlineUs) ? r.alarmUs : r.deadlineUs;
  if (wakeAtUs != 0) {
    const uint64_t leftUs = wakeAtUs > now + 1000000ULL ? wakeAtUs - now : 1000000ULL;
    esp_sleep_enable_timer_wakeup(leftUs);
  }
  plus::setOutput(plus::PIN_CAM_SCREEN_POWER, true);  // kept on: see plusStandby (cut, it drew ~24 mA more)
  plusRadioRail(false);
  plusSleepLatch();
  plusSdPins(false, true);
  plus::panelBusLatch(true);
  usb_serial_jtag_ll_phy_enable_pad(false);
  r.sleepStartUs = now;
  r.result = 0;
  esp_rom_printf("[PWR] Plus deep standby: sleeping (deadline in %us)\n",
                 r.deadlineUs != 0 ? static_cast<unsigned>((r.deadlineUs - now) / 1000000ULL) : 0u);
  esp_deep_sleep_start();
}

// Early in a boot (HalPowerManager::begin, after the expander is up and before the panel and the card): a wake from the
// deep-sleep standby.
static void plusDeepStandbyBoot() {
  namespace plus = freeink::metalio_plus;
  auto& r = g_plusStandby;
  if (r.magic != PLUS_STANDBY_MAGIC || (r.deep != 1 && r.deep != 3) || r.result != 0) return;
  const bool tick = r.deep == 3;
  r.deep = 2;  // handled; the report shows it was a deep standby
  if (esp_reset_reason() != ESP_RST_DEEPSLEEP) {
    r.result = 3;  // a reset ended it (a held Power, a flash): an ordinary boot
    return;
  }
  plusRestoreIntPin();
  const auto cause = esp_sleep_get_wakeup_cause();
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  const uint64_t now = esp_rtc_get_time_us();
  ++r.slices;
  r.sleptS += static_cast<uint32_t>((now - r.sleepStartUs) / 1000000ULL);
  r.lastCause = static_cast<uint32_t>(cause);
  uint16_t in = 0xFFFF;
  const bool power = plus::readInputs(in) && !(in & plus::pinMask(plus::PIN_POWER_KEY));
  if (power) {
    r.result = 1;  // a Power wake: the boot goes on and reopens the book (plusStandbyWake)
    const unsigned long heldStart = millis();
    for (uint16_t i = 0; plus::readInputs(i) && !(i & plus::pinMask(plus::PIN_POWER_KEY)) && millis() - heldStart < 5000;)
      delay(20);
    r.heldMs = static_cast<uint32_t>(millis() - heldStart);
    return;
  }
  if (tick && (cause == ESP_SLEEP_WAKEUP_TIMER || now + 1000000ULL >= r.alarmUs)) {
    ++r.timerWakes;
    r.result = 4;  // Desk's tick ran out: the boot goes on and draws the next minute (plusDeskTickWake)
    r.alarmUs = 0;
    return;
  }
  if (r.alarmUs != 0 && now + 1000000ULL >= r.alarmUs) {
    r.result = 5;  // a reminder: the boot goes on, as after Power, and shows it (plusStandbyWake)
    r.alarmUs = 0;
    return;
  }
  if (!tick && r.chargeWake == 1 && plusChargerFound()) {
    r.result = 6;  // a charger: this boot lays books out, then sleeps again (plusChargeWake)
    return;
  }
  if (cause == ESP_SLEEP_WAKEUP_TIMER || (r.deadlineUs != 0 && now + 1000000ULL >= r.deadlineUs)) {
    ++r.timerWakes;
    r.result = 2;
    esp_rom_printf("[PWR] Plus deep standby: %us asleep, powering off\n", static_cast<unsigned>(r.sleptS));
    plus::powerOff();  // returns only while USB holds the unit up: boot on
    return;
  }
  ++r.strayWakes;  // the RTC or accelerometer INT, a bounce: park and sleep again
  r.strayInputs = in;
  r.deep = tick ? 3 : 1;
  plusDeepStandbySleep(false);
  r.deep = 2;
  if (tick) {
    r.result = 4;  // could not park again: draw the tick now rather than power off in Desk
    return;
  }
  r.result = 3;
  plus::powerOff();
}

void HalPowerManager::setPlusDeepStandby(const bool deep) { s_plusDeepStandby = deep; }

// xteink-pokemon: CPU power saving on the S31 (PlusCpuPolicy.h). The MSPI speed mode follows the CPU clock as esp_pm's
// do_switch() does it: low-speed before a switch below the PSRAM threshold, high-speed again after one above it. Without
// the first call the AXI bus fell behind the 250 MHz PSRAM and the unit froze.
static bool s_plusCpuSaving = false;
void HalPowerManager::setPlusCpuSaving(const bool on) { s_plusCpuSaving = on; }

static bool s31SetCpuFrequencyMhz(const uint32_t mhz) {
  rtc_cpu_freq_config_t target{};
  if (!rtc_clk_cpu_freq_mhz_to_config(mhz, &target)) return false;
  esp_clk_utils_mspi_speed_mode_sync_before_cpu_freq_switching(target.source_freq_mhz, target.freq_mhz);
  const bool ok = setCpuFrequencyMhz(mhz);
  // From the clock actually running: a refused switch down leaves 240 MHz, and the MSPI goes back to high speed.
  rtc_cpu_freq_config_t now{};
  rtc_clk_cpu_freq_get_config(&now);
  esp_clk_utils_mspi_speed_mode_sync_after_cpu_freq_switching(now.source_freq_mhz, now.freq_mhz);
  LOG_INF("PWR", "Plus CPU %lu MHz (asked %lu)", static_cast<unsigned long>(now.freq_mhz), static_cast<unsigned long>(mhz));
  return ok;
}

// At boot: GPIO36 high and held (USB to the serial port), then the last standby's record printed 10, 30 and 60 s
// after boot, once the port is back. The USB pad itself needs nothing here: the standby turns it off before it
// sleeps and the wake's system reset brings it back at its default.
static PlusStandbyRecord s_lastStandby{};
static void plusStandbyReport(void*) {
  static int n = 0;
  ++n;
  const auto& r = s_lastStandby;
  if (r.magic != PLUS_STANDBY_MAGIC) {  // no standby before this boot: the RTC words are whatever was there
    LOG_INF("PWR", "Plus standby report %d: reset=%d previous=0", n, static_cast<int>(esp_reset_reason()));
    return;
  }
  LOG_INF("PWR", "Plus standby report %d: reset=%d previous=1 slices=%u slept=%us err=%d cause=%u result=%u "
          "timer=%u stray=%u deep=%u", n,
          static_cast<int>(esp_reset_reason()), static_cast<unsigned>(r.slices),
          static_cast<unsigned>(r.sleptS), static_cast<int>(r.lastErr), static_cast<unsigned>(r.lastCause),
          static_cast<unsigned>(r.result), static_cast<unsigned>(r.timerWakes), static_cast<unsigned>(r.strayWakes),
          static_cast<unsigned>(r.deep));
}

void HalPowerManager::setPlusStandbyPowerOffSeconds(const uint32_t seconds) { s_plusStandbyPowerOffS = seconds; }

void HalPowerManager::setPlusStandbyAlarmMs(const uint64_t ms) { s_plusStandbyAlarmMs = ms; }

bool HalPowerManager::plusStandbyWake() {
  return s_lastStandby.magic == PLUS_STANDBY_MAGIC && (s_lastStandby.result == 1 || s_lastStandby.result == 5);
}

bool HalPowerManager::plusAlarmWake() { return s_lastStandby.magic == PLUS_STANDBY_MAGIC && s_lastStandby.result == 5; }

bool HalPowerManager::plusChargeWake() { return s_lastStandby.magic == PLUS_STANDBY_MAGIC && s_lastStandby.result == 6; }

bool HalPowerManager::plusDeskTickWake() {
  return s_lastStandby.magic == PLUS_STANDBY_MAGIC && s_lastStandby.result == 4;
}

bool HalPowerManager::plusLastStandbyStats(StandbyStats& out) {
  const auto& r = s_lastStandby;
  if (r.magic != PLUS_STANDBY_MAGIC) return false;
  out.slices = r.slices;
  out.sleptS = r.sleptS;
  out.timerWakes = r.timerWakes;
  out.strayWakes = r.strayWakes;
  out.strayInputs = r.strayInputs;
  out.deep = r.deep;
  out.result = r.result;
  out.lastErr = r.lastErr;
  return true;
}

uint32_t HalPowerManager::plusWakeHeldMs() {
  return s_lastStandby.magic == PLUS_STANDBY_MAGIC && s_lastStandby.result == 1 ? s_lastStandby.heldMs : 0;
}

void HalPowerManager::plusDeskTick(const uint32_t ms) {
  if (esp_task_wdt_status(nullptr) == ESP_OK) esp_task_wdt_delete(nullptr);
  gpio.prepareForDeepSleep();  // ends the touch sampling, as in startDeepSleep
  // xteink-pokemon: light sleep between ticks. Deep-sleep ticks (v2.5.1) ended in an ESP_RST_PWR_GLITCH reset whenever
  // the chip slept more than ~30 s (owner's logs 2026-12-07: resume-r14 every minute once the stray wakes were gone;
  // 24 s was fine), so Desk redrew each minute with a clean. Most of v2.5.0's drain was the radio rail and the stray
  // wakes, both handled in plusStandby now. plusDeepStandbySleep's tick mode stays for when the glitch is understood.
  constexpr bool kDeepSleepTicks = false;
  if (kDeepSleepTicks) plusDeepStandbySleep(true, ms == 0 ? 1000 : ms);
  plusStandby(ms == 0 ? 1000 : ms);
  // Back here only when Power came while parking (result 1) or the park failed (3): restart either way; Desk's run is
  // armed in RTC memory and the boot resumes it.
  if (g_plusStandby.result == 1) {
    namespace plus = freeink::metalio_plus;
    const unsigned long heldStart = millis();
    for (uint16_t in = 0; plus::readInputs(in) && !(in & plus::pinMask(plus::PIN_POWER_KEY)) &&
                          millis() - heldStart < 5000;) {
      delay(20);
    }
    g_plusStandby.heldMs = static_cast<uint32_t>(millis() - heldStart);
  }
  plusUsbSwitchToSerial();
  plusSystemRestart();
}

// ---- USB Drive (PlusUsbRoute.h) ----

extern "C" bool tud_disconnect(void);
extern "C" bool tud_connect(void);

bool plusUsbRouteToOtg() {
  constexpr auto ANA_SW = GPIO_NUM_36;
  constexpr uint32_t kUsbUnplugMs = 600;  // long enough for any hub to report the serial port's unplug
  constexpr uint32_t kUsbRouteSettleMs = 100;
  // Synopsys DWC OTG of the S31 HS controller: GOTGCTL, B-session valid and the VBUS/A/B-valid overrides.
  constexpr uint32_t kGotgctl = DR_REG_USB_OTGHS_BASE + 0x000;
  constexpr uint32_t kBSesVld = 1u << 19;
  constexpr uint32_t kVbusOverride = (1u << 2) | (1u << 3) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7);
  tud_disconnect();
  // The serial port's pull-up off the bus first: otherwise Windows kept the COM port "present but not functioning"
  // and never enumerated the drive (inkdesk).
  usb_serial_jtag_ll_phy_enable_pad(false);
  delay(kUsbUnplugMs);
  gpio_hold_dis(ANA_SW);  // a held level (this firmware holds it high) would ignore the write
  gpio_set_level(ANA_SW, 0);
  esp_rom_delay_us(50);
  const int level = gpio_get_level(ANA_SW);
  gpio_hold_en(ANA_SW);
  delay(kUsbRouteSettleMs);
  tud_connect();
  delay(50);
  const uint32_t otg = REG_READ(kGotgctl);
  if ((otg & kBSesVld) == 0) {
    REG_WRITE(kGotgctl, otg | kVbusOverride);
    LOG_INF("USB", "Plus: no B-session valid (GOTGCTL=0x%08lx): VBUS/B-valid forced", static_cast<unsigned long>(otg));
  }
  LOG_INF("USB", "Plus: cable on the OTG controller (ANA_SW reads %d)", level);
  return level == 0;
}

[[noreturn]] void plusUsbRouteToSerialAndRestart() {
  gpio.prepareForDeepSleep();  // this restart runs no shutdown handler: no touch read may be cut by it
  tud_disconnect();
  delay(250);  // the PC sees the drive leave before the serial port comes back
  plusUsbSwitchToSerial();
  usb_serial_jtag_ll_phy_set_defaults();
  usb_serial_jtag_ll_phy_enable_pad(true);
  delay(100);
  plusSystemRestart();
}

bool plusUsbRouteToOtgHost() {
  constexpr auto ANA_SW = GPIO_NUM_36;
  gpio_hold_dis(ANA_SW);  // held high by plusUsbSwitchToSerial
  gpio_set_level(ANA_SW, 0);
  esp_rom_delay_us(50);
  const int level = gpio_get_level(ANA_SW);
  gpio_hold_en(ANA_SW);
  delay(20);
  return level == 0;
}

void plusUsbRouteHostBackToSerial() { plusUsbSwitchToSerial(); }

static void plusStandbyBoot() {
  plusUsbSwitchToSerial();
  plusDeepStandbyBoot();
  s_lastStandby = g_plusStandby;
  g_plusStandby.magic = 0;
  for (const uint64_t sec : {10ULL, 30ULL, 60ULL}) {
    esp_timer_handle_t t = nullptr;
    const esp_timer_create_args_t args = {plusStandbyReport, nullptr, ESP_TIMER_TASK, "plus_sby", false};
    if (esp_timer_create(&args, &t) == ESP_OK) esp_timer_start_once(t, sec * 1000000ULL);
  }
}
#endif

#if FREEINK_DEVICE_EEGO_A4 || FREEINK_DEVICE_PICCO
#include <HalFrontlight.h>
#endif

#if FREEINK_DEVICE_PICCO
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_rtc_time.h>

#include "BatteryEstimateRetention.h"

namespace {
RTC_NOINIT_ATTR BatteryEstimateRetention retainedBattery;

// Main-loop charging polls and render-task status bars share this estimate.
// Reuse the already-created power mutex; no extra heap allocation or task.
class BatterySampleLock {
 public:
  explicit BatterySampleLock(SemaphoreHandle_t mutex) : mutex_(mutex) {
    if (mutex_) xSemaphoreTake(mutex_, portMAX_DELAY);
  }
  ~BatterySampleLock() {
    if (mutex_) xSemaphoreGive(mutex_);
  }
  BatterySampleLock(const BatterySampleLock&) = delete;
  BatterySampleLock& operator=(const BatterySampleLock&) = delete;

 private:
  SemaphoreHandle_t mutex_;
};
}  // namespace
#endif

HalPowerManager powerManager;  // Singleton instance

namespace {
void disableWiFiBeforeDeepSleep() {
  const wifi_mode_t wifiMode = WiFi.getMode();
  if (wifiMode == WIFI_MODE_NULL) {
    return;
  }

  LOG_DBG("PWR", "Disabling WiFi before deep sleep (mode=%d)", static_cast<int>(wifiMode));
  if (wifiMode & WIFI_MODE_AP) {
    WiFi.softAPdisconnect(true);
  }
  if (wifiMode & WIFI_MODE_STA) {
    WiFi.disconnect(true);
  }
  delay(30);
  WiFi.mode(WIFI_OFF);
  delay(30);
}
}  // namespace

void HalPowerManager::begin() {
#if FREEINK_DEVICE_METALIO_PLUS
  s31_sleep::init();  // xteink-pokemon: MPLL calibration bias for light-sleep wakes
  plusStandbyBoot();
#endif
#if SOC_PM_SUPPORT_EXT0_WAKEUP && !FREEINK_MCU_S31
  // A sleep that waited for the charger (setChargeWake) left its STAT pin with the RTC.
  if (const int8_t stat = BoardConfig::ACTIVE.batteryChargeStatus;
      stat >= 0 && rtc_gpio_is_valid_gpio(static_cast<gpio_num_t>(stat))) {
    rtc_gpio_deinit(static_cast<gpio_num_t>(stat));
  }
#endif
  if (BoardConfig::ACTIVE.batteryAdc >= 0) {
    pinMode(BoardConfig::ACTIVE.batteryAdc, INPUT);
  }
#if FREEINK_DEVICE_PICCO
  if (BatteryMonitor::configureCharger()) {
    LOG_INF("PWR", "Charger configured");
  } else {
    LOG_ERR("PWR", "Charger configuration failed");
  }
#endif
  normalFreq = getCpuFrequencyMhz();
  modeMutex = xSemaphoreCreateMutex();
  assert(modeMutex != nullptr);
}

bool HalPowerManager::updateBatteryCalibration() {
  if (BoardConfig::ACTIVE.board != BoardConfig::Board::XteinkX3 &&
      BoardConfig::ACTIVE.board != BoardConfig::Board::XteinkX3Uc8279)
    return false;

  // The SDK performs one best-effort attempt per boot. False is terminal,
  // including I2C failure; an interrupted/failed load is retried next boot.
  const bool wasPending = batteryCalibrationPending;
  batteryCalibrationPending = BatteryMonitor::loadDesignCapacity();
  if (wasPending && !batteryCalibrationPending) {
    _batteryPollStarted = false;  // Sample the corrected gauge on the next battery read.
    LOG_INF("PWR", "X3 battery capacity check finished");
  }
  return batteryCalibrationPending;
}

void HalPowerManager::setPowerSaving(bool enabled) {
  if (normalFreq <= 0) {
    return;  // invalid state
  }

  if (modeMutex != nullptr) {
    xSemaphoreTake(modeMutex, portMAX_DELAY);
  }

  auto wifiMode = WiFi.getMode();
  if (wifiMode != WIFI_MODE_NULL) {
    // Wifi is active, force disabling power saving
    enabled = false;
  }

  const bool locked = lockCount > 0;

#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: the S31 lowers its clock only with CPU power saving on (default off): setCpuFrequencyMhz() alone
  // froze the unit 2-4 s after 240 -> 80 MHz and drew a white screen after raising it again (thebitsworld/reader,
  // 09/11). s31SetCpuFrequencyMhz() adds the MSPI speed-mode switch esp_pm makes; see PlusCpuPolicy.h. Audio is
  // passed in through setPlusCpuSaving (main.cpp), Wi-Fi was handled above.
  {
    plus_cpu::Inputs in;
    in.savingOn = s_plusCpuSaving;
    in.locked = locked;
    in.wifiOn = wifiMode != WIFI_MODE_NULL;
    in.idleRequested = enabled;
    enabled = plus_cpu::evaluate(in) == plus_cpu::State::Idle;
  }
  const auto setCpuFrequencyMhz = [](const uint32_t mhz) { return s31SetCpuFrequencyMhz(mhz); };
#elif FREEINK_MCU_S31
  enabled = false;
#endif
  if (!locked && enabled && !isLowPower) {
    LOG_DBG("PWR", "Going to low-power mode");
    if (!setCpuFrequencyMhz(LOW_POWER_FREQ)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", LOW_POWER_FREQ);
      if (modeMutex != nullptr) {
        xSemaphoreGive(modeMutex);
      }
      return;
    }
    isLowPower = true;

  } else if ((!enabled || locked) && isLowPower) {
    LOG_DBG("PWR", "Restoring normal CPU frequency");
    if (!setCpuFrequencyMhz(normalFreq)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", normalFreq);
      if (modeMutex != nullptr) {
        xSemaphoreGive(modeMutex);
      }
      return;
    }
    isLowPower = false;
  }

  if (modeMutex != nullptr) {
    xSemaphoreGive(modeMutex);
  }

  // Otherwise, no change needed
}

void HalPowerManager::startDeepSleep(HalGPIO& gpio) const {
#if FREEINK_DEVICE_EEGO_A4 || FREEINK_DEVICE_PICCO
  // The light and touch share I2C. Turn the light off before touch releases it.
  Frontlight.setOn(false);
  if (!gpio.prepareForDeepSleep()) LOG_ERR("PWR", "Touch sleep preparation failed");
#endif
  // Once started, let the SDK exit configuration mode and seal the gauge.
  // Sleep runs on the main task after rendering has stopped. The SDK bounds
  // every wait; ordinary sleep has no delay once the startup check is done.
  while (batteryCalibrationPending && BatteryMonitor::loadDesignCapacity()) {
    delay(20);
  }
  disableWiFiBeforeDeepSleep();

#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: the Plus powers off rather than sleeps; Power cold-boots it. Keep the serial port up: on a
  // cable it stays awake in the USB hold, where end() would drop the port.
  gpio.prepareForDeepSleep();  // ends the touch sampling: no transfer may be running when the chip sleeps
  // On battery: light-sleep standby, which restarts into the book on Power and powers off after a long standby.
  // "Standby before power off: Immediately" skips the standby, unless a reminder is due within a day: then the
  // standby waits for it and powers off right after its first slice once the reminder is past.
  bool standby = true;
  if (s_plusStandbyPowerOffS == PLUS_POWER_OFF_NOW) {
    const bool alarmSoon = s_plusStandbyAlarmMs != 0 && s_plusStandbyAlarmMs <= 24ULL * 3600 * 1000;
    standby = alarmSoon;
    s_plusStandbyPowerOffS = 1;
  }
  const uint64_t alarmAtUs =
      s_plusStandbyAlarmMs != 0 ? esp_rtc_get_time_us() + s_plusStandbyAlarmMs * 1000ULL : 0;
  for (;;) {
    if (standby && !plusUsbInputPresent()) {
      if (s_plusDeepStandby) plusDeepStandbySleep(true);  // returns only when it cannot park
      else plusStandby();
    }
    g_plusStandby.lastErr = 0x0FF0;  // the boot log tells a reset during the power-off pulses by this mark
    freeink::metalio_plus::powerOff();
    plusHoldWhileUsbPowered(alarmAtUs, s_plusStandbyPowerOffS);  // on a cable
    // The standby takes over, with what is left to the reminder.
    const uint64_t nowUs = esp_rtc_get_time_us();
    s_plusStandbyAlarmMs = alarmAtUs > nowUs ? (alarmAtUs - nowUs) / 1000ULL + 1 : 1;
    standby = true;
  }
#endif

#ifdef ENABLE_SERIAL_LOG
  // Tear down HWCDC so the host sees a clean disconnect and the peripheral
  // doesn't hold power domains that interfere with USB-powered GPIO wake.
  // logSerial is the raw HWCDC reference; Serial is the MySerialImpl proxy
  // (which doesn't expose end()).
  logSerial.end();
#endif

#if !SOC_PM_SUPPORT_EXT1_WAKEUP
  // Release every configured battery latch. BoardConfig owns the pin mapping;
  // the collision guard prevents a stale/mismatched profile from driving a
  // display or SD bus pin low and holding it through sleep.
  for (const int8_t pin : {BoardConfig::ACTIVE.power.latch0, BoardConfig::ACTIVE.power.latch1}) {
    if (pin < 0 || BoardConfig::latchConflictsWithBus(pin)) continue;
    const auto latch = static_cast<gpio_num_t>(pin);
    gpio_set_direction(latch, GPIO_MODE_OUTPUT);
    gpio_set_level(latch, 0);
    gpio_hold_en(latch);
  }
#else
  // Keep configured power latches asserted through deep sleep. The SDK isolates
  // GPIO pads before sleeping, so an unheld latch can float LOW once external
  // power is removed and turn a fast wake into a cold boot. This is deliberately
  // complementary to the C3 path above, where the battery latch must go LOW.
  for (const int8_t pin : {BoardConfig::ACTIVE.power.latch0, BoardConfig::ACTIVE.power.latch1}) {
    if (pin < 0 || BoardConfig::latchConflictsWithBus(pin)) continue;
    const auto latch = static_cast<gpio_num_t>(pin);
    gpio_hold_dis(latch);
    gpio_set_direction(latch, GPIO_MODE_OUTPUT);
    gpio_set_level(latch, 1);
    gpio_hold_en(latch);
  }
#endif

  // Cut the gated peripheral rails (touch/SD/EPD on boards like the Sticky) and
  // hold the enables off through deep sleep — otherwise the GT911 and SD card
  // stay powered all through "off" and drain the battery. No-op on boards with
  // no switched rails (X4/X3). Trade-off: no touch-to-wake; wake is the power
  // button. Must run after display.deepSleep() so the panel controller gets its
  // deep-sleep command while its rail is still up (enterDeepSleep() in main.cpp
  // guarantees that ordering).
  freeink::PowerManager::powerDownRailsForSleep();

  // The SDK convenience helper currently isolates every GPIO after arming the
  // wake source. On the ESP32-C3 that overwrites the power pin's sleep input
  // configuration, so short presses can be missed. Isolate first, then restore
  // and arm the board-configured power pin immediately before sleeping.
  freeink::PowerManager::waitForPowerButtonRelease();
#if !FREEINK_MCU_S31  // IDF 6 (ESP32-S31) has neither call; the Metalio Plus powers off above instead
  esp_sleep_config_gpio_isolate();
#endif
  freeink::PowerManager::armPowerButtonWakeup();
#if SOC_PM_SUPPORT_EXT0_WAKEUP && !FREEINK_MCU_S31
  // The charger's STAT line as a second wake pin (setChargeWake). Its level, not an edge, wakes: never armed while it
  // already says charging. No pull, as when awake (BatteryMonitor); the RTC pads are powered for Power's pull-up already.
  if (const int8_t stat = BoardConfig::ACTIVE.batteryChargeStatus; s_chargeWake && stat >= 0) {
    const auto pin = static_cast<gpio_num_t>(stat);
    const int charging = BoardConfig::ACTIVE.batteryChargeStatusActiveHigh ? HIGH : LOW;
    if (rtc_gpio_is_valid_gpio(pin) && digitalRead(stat) != charging) {
      rtc_gpio_pullup_dis(pin);
      rtc_gpio_pulldown_dis(pin);
      esp_sleep_enable_ext0_wakeup(pin, charging == HIGH ? 1 : 0);
    }
  }
#endif
#if !FREEINK_MCU_S31
  gpio_deep_sleep_hold_en();
#endif
  esp_deep_sleep_start();
}

#if FREEINK_DEVICE_PICCO
bool HalPowerManager::holdWhileUsbPowered(HalGPIO& gpio, void (*onStatus)(void*, bool, uint16_t), void* context,
                                          void (*afterPoll)(void*, const ChargerStatus&)) const {
  if (!gpio.isUsbConnected()) return false;
  disableWiFiBeforeDeepSleep();
  const auto powerPin = static_cast<gpio_num_t>(BoardConfig::ACTIVE.input.power);
  // Input capture has stopped, but its GPIO handler remains installed. Wake
  // setup changes this pin from edge to level triggering; mask the normal CPU
  // interrupt first so a held wake press cannot trap us in an interrupt storm.
  // GPIO/RTC wake detection is independent of this runtime interrupt mask.
  const bool canLightSleep = gpio_intr_disable(powerPin) == ESP_OK;
  if (!canLightSleep) LOG_ERR("PWR", "Could not mask Power interrupt; using USB sleep polling");
  // Ignore the press that requested sleep. Picco Power is active-low.
  while (digitalRead(powerPin) == LOW) delay(10);
  LOG_INF("PWR", "USB power present, holding sleep screen");
  unsigned long lastStatusMs = 0;
  bool firstPoll = true;
  int lastPercent = -1;
  bool lastCharging = false;
  const BatteryMonitor battery;
  while (gpio.isUsbConnected()) {
    const auto now = millis();
    if ((onStatus || afterPoll) && (firstPoll || now - lastStatusMs >= BATTERY_POLL_MS)) {
      firstPoll = false;
      lastStatusMs = now;
      const uint16_t percent = onStatus ? getBatteryPercentage() : 0;
      const auto status = battery.readStatus();
      // USB presence is not active charging; omit the bolt on unknown status.
      const bool charging = status.chargingKnown && status.charging;
      if (onStatus && (percent != lastPercent || charging != lastCharging)) {
        lastPercent = percent;
        lastCharging = charging;
        onStatus(context, charging, percent);
      }
      if (afterPoll) afterPoll(context, status);
    }
    if (canLightSleep) {
      esp_sleep_enable_timer_wakeup(30ULL * 1000 * 1000);
      gpio_wakeup_enable(powerPin, GPIO_INTR_LOW_LEVEL);
      esp_sleep_enable_gpio_wakeup();
      esp_light_sleep_start();
      gpio_wakeup_disable(powerPin);
      // Do not leave the level interrupt armed when input is initialized on wake.
      gpio_set_intr_type(powerPin, GPIO_INTR_DISABLE);
      esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    } else {
      delay(50);
    }
    if (digitalRead(powerPin) == LOW) return true;
  }
  return false;
}
#endif

#if FREEINK_DEVICE_PICCO
void HalPowerManager::restoreBatteryAfterSleep(bool usbSleepWake) {
  const uint64_t nowMs = esp_rtc_get_time_us() / 1000;
  const bool sleepWake = esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_UNDEFINED;
  _batteryResumed = (sleepWake || usbSleepWake) && retainedBattery.restore(_batteryEstimate, nowMs);
  if (_batteryResumed) {
    _batterySampleRtcMs = retainedBattery.sampledAtMs;
  } else {
    retainedBattery.marker = 0;
  }
}

uint16_t HalPowerManager::getPiccoBatteryPercentage() const {
  const BatterySampleLock lock(modeMutex);
  const unsigned long now = millis();
  if (_batteryPollStarted && now - _batteryLastPollMs < BATTERY_POLL_MS) return _batteryEstimate.percentage();
  _batteryLastPollMs = now;
  _batteryPollStarted = true;

  static const BatteryMonitor battery;
  const BatteryMonitor::Status sample = battery.readStatus();
  if (!sample.percentageKnown || !sample.millivoltsKnown) {
    LOG_ERR("PWR", "Battery voltage unavailable; keeping previous estimate");
    return _batteryEstimate.percentage();
  }
  const uint64_t nowRtcMs = esp_rtc_get_time_us() / 1000;
  const uint64_t elapsedMs = nowRtcMs >= _batterySampleRtcMs ? nowRtcMs - _batterySampleRtcMs : 0;
  _batteryEstimate.update(sample, static_cast<uint32_t>(std::min<uint64_t>(elapsedMs, UINT32_MAX)));
  _batterySampleRtcMs = nowRtcMs;
  // RTC RAM only: no SD/NVS writes and no additional sleep-time power domains.
  retainedBattery.save(_batteryEstimate, nowRtcMs);
  return _batteryEstimate.percentage();
}
#endif

uint16_t HalPowerManager::getBatteryPercentage() const {
#if FREEINK_DEVICE_PICCO
  return getPiccoBatteryPercentage();
#endif
  static const BatteryMonitor battery;
  const bool hasGauge = BoardConfig::ACTIVE.batteryGauge.gaugeAddr != 0;
  const unsigned long now = millis();
  if (_batteryPollStarted && (now - _batteryLastPollMs) < BATTERY_POLL_MS) {
    return hasGauge ? _batteryCachedPercent : _batteryCachedPercent / 10;
  }

  _batteryLastPollMs = now;
  if (hasGauge) {
    _batteryPollStarted = true;
    uint16_t percent = 0;
#if FREEINK_DEVICE_METALIO_PLUS
    // xteink-pokemon: the BQ27220's StateOfCharge; the vendor's voltage line when the SoC does not answer or cannot be
    // right (PlusBatteryLogic.h displayPercent). Read-only: both are standard gauge commands.
    uint16_t soc = 0;
    const bool socKnown = battery.readPercentageChecked(soc);
    const uint16_t mv = battery.readMillivolts();
    if (!plus_battery::displayPercent(socKnown, soc, mv != 0, mv, percent)) {
      return _batteryCachedPercent;
    }
#else
    if (!battery.readPercentageChecked(percent)) {
      return _batteryCachedPercent;
    }
#endif
    _batteryCachedPercent = percent;
    return _batteryCachedPercent;
  }

  // Smooth once per poll, independent of how many times the UI measures or draws it.
  const uint16_t percent = battery.readPercentage();
  if (!_batteryPollStarted) {
    _batteryCachedPercent = 10 * percent;
  } else {
    _batteryCachedPercent = (_batteryCachedPercent * 9 + percent * 10) / 10;
  }
  _batteryPollStarted = true;
  return _batteryCachedPercent / 10;
}

#if CROSSINK_BATTERY_DIAG_LOG
bool HalPowerManager::getBatteryDiagnostics(BatteryDiagnostics& out, const ChargerStatus* observed) const {
#if FREEINK_DEVICE_PICCO
  const BatterySampleLock lock(modeMutex);
#endif
  // Function-local like getBatteryPercentage()'s: BoardConfig::ACTIVE is only
  // resolved once HalGPIO::begin() has run the X3/X4 probe, so a file-scope
  // instance could be constructed against an unresolved profile.
  static const BatteryMonitor battery;
  const auto status = observed ? *observed : battery.readStatus();
  if (!status.supported) {
    LOG_ERR("PWR", "Battery diagnostics unsupported on this board");
    return false;
  }
  out.soc = status.percentage;
  out.millivolts = status.millivolts;
  out.charging = status.charging;
  out.socKnown = status.percentageKnown;
  out.millivoltsKnown = status.millivoltsKnown;
  out.chargingKnown = status.chargingKnown;
  out.externalPower = status.externalPower;
  out.externalPowerKnown = status.externalPowerKnown;
  out.chargeComplete = status.chargeComplete;
  out.chargeCompleteKnown = status.chargeCompleteKnown;
  out.chargerStatus = status.chargerStatus;
#if FREEINK_DEVICE_PICCO
  out.displayedKnown = _batteryEstimate.known();
  out.displayedPercent = _batteryEstimate.percentage();
  out.estimateState = static_cast<int16_t>(_batteryEstimate.state().power);
  out.settlingMs = _batteryEstimate.state().settlingMs;
  const uint64_t nowMs = esp_rtc_get_time_us() / 1000;
  out.sampleAgeMs = static_cast<uint32_t>(
      std::min<uint64_t>(nowMs >= _batterySampleRtcMs ? nowMs - _batterySampleRtcMs : 0, UINT32_MAX));
  out.resumed = _batteryResumed;
#else
  out.displayedKnown = _batteryPollStarted;
  out.displayedPercent =
      BoardConfig::ACTIVE.batteryGauge.gaugeAddr != 0 ? _batteryCachedPercent : _batteryCachedPercent / 10;
  out.sampleAgeMs = millis() - _batteryLastPollMs;
#endif
  return true;
}
#endif

HalPowerManager::Lock::Lock() {
  xSemaphoreTake(powerManager.modeMutex, portMAX_DELAY);
  ++powerManager.lockCount;
  xSemaphoreGive(powerManager.modeMutex);
  // Immediately restore normal CPU frequency if currently in low-power mode.
  powerManager.setPowerSaving(false);
}

HalPowerManager::Lock::~Lock() {
  xSemaphoreTake(powerManager.modeMutex, portMAX_DELAY);
  --powerManager.lockCount;
  xSemaphoreGive(powerManager.modeMutex);
}
