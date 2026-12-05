// xteink-pokemon: when the Metalio Plus (ESP32-S31) may lower its CPU clock, and what a lower clock needs first.
//
// Why the earlier idle down-clock froze the unit (thebitsworld/reader 09/11: 240 -> 80 MHz, a freeze 2-4 s later and a
// white screen after raising the clock again): Arduino's setCpuFrequencyMhz() switches the CPU clock alone. On the S31
// the AXI bus runs off the CPU clock, and below 3/4 of the PSRAM clock (/4) it cannot keep up with the MSPI running in
// its high-speed mode (PSRAM at 250 MHz here): MSPI writes overflow and PSRAM - the frame buffers, the epdiy line queues
// - is corrupted. ESP-IDF's esp_pm, which the vendor firmware uses (CloudZao/Metalio-E-INK4-Plus v2.0.86,
// main/sysmgmt/power/policy/power_policy_cpu.cc via power_hw_cpu_freq_set -> esp_pm_configure), puts the MSPI into its
// low-speed mode before such a switch and back after (esp_clk_utils_mspi_speed_mode_sync_before/after_cpu_freq_switching,
// clk_utils.c BELOW_FREQ_THRESHOLD). The prebuilt Arduino S31 libraries leave CONFIG_PM_ENABLE out, so esp_pm cannot be
// used; HalPowerManager makes the same two calls around setCpuFrequencyMhz() instead.
//
// Pure logic for the host test (test/plus_cpu_policy).
#pragma once

namespace plus_cpu {

// The CPU clock below which the S31's MSPI must leave its high-speed mode (IDF clk_utils.c, ESP32-S31 branch).
constexpr bool needsLowSpeedMspi(int cpuMhz, int psramMhz) { return cpuMhz * 4 < psramMhz * 3; }

// The vendor's three states, as this firmware has them: critical work (a render holding HalPowerManager::Lock, Wi-Fi,
// audio) and recent input keep the normal clock; idle (the main loop's second without input) lowers it - only when the
// owner turned CPU power saving on (Settings > System > Device, default off).
enum class State { Critical, Active, Idle };

struct Inputs {
  bool savingOn = false;       // the setting
  bool locked = false;         // a HalPowerManager::Lock is held (rendering, sleep preparation, Desk's draw)
  bool wifiOn = false;         // Wi-Fi in any mode
  bool audioOpen = false;      // the speaker or headphones path (read aloud, audiobook, assistant)
  bool idleRequested = false;  // setPowerSaving(true): a second without input
};

constexpr State evaluate(const Inputs& in) {
  if (in.locked || in.wifiOn || in.audioOpen) return State::Critical;
  if (!in.savingOn || !in.idleRequested) return State::Active;
  return State::Idle;
}

constexpr int targetMhz(State s, int normalMhz, int idleMhz) { return s == State::Idle ? idleMhz : normalMhz; }

}  // namespace plus_cpu
