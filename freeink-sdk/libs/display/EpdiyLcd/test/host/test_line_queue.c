// Line queue memory: one block per queue. 128 blocks of 304 B cost 32 B each in heap headers and
// alignment on the S31 (measured: 336 B apart), 4 KB a queue, 8 KB for the two.
#include <stdio.h>

#include <esp_heap_caps.h>
static int g_cap, g_tra, g_hong;
static void* g_khoi;
static void* dem_cap(size_t a, size_t s, int c) {
  if (g_hong) return 0;
  ++g_cap;
  return g_khoi = heap_caps_aligned_alloc(a, s, c);
}
static void dem_tra(void* p) {
  if (p) ++g_tra;
  free(p);
}
#define heap_caps_aligned_alloc(a, s, c) dem_cap(a, s, c)
#define heap_caps_free(p) dem_tra(p)
#include "output_common/line_queue.c"

#define CHOT(x)                                   \
  do {                                            \
    if (!(x)) {                                   \
      printf("DO: %s (dong %d)\n", #x, __LINE__); \
      return 1;                                   \
    }                                             \
  } while (0)

int main(void) {
  LineQueue_t q = lq_init(128, 300);  // 300 B a line rounds to 304
  CHOT(q.bufs != NULL);
  CHOT(g_cap == 1);
  for (int i = 0; i < 128; ++i) {
    CHOT(q.bufs[i] == q.bufs[0] + i * 304);
    CHOT(((uintptr_t)q.bufs[i] & 15) == 0);
  }
  // Round trip through every slot, twice around.
  uint8_t ra[300];
  for (int v = 0; v < 256; ++v) {
    uint8_t* w = lq_current(&q);
    CHOT(w != NULL);
    memset(w, v, 300);
    lq_commit(&q);
    CHOT(lq_read(&q, ra) == 0);
    CHOT(ra[0] == (uint8_t)v && ra[299] == (uint8_t)v);
  }
  lq_free(&q);
  CHOT(g_tra == 1);
  CHOT(q.bufs == NULL);
  // A failed block leaves nothing behind.
  g_hong = 1;
  g_tra = 0;
  q = lq_init(128, 300);
  CHOT(q.bufs == NULL);
  CHOT(g_tra == 0);
  puts("line_queue: 1 khoi moi hang, xanh");
  return 0;
}
