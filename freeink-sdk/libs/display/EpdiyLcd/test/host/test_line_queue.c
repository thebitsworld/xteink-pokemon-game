// Line queue memory: one block per queue. 128 blocks of 304 B cost 32 B each in heap headers and
// alignment on the S31 (measured: 336 B apart), 4 KB a queue, 8 KB for the two.
#include <stdio.h>

#include <esp_heap_caps.h>
static int g_allocs, g_frees, g_failAlloc;
static void* g_block;
static void* countAlloc(size_t a, size_t s, int c) {
  if (g_failAlloc) return 0;
  ++g_allocs;
  return g_block = heap_caps_aligned_alloc(a, s, c);
}
static void countFree(void* p) {
  if (p) ++g_frees;
  free(p);
}
#define heap_caps_aligned_alloc(a, s, c) countAlloc(a, s, c)
#define heap_caps_free(p) countFree(p)
#include "output_common/line_queue.c"

#define REQUIRE(x)                                  \
  do {                                              \
    if (!(x)) {                                     \
      printf("FAIL: %s (line %d)\n", #x, __LINE__); \
      return 1;                                     \
    }                                               \
  } while (0)

int main(void) {
  LineQueue_t q = lq_init(128, 300);  // 300 B a line rounds to 304
  REQUIRE(q.bufs != NULL);
  REQUIRE(g_allocs == 1);
  for (int i = 0; i < 128; ++i) {
    REQUIRE(q.bufs[i] == q.bufs[0] + i * 304);
    REQUIRE(((uintptr_t)q.bufs[i] & 15) == 0);
  }
  // Round trip through every slot, twice around.
  uint8_t ra[300];
  for (int v = 0; v < 256; ++v) {
    uint8_t* w = lq_current(&q);
    REQUIRE(w != NULL);
    memset(w, v, 300);
    lq_commit(&q);
    REQUIRE(lq_read(&q, ra) == 0);
    REQUIRE(ra[0] == (uint8_t)v && ra[299] == (uint8_t)v);
  }
  lq_free(&q);
  REQUIRE(g_frees == 1);
  REQUIRE(q.bufs == NULL);
  // A failed block leaves nothing behind.
  g_failAlloc = 1;
  g_frees = 0;
  q = lq_init(128, 300);
  REQUIRE(q.bufs == NULL);
  REQUIRE(g_frees == 0);
  puts("line_queue: 1 block per queue, ok");
  return 0;
}
