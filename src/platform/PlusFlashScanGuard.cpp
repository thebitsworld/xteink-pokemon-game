// xteink-pokemon: no flash write while the Metalio Plus's panel scans (lcd_driver.h, epd_scan_lock). The env links
// esp_flash_write / esp_flash_write_encrypted / esp_flash_erase_region through here (-Wl,--wrap): NVS, OTA, the
// partition API and PHY calibration all end in them. A write waits for the scan in progress (up to a refresh, a
// second or so) and keeps the next scan from starting until it is done.
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <esp_flash.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

extern "C" {
void epd_scan_lock(void);
void epd_scan_unlock(void);

esp_err_t __real_esp_flash_write(esp_flash_t* chip, const void* buffer, uint32_t address, uint32_t length);
esp_err_t __real_esp_flash_write_encrypted(esp_flash_t* chip, uint32_t address, const void* buffer, uint32_t length);
esp_err_t __real_esp_flash_erase_region(esp_flash_t* chip, uint32_t start, uint32_t len);
}

namespace {
// Only a running task can wait: not before the scheduler starts, not from an ISR, not with the scheduler suspended
// (a panic's core dump).
bool canWait() {
  return xTaskGetSchedulerState() == taskSCHEDULER_RUNNING && !xPortInIsrContext();
}

class ScanGuard {
 public:
  ScanGuard() : held_(canWait()) {
    if (held_) epd_scan_lock();
  }
  ~ScanGuard() {
    if (held_) epd_scan_unlock();
  }

 private:
  bool held_;
};
}  // namespace

extern "C" esp_err_t __wrap_esp_flash_write(esp_flash_t* chip, const void* buffer, uint32_t address, uint32_t length) {
  ScanGuard guard;
  return __real_esp_flash_write(chip, buffer, address, length);
}

extern "C" esp_err_t __wrap_esp_flash_write_encrypted(esp_flash_t* chip, uint32_t address, const void* buffer,
                                                      uint32_t length) {
  ScanGuard guard;
  return __real_esp_flash_write_encrypted(chip, address, buffer, length);
}

extern "C" esp_err_t __wrap_esp_flash_erase_region(esp_flash_t* chip, uint32_t start, uint32_t len) {
  ScanGuard guard;
  return __real_esp_flash_erase_region(chip, start, len);
}

#endif
