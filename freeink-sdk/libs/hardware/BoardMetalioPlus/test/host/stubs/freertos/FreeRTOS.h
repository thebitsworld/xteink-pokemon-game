#pragma once
#include "../Sim.h"
using TaskHandle_t = void*;
using TickType_t = uint32_t;
constexpr int pdPASS = 1;
#define pdMS_TO_TICKS(x) (x)  // 1000 Hz tick, as the S31 build
