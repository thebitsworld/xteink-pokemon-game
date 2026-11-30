#pragma once
#include <stdlib.h>
#include <string.h>
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_INTERNAL 2
#define MALLOC_CAP_8BIT 4
static inline void* heap_caps_malloc(size_t size, int caps) { (void)caps; return malloc(size); }
static inline void* heap_caps_aligned_calloc(size_t a, size_t n, size_t size, int caps) {
  (void)caps; void* p = 0; if (posix_memalign(&p, a, n * size)) return 0; memset(p, 0, n * size); return p;
}
static inline void heap_caps_free(void* p) { free(p); }
static inline void* heap_caps_aligned_alloc(size_t a, size_t size, int caps) {
  (void)caps; void* p = 0; if (posix_memalign(&p, a < sizeof(void*) ? sizeof(void*) : a, size)) return 0; return p;
}
