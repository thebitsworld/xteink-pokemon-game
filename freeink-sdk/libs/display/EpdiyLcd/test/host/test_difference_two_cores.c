// The difference image on both cores (render.c): the calling task's upper rows and the helper's lower rows give,
// byte for byte, the image, the column marks and the dirty lines a one-pass per-pixel reference gives, on 20 random
// frames and the ladder, over the whole glass and over an odd crop, and the helper took its half.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "epdiy.h"

// render.c's, with the glass's width and height passed in (E0470: 1216 x 684), so no display is set up.
EpdRect epd_difference_image_base(const uint8_t* to, const uint8_t* from, EpdRect crop_to, int fb_width, int fb_height,
                                  uint8_t* interlaced, bool* dirty_lines, uint8_t* col_dirtyness);

enum { W = 1216, H = 684, SENTINEL = 0xA5 };

static int failures;
#define CHECK(expr)                                                         \
    do {                                                                    \
        if (!(expr)) {                                                      \
            printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #expr);         \
            ++failures;                                                     \
        }                                                                   \
    } while (0)

static uint8_t* aligned(size_t n) {
    void* p = NULL;
    if (posix_memalign(&p, 16, n)) abort();
    return p;
}

static int px(const uint8_t* fb, int x, int y) {
    const uint8_t b = fb[y * (W / 2) + x / 2];
    return x % 2 ? b >> 4 : b & 0x0F;
}

static void check_frame(const uint8_t* to, const uint8_t* from, EpdRect crop, const char* name) {
    static uint8_t *interlaced, *cols, *want_cols;
    static bool dirty[H];
    if (!interlaced) interlaced = aligned((size_t)W * H), cols = aligned(W / 2), want_cols = aligned(W / 2);
    memset(interlaced, SENTINEL, (size_t)W * H);
    memset(cols, SENTINEL, W / 2);
    memset(dirty, 1, sizeof(dirty));
    epd_difference_image_base(to, from, crop, W, H, interlaced, dirty, cols);

    int x_start, x_stop;
    epd_difference_column_range(crop, &x_start, &x_stop);
    const int y_end = crop.y + crop.height > H ? H : crop.y + crop.height;
    memset(want_cols, 0, W / 2);
    int bad_px = 0, bad_lines = 0;
    for (int y = 0; y < H; y++) {
        const bool in_rows = y >= crop.y && y < y_end;
        bool want_dirty = false;
        for (int x = 0; x < W; x++) {
            const bool in = in_rows && x >= x_start && x < x_stop;
            const int t = px(to, x, y), f = px(from, x, y);
            const int want = in ? (t << 4) | f : SENTINEL;
            if (in) {
                want_cols[x / 2] |= (uint8_t)((t ^ f) << (4 * (x % 2)));
                want_dirty |= t != f;
            }
            bad_px += interlaced[(size_t)y * W + x] != want;
        }
        bad_lines += dirty[y] != want_dirty;
    }
    if (bad_px || bad_lines || memcmp(cols, want_cols, W / 2) != 0) {
        printf("FAIL %s: %d pixels, %d lines, columns %s\n", name, bad_px, bad_lines,
               memcmp(cols, want_cols, W / 2) ? "differ" : "match");
        ++failures;
    }
    // The helper took the lower half of the rows.
    const int rows = y_end - crop.y;
    if (epd_difference_helper_rows() != rows - rows / 2) {
        printf("FAIL %s: helper rows %d, want %d\n", name, epd_difference_helper_rows(), rows - rows / 2);
        ++failures;
    }
}

int main(void) {
    // Only the glass's size, for epd_width() / epd_height(): no board, so the renderer never starts.
    static const EpdDisplay_t glass = {.width = W, .height = H};
    epd_init(NULL, &glass, EPD_OPTIONS_DEFAULT);
    uint8_t* to = aligned(W / 2 * H);
    uint8_t* from = aligned(W / 2 * H);
    const EpdRect whole = {0, 0, W, H};
    const EpdRect odd = {37, 101, 500, 301};  // columns 32..544, rows 101..401: 301 rows, an odd count
    srand(20261101);
    for (int n = 0; n < 20; n++) {
        for (int i = 0; i < W / 2 * H; i++) to[i] = (uint8_t)rand(), from[i] = (uint8_t)rand();
        // Some frames mostly white over white, as most of a page is.
        if (n % 2) {
            for (int i = 0; i < W / 2 * H; i++) {
                if (rand() % 8) to[i] = from[i] = 0xFF;
            }
        }
        char name[32];
        snprintf(name, sizeof(name), "random %d", n);
        check_frame(to, from, n < 10 ? whole : odd, name);
    }
    // The ladder over white: 16 bands of levels 0..15 down the glass, the lower half reversed.
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x += 2) {
            int k = x * 16 / W;
            if (y >= H / 2) k = 15 - k;
            to[y * (W / 2) + x / 2] = (uint8_t)(k | (k << 4));
        }
    }
    memset(from, 0xFF, W / 2 * H);
    check_frame(to, from, whole, "ladder");
    check_frame(to, from, odd, "ladder, odd crop");
    // No change at all: every line clean.
    check_frame(from, from, whole, "white over white");

    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    puts("difference image on two cores: 20 random frames, the ladder and white match the one-pass reference");
    return 0;
}
