#pragma once
#include <cstddef>
#include <cstdint>
constexpr int ESP_OK = 0;
struct esp_partition_t {
  uint32_t address, size;
  const char* label;
};
int esp_partition_read(const esp_partition_t*, size_t, void*, size_t);
int esp_partition_erase_range(const esp_partition_t*, size_t, size_t);
int esp_partition_write(const esp_partition_t*, size_t, const void*, size_t);
