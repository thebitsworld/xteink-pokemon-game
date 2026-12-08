#pragma once
// The main loop and the firmware's render task both use the I2C helpers (input polling there,
// the battery gauge here). Two transfers in flight at once fail with ESP_ERR_INVALID_STATE, so
// every helper holds this lock for one complete transfer. Recursive: helpers may nest.
//
// The Metalio enables it (see metalio::ensureBooted()), and EEGO A4 enables it before its
// touch controller boots in a background task; on every other board it does nothing until
// it has been tested there.
#if defined(ESP_PLATFORM) && (FREEINK_DEVICE_METALIO_EINK4 || FREEINK_DEVICE_EEGO_A4)
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#elif defined(ESP_PLATFORM) && FREEINK_DEVICE_METALIO_PLUS
#include <mutex>

#include "MetalioPlusBoard.h"
#endif

namespace freeink {

#if defined(ESP_PLATFORM) && (FREEINK_DEVICE_METALIO_EINK4 || FREEINK_DEVICE_EEGO_A4)
inline bool& i2cBusLockEnabled() {
  static bool enabled = false;
  return enabled;
}

// Call before any second task uses I2C.
inline void enableI2cBusLock() { i2cBusLockEnabled() = true; }

inline SemaphoreHandle_t i2cBusMutex() {
  static StaticSemaphore_t storage;
  static const SemaphoreHandle_t mutex = xSemaphoreCreateRecursiveMutexStatic(&storage);
  return mutex;
}

class I2cBusLock {
 public:
  // held_ keeps take and give paired even if the lock is enabled while this guard is alive.
  I2cBusLock() : held_(i2cBusLockEnabled()) {
    if (held_) xSemaphoreTakeRecursive(i2cBusMutex(), portMAX_DELAY);
  }
  ~I2cBusLock() {
    if (held_) xSemaphoreGiveRecursive(i2cBusMutex());
  }
  I2cBusLock(const I2cBusLock&) = delete;
  I2cBusLock& operator=(const I2cBusLock&) = delete;

 private:
  const bool held_;
};
#elif defined(ESP_PLATFORM) && FREEINK_DEVICE_METALIO_PLUS
// xteink-pokemon: the Metalio Plus has one I2C bus for the expander, TPS65185, touch, gauge and RTC; every
// transfer holds metalio_plus::i2cLock() (MetalioPlusBoard.h), always on.
inline void enableI2cBusLock() {}

class I2cBusLock {
 public:
  I2cBusLock() : guard_(metalio_plus::i2cLock()) {}
  I2cBusLock(const I2cBusLock&) = delete;
  I2cBusLock& operator=(const I2cBusLock&) = delete;

 private:
  std::lock_guard<std::recursive_mutex> guard_;
};

// After a read that came back short: IDF 6.1's i2c_master keeps stale read state that faults the next
// transfer, so the Plus rebuilds the bus (metalio_plus::i2cRebuildBus). Call while holding the lock.
inline void i2cReadFailed(uint8_t addr) { metalio_plus::i2cRebuildBus(addr, 0); }
#else
inline void enableI2cBusLock() {}

// User-provided members keep guard variables "used".
class I2cBusLock {
 public:
  I2cBusLock() {}
  ~I2cBusLock() {}
};
#endif

#if !(defined(ESP_PLATFORM) && FREEINK_DEVICE_METALIO_PLUS)
inline void i2cReadFailed(unsigned char addr) { (void)addr; }  // xteink-pokemon: see the Metalio Plus branch
#endif

}  // namespace freeink
