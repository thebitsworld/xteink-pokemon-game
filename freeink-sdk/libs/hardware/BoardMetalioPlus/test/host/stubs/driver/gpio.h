#pragma once
#include "../Sim.h"
using gpio_num_t = int;
enum gpio_mode_t { GPIO_MODE_INPUT = 1, GPIO_MODE_OUTPUT = 2 };
// xteink-pokemon: panelBusHoldLow() floats the bus pins (IDF's order of gpio_pull_mode_t).
enum gpio_pull_mode_t { GPIO_PULLUP_ONLY, GPIO_PULLDOWN_ONLY, GPIO_PULLUP_PULLDOWN, GPIO_FLOATING };
inline int gpio_set_level(gpio_num_t p, uint32_t l) { sim::gpio("gpio_set_level", p, static_cast<int>(l)); return 0; }
inline int gpio_hold_dis(gpio_num_t p) { sim::gpio("gpio_hold_dis", p); return 0; }
inline int gpio_hold_en(gpio_num_t p) { sim::gpio("gpio_hold_en", p); return 0; }
inline int gpio_reset_pin(gpio_num_t p) { sim::gpio("gpio_reset_pin", p); return 0; }
inline int gpio_set_direction(gpio_num_t p, gpio_mode_t m) { sim::gpio("gpio_set_direction", p, m); return 0; }
inline int gpio_set_pull_mode(gpio_num_t p, gpio_pull_mode_t m) { sim::gpio("gpio_set_pull_mode", p, m); return 0; }
