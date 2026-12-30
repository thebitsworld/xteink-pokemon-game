#pragma once
#include <cstddef>
#define MALLOC_CAP_INTERNAL 0
inline size_t heap_caps_get_free_size(int) { return 1 << 20; }
inline size_t heap_caps_get_largest_free_block(int) { return 1 << 20; }
