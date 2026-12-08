#pragma once
#include "FreeRTOS.h"
inline void vTaskDelay(TickType_t ticks) {
  if (ticks >= 1000 && sim::longWaitsLeft >= 0) {
    if (sim::longWaitsLeft == 0) throw sim::StopLoop{};
    --sim::longWaitsLeft;
    if (sim::onLongWait) sim::onLongWait(sim::longWaitCount);
    ++sim::longWaitCount;
  }
  // Blocks until the ticks-th 1 ms tick interrupt: vTaskDelay(n) returns after more than n - 1 ms, n at most.
  sim::advanceUs(ticks ? (sim::nowUs / 1000 + ticks) * 1000 - sim::nowUs : 0);
}
inline int xTaskCreate(void (*)(void*), const char*, int, void*, int, TaskHandle_t* h) {
  static int dummy;
  if (h) *h = &dummy;
  return pdPASS;
}
