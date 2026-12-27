// Caps Wi-Fi's dynamic RX/TX buffers on readers that build with CROSSINK_WIFI_BUFFER_LIMIT (X4 Pro).
//
// Arduino starts Wi-Fi with useStaticBuffers(false): 4 static RX buffers and up to 32 dynamic RX + 32 dynamic TX
// buffers (~1.6 KB each), which the prebuilt S3 framework takes from internal RAM while traffic flows (it has no
// CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP). During a TLS download that pulled the X4 Pro's internal RAM down to
// 24-35 KB. A lower cap trades some throughput on large transfers for a bounded peak.
// docs/development/memory-optimization-plan.md, option K.

//
// The same wraps log the internal RAM around a Wi-Fi round (option E): just before the driver starts and just after
// it is gone, whichever feature used it. Arduino creates the network tasks (lwIP, sys_evt, arduino_events) before the
// first esp_wifi_init, so only the figure since boot (wifiRamNoteBoot(), end of setup()) shows what those keep.

#if defined(CROSSINK_WIFI_BUFFER_LIMIT) && !defined(SIMULATOR)

#include <Logging.h>
#include <esp_heap_caps.h>
#include <esp_wifi.h>

#include <algorithm>

namespace {
struct InternalRam {
  int freeBytes = 0;
  int largestBytes = 0;
  static InternalRam now() {
    constexpr uint32_t CAPS = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    return {static_cast<int>(heap_caps_get_free_size(CAPS)), static_cast<int>(heap_caps_get_largest_free_block(CAPS))};
  }
};
InternalRam atBoot;       // end of setup()
bool bootNoted = false;
InternalRam firstBefore;  // before the first round since boot, network tasks already up
InternalRam roundBefore;
unsigned rounds = 0;
}  // namespace

void wifiRamNoteBoot() {
  if (rounds > 0) return;  // Wi-Fi started during setup(): too late for a figure without the network tasks
  atBoot = InternalRam::now();
  bootNoted = true;
  LOG_INF("WIFI", "RAM at boot: internal free %d largest %d", atBoot.freeBytes, atBoot.largestBytes);
}

extern "C" bool crossinkWifiAllowed();  // Settings > System > Wi-Fi (src/WifiControl.cpp)
extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);
extern "C" esp_err_t __real_esp_wifi_deinit();

extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
  if (config == nullptr) return __real_esp_wifi_init(config);
  if (!crossinkWifiAllowed()) {  // before the driver takes its RAM (lib/hal/HalWifi.cpp)
    LOG_ERR("WIFI", "Wi-Fi is switched off in Settings");
    return ESP_ERR_NOT_ALLOWED;
  }
  roundBefore = InternalRam::now();
  if (rounds++ == 0) firstBefore = roundBefore;
  LOG_INF("WIFI", "RAM before Wi-Fi round %u: internal free %d largest %d", rounds, roundBefore.freeBytes,
          roundBefore.largestBytes);
  wifi_init_config_t capped = *config;
  constexpr int LIMIT = CROSSINK_WIFI_BUFFER_LIMIT;
  capped.dynamic_rx_buf_num = std::min(capped.dynamic_rx_buf_num, LIMIT);
  if (capped.tx_buf_type == 1) capped.dynamic_tx_buf_num = std::min(capped.dynamic_tx_buf_num, LIMIT);
  // The block-ack window must fit the RX buffers that can hold it.
  capped.rx_ba_win = std::min(capped.rx_ba_win, std::min(LIMIT, 2 * capped.static_rx_buf_num));
  return __real_esp_wifi_init(&capped);
}

extern "C" esp_err_t __wrap_esp_wifi_deinit() {
  const esp_err_t result = __real_esp_wifi_deinit();
  if (result != ESP_OK) {
    LOG_ERR("WIFI", "Wi-Fi driver kept its RAM: %d", static_cast<int>(result));
    return result;
  }
  const InternalRam after = InternalRam::now();
  LOG_INF("WIFI", "RAM after Wi-Fi round %u: internal free %d (%+d) largest %d (%+d); since round 1 %+d / %+d", rounds,
          after.freeBytes, after.freeBytes - roundBefore.freeBytes, after.largestBytes,
          after.largestBytes - roundBefore.largestBytes, after.freeBytes - firstBefore.freeBytes,
          after.largestBytes - firstBefore.largestBytes);
  if (bootNoted) {
    LOG_INF("WIFI", "RAM since boot after round %u: internal free %+d largest %+d", rounds,
            after.freeBytes - atBoot.freeBytes, after.largestBytes - atBoot.largestBytes);
  }
  return result;
}

#endif
