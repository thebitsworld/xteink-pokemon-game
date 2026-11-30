#include "PlusNvsGuard.h"

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <esp_partition.h>
#include <nvs.h>
#include <esp_rom_sys.h>

// The env links every call to esp_partition_erase_range through here (-Wl,--wrap=esp_partition_erase_range).
extern "C" esp_err_t __real_esp_partition_erase_range(const esp_partition_t* partition, size_t offset, size_t size);

extern "C" esp_err_t __wrap_esp_partition_erase_range(const esp_partition_t* partition, size_t offset, size_t size) {
  if (partition != nullptr &&
      plus_nvs_guard::refuses(partition->type == ESP_PARTITION_TYPE_DATA &&
                                  partition->subtype == ESP_PARTITION_SUBTYPE_DATA_NVS,
                              offset, size, partition->size)) {
    // Before setup(): the ROM console is the one that prints here.
    esp_rom_printf("[PLUS] NVS erase of the whole partition refused (shared with the vendor app)\n");
    return ESP_ERR_NOT_ALLOWED;
  }
  return __real_esp_partition_erase_range(partition, offset, size);
}

// Wi-Fi and the PHY open their NVS namespaces for writing; they get read-only handles (PlusNvsGuard.h readOnlyNamespace).
extern "C" esp_err_t __real_nvs_open(const char* name, nvs_open_mode_t openMode, nvs_handle_t* outHandle);

extern "C" esp_err_t __wrap_nvs_open(const char* name, nvs_open_mode_t openMode, nvs_handle_t* outHandle) {
  return __real_nvs_open(name, plus_nvs_guard::readOnlyNamespace(name) ? NVS_READONLY : openMode, outHandle);
}

#endif
