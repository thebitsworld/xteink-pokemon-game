#pragma once
// Metalio Plus: the NVS partition is the vendor app's too (its VCOM and settings live there), so this firmware never
// erases it whole. initArduino() does exactly that when nvs_flash_init() reports NO_FREE_PAGES or NEW_VERSION_FOUND
// (cores/esp32/esp32-hal-misc.c), and nvs_flash_erase() would too. The Plus env links esp_partition_erase_range
// through PlusNvsGuard.cpp (-Wl,--wrap), which refuses that one erase; NVS's own page erases (a sector at a time)
// pass. With the erase refused, NVS stays unavailable for that boot and every nvs_open() fails cleanly.
#include <cstddef>
#include <cstdint>

namespace plus_nvs_guard {

// partitionIsNvs: data partition, NVS subtype. True for an erase that would clear the partition whole.
inline bool refuses(const bool partitionIsNvs, const size_t offset, const size_t size, const size_t partitionSize) {
  return partitionIsNvs && offset == 0 && size >= partitionSize;
}

// Wi-Fi (05/11): esp_wifi writes its config (namespace "nvs.net80211") and the PHY writes its calibration ("phy": cal_data,
// cal_version, even nvs_erase_all) into the vendor's NVS. The prebuilt Arduino libs keep CONFIG_ESP_PHY_CALIBRATION_AND_DATA_STORAGE=y
// and cannot be rebuilt here, so the Plus env links nvs_open through PlusNvsGuard.cpp (-Wl,--wrap=nvs_open) and opens these two
// namespaces read-only: the vendor's values stay readable, every write fails with ESP_ERR_NVS_READ_ONLY.
inline bool readOnlyNamespace(const char* name) {
  auto same = [](const char* a, const char* b) {
    while (*a && *a == *b) ++a, ++b;
    return *a == *b;
  };
  return name && (same(name, "phy") || same(name, "nvs.net80211"));
}

}  // namespace plus_nvs_guard
