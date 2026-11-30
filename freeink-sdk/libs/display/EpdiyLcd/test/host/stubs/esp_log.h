#pragma once
#ifdef MA_LOG_ERRORS
// Recorded by the virtual panel (man_ao.h ma_errors).
#ifdef __cplusplus
extern "C"
#endif
int ma_loge(const char* tag, const char* format, ...);
#define ESP_LOGE(tag, ...) ma_loge(tag, __VA_ARGS__)
#else
#define ESP_LOGE(...) ((void)0)
#endif
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
