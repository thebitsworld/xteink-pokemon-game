// Caps Wi-Fi's dynamic RX/TX buffers on readers that build with CROSSINK_WIFI_BUFFER_LIMIT (X4 Pro).
//
// Arduino starts Wi-Fi with useStaticBuffers(false): 4 static RX buffers and up to 32 dynamic RX + 32 dynamic TX
// buffers (~1.6 KB each), which the prebuilt S3 framework takes from internal RAM while traffic flows (it has no
// CONFIG_SPIRAM_TRY_ALLOCATE_WIFI_LWIP). During a TLS download that pulled the X4 Pro's internal RAM down to
// 24-35 KB. A lower cap trades some throughput on large transfers for a bounded peak.
// docs/development/memory-optimization-plan.md, option K.

#if defined(CROSSINK_WIFI_BUFFER_LIMIT) && !defined(SIMULATOR)

#include <esp_wifi.h>

#include <algorithm>

extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t* config);

extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* config) {
  if (config == nullptr) return __real_esp_wifi_init(config);
  wifi_init_config_t capped = *config;
  constexpr int LIMIT = CROSSINK_WIFI_BUFFER_LIMIT;
  capped.dynamic_rx_buf_num = std::min(capped.dynamic_rx_buf_num, LIMIT);
  if (capped.tx_buf_type == 1) capped.dynamic_tx_buf_num = std::min(capped.dynamic_tx_buf_num, LIMIT);
  // The block-ack window must fit the RX buffers that can hold it.
  capped.rx_ba_win = std::min(capped.rx_ba_win, std::min(LIMIT, 2 * capped.static_rx_buf_num));
  return __real_esp_wifi_init(&capped);
}

#endif
