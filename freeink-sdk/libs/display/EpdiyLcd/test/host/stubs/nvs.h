#pragma once
// Host stand-in for NVS: one store in memory that outlives epdiyLcdEnd/Begin like flash
// outlives a sleep. Tests reach it through nvs_stub().
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "esp_err.h"

#define ESP_ERR_NVS_NOT_FOUND 0x1102
// C++ inline: one store shared by every translation unit (static inline would give each its own).
#ifdef __cplusplus
#define NVS_STUB_FN inline
#else
#define NVS_STUB_FN static inline
#endif
typedef uint32_t nvs_handle_t;
typedef enum { NVS_READONLY, NVS_READWRITE } nvs_open_mode_t;

typedef struct {
    char key[16];
    uint8_t data[64];
    size_t len;
    int present;
    int commits;      // nvs_commit calls
    int fail_writes;  // the next fail_writes set_blob calls fail
} nvs_stub_t;

NVS_STUB_FN nvs_stub_t* nvs_stub(void) {
    static nvs_stub_t s;
    return &s;
}
NVS_STUB_FN esp_err_t nvs_open(const char* ns, nvs_open_mode_t mode, nvs_handle_t* h) {
    (void)ns, (void)mode;
    *h = 1;
    return ESP_OK;
}
NVS_STUB_FN esp_err_t nvs_get_blob(nvs_handle_t h, const char* key, void* out, size_t* len) {
    (void)h;
    nvs_stub_t* s = nvs_stub();
    if (!s->present || strcmp(s->key, key) != 0) return ESP_ERR_NVS_NOT_FOUND;
    if (out != NULL) memcpy(out, s->data, *len < s->len ? *len : s->len);
    *len = s->len;
    return ESP_OK;
}
NVS_STUB_FN esp_err_t nvs_set_blob(nvs_handle_t h, const char* key, const void* v, size_t len) {
    (void)h;
    nvs_stub_t* s = nvs_stub();
    if (s->fail_writes > 0) {
        s->fail_writes--;
        return ESP_FAIL;
    }
    if (len > sizeof(s->data)) return ESP_FAIL;
    strncpy(s->key, key, sizeof(s->key) - 1);
    memcpy(s->data, v, len);
    s->len = len;
    s->present = 1;
    return ESP_OK;
}
NVS_STUB_FN esp_err_t nvs_commit(nvs_handle_t h) {
    (void)h;
    nvs_stub()->commits++;
    return ESP_OK;
}
NVS_STUB_FN void nvs_close(nvs_handle_t h) { (void)h; }
