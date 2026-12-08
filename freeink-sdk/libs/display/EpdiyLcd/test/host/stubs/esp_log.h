#pragma once
#ifdef VP_LOG_ERRORS
// Recorded by the virtual panel (virtual_panel.h vp_errors).
#ifdef __cplusplus
extern "C"
#endif
int vp_loge(const char* tag, const char* format, ...);
#define ESP_LOGE(tag, ...) vp_loge(tag, __VA_ARGS__)
#else
#define ESP_LOGE(...) ((void)0)
#endif
#define ESP_LOGW(...) ((void)0)
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGD(...) ((void)0)
