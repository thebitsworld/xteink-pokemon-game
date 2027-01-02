#pragma once
#include "FreeRTOS.h"
// No scheduler: the worker task is never created (beginBufferedTouch fails), the test takes the samples itself.
inline void vTaskDelay(int) {}
inline int xTaskCreate(void (*)(void*), const char*, int, void*, int, void**) { return 0; }
inline void vTaskDelete(void*) {}
