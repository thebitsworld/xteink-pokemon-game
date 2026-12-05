#include "PlusHaptics.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <Arduino.h>
#include <HalGPIO.h>
#include <Logging.h>
#include <MetalioPlusBoard.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "CrossPointSettings.h"

namespace plus_haptics {
namespace {
constexpr uint32_t kPeriodMs = 20;
// Per level 1..3: motor on-time in each 20 ms period and the pulse's length (inkdesk-metalio metalio_vibe.cc).
constexpr uint32_t kOnMs[3] = {14, 18, 20};
constexpr uint32_t kPulseMs[3] = {35, 50, 70};

TaskHandle_t s_task = nullptr;

void motor(const bool on) { freeink::metalio_plus::setOutput(freeink::metalio_plus::PIN_MOTOR, on); }

void hapticTask(void*) {
  for (;;) {
    const uint32_t level = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (level < 1 || level > 3) continue;
    const uint32_t on = kOnMs[level - 1];
    for (uint32_t t = 0; t < kPulseMs[level - 1]; t += kPeriodMs) {
      const uint32_t left = kPulseMs[level - 1] - t;
      motor(true);
      vTaskDelay(pdMS_TO_TICKS(on < left ? on : left));
      if (on < kPeriodMs && left > on) {
        motor(false);
        const uint32_t off = kPeriodMs - on;
        vTaskDelay(pdMS_TO_TICKS(off < left - on ? off : left - on));
      }
    }
    motor(false);
    // A press during the buzz would only extend it into a smear: drop it.
    ulTaskNotifyTake(pdTRUE, 0);
  }
}
}  // namespace

void pulse() {
  const uint8_t level = SETTINGS.plusHaptics;
  if (level == 0 || level > 3) return;
  if (!s_task && xTaskCreate(hapticTask, "haptic", 2048, nullptr, 5, &s_task) != pdPASS) {
    s_task = nullptr;
    LOG_ERR("HAPTIC", "task not started");
    return;
  }
  xTaskNotify(s_task, level, eSetValueWithoutOverwrite);
}

void alarmPulse() {
  if (!s_task && xTaskCreate(hapticTask, "haptic", 2048, nullptr, 5, &s_task) != pdPASS) {
    s_task = nullptr;
    return;
  }
  xTaskNotify(s_task, 3, eSetValueWithoutOverwrite);
}

void tick() {
  float nx = 0, ny = 0;
  if (gpio.wasTouchDown(nx, ny)) pulse();
}

}  // namespace plus_haptics

#else  // not the Plus

namespace plus_haptics {
void pulse() {}
void alarmPulse() {}
void tick() {}
}  // namespace plus_haptics

#endif
