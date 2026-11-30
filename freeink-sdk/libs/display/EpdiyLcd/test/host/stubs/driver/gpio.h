#pragma once
typedef int gpio_num_t;
#define GPIO_MODE_OUTPUT 2
#ifdef __cplusplus
extern "C" {
#endif
void gpio_set_level(gpio_num_t pin, int level);
void gpio_set_direction(gpio_num_t pin, int mode);
#ifdef __cplusplus
}
#endif
