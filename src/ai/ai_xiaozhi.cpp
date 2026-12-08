#include "ai_xiaozhi.h"

#if CROSSINK_AI_VOICE

#include <WiFi.h>

#include <cstdio>
#include <mutex>

#include <esp_app_desc.h>
#include <esp_heap_caps.h>
#include <esp_idf_version.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_timer.h>
#include <esp_wifi.h>

#include "ai_config.h"

#define TAG "Xiaozhi"

namespace xiaozhi {

namespace {

std::string OtaUrl() {
    const std::string s = AiConfig::Get().XiaozhiServer();
    if (s.empty()) return kXiaozhiOtaUrl;
    return s.back() == '/' ? s : s + "/";
}

XzDevice Device() {
    XzDevice d;
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char buf[24];
    snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    d.mac = buf;
    d.uuid = AiConfig::Get().XiaozhiUuid();
    const esp_app_desc_t* app = esp_app_get_description();
    d.version = app->version;
    d.idf_version = app->idf_ver;
    d.compile_time = std::string(app->date) + "T" + app->time + "Z";
    std::string sha;
    for (int i = 0; i < 32; ++i) {
        snprintf(buf, sizeof(buf), "%02x", app->app_elf_sha256[i]);
        sha += buf;
    }
    d.elf_sha256 = sha;
    // The size the image was built for (sdkconfig): asking the chip would turn
    // the cache off, which a task with its stack in PSRAM must not do.
    d.flash_size = 16u * 1024 * 1024; // CONFIG_ESPTOOLPY_FLASHSIZE_16MB
    d.free_heap = static_cast<uint32_t>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    wifi_ap_record_t ap = {};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        d.ssid = reinterpret_cast<const char*>(ap.ssid);
        d.rssi = ap.rssi;
        d.channel = ap.primary;
    }
    d.ip = WiFi.localIP().toString().c_str();
    return d;
}

} // namespace

namespace {
// The last ready answer of the OTA call (where to talk, the token): reused for
// a while, a second saved on each session. Dropped when a session cannot open.
std::mutex g_cache_mu;
XzConfig g_cache;
std::string g_cache_url;
int64_t g_cache_at = 0;
constexpr int64_t kCacheUs = 30LL * 60 * 1000 * 1000;
} // namespace

void ForgetConfig() {
    std::lock_guard<std::mutex> lock(g_cache_mu);
    g_cache_at = 0;
}

Status CheckConfig() {
    Status st;
    {
        std::lock_guard<std::mutex> lock(g_cache_mu);
        if (g_cache_at > 0 && esp_timer_get_time() - g_cache_at < kCacheUs && g_cache_url == OtaUrl()) {
            st.check = Check::kReady;
            st.config = g_cache;
            ESP_LOGI(TAG, "ready (kept from %d s ago): %s", static_cast<int>((esp_timer_get_time() - g_cache_at) / 1000000),
                     AiLogUrl(g_cache.ws_url).c_str());
            return st;
        }
    }
    const AiRequest req = XzBuildOta(OtaUrl(), Device());
    const AiHttpResult r = AiHttp(req, nullptr, nullptr, 15000, 64 * 1024);
    if (r.status <= 0) {
        st.error = r.error.empty() ? AiText("Could not reach the xiaozhi server", "Không nối được máy chủ xiaozhi") : r.error;
        return st;
    }
    if (r.status < 200 || r.status >= 300) {
        st.error = AiText("The xiaozhi server answered with error ", "Máy chủ xiaozhi trả lời lỗi ") + std::to_string(r.status);
        return st;
    }
    XzConfig c;
    if (!XzParseOta(r.body, &c)) {
        st.error = AiText("The xiaozhi server answered something unexpected", "Máy chủ xiaozhi trả lời lạ");
        return st;
    }
    if (!c.code.empty()) {
        st.check = Check::kNeedsCode;
        st.code = c.code;
        st.message = c.message;
        AiConfig::Get().SetXiaozhiActivated(false);
        ESP_LOGI(TAG, "activation needed (code shown on screen)");
        return st;
    }
    if (c.ws_url.empty()) {
        st.error = AiText("The xiaozhi server gave no conversation address", "Máy chủ xiaozhi chưa cho địa chỉ trò chuyện");
        return st;
    }
    AiConfig::Get().SetXiaozhiActivated(true);
    st.check = Check::kReady;
    st.config = c;
    ESP_LOGI(TAG, "ready: %s", AiLogUrl(c.ws_url).c_str());
    {
        std::lock_guard<std::mutex> lock(g_cache_mu);
        g_cache = c;
        g_cache_url = OtaUrl();
        g_cache_at = esp_timer_get_time();
    }
    return st;
}

bool PollActivation(std::string* error) {
    const AiRequest req = XzBuildActivate(OtaUrl(), Device());
    const AiHttpResult r = AiHttp(req, nullptr, nullptr, 10000, 8 * 1024);
    if (r.status == 200) {
        ESP_LOGI(TAG, "activated");
        return true;
    }
    if (r.status == 202) return false; // not yet typed in
    *error = r.status <= 0 ? r.error : AiText("Activation failed ", "Kích hoạt lỗi ") + std::to_string(r.status);
    return false;
}

bool Open(const XzConfig& config, Link* link, std::string* error) {
    std::string token = config.ws_token;
    if (!token.empty() && token.find(' ') == std::string::npos) token = "Bearer " + token;
    const XzDevice d = Device();
    AiHeaders headers = {{"Protocol-Version", "1"}, {"Device-Id", d.mac}, {"Client-Id", d.uuid}};
    if (!token.empty()) headers.push_back({"Authorization", token});
    if (!link->ws.Connect(config.ws_url, headers, 15000, error)) {
        ForgetConfig(); // the next try asks the OTA server again
        return false;
    }
    if (!link->ws.SendText(XzHello())) {
        *error = AiText("Could not send the hello", "Không gửi được lời chào");
        return false;
    }
    const int64_t until = esp_timer_get_time() + 10 * 1000 * 1000;
    AiWebSocket::Msg m;
    while (esp_timer_get_time() < until) {
        if (!link->ws.Pop(&m, 500)) {
            if (link->ws.Closed()) break;
            continue;
        }
        if (m.binary) continue;
        XzMessage x;
        if (!XzParse(m.data, &x) || x.type != "hello") continue;
        link->session_id = x.session_id;
        if (x.sample_rate > 0) link->server_rate = x.sample_rate;
        if (x.frame_duration > 0) link->server_frame_ms = x.frame_duration;
        ESP_LOGI(TAG, "hello: session %s, %d Hz, %d ms", x.session_id.c_str(), link->server_rate, link->server_frame_ms);
        return true;
    }
    *error = AiText("The xiaozhi server did not answer the hello", "Máy chủ xiaozhi không chào lại") +
             (link->ws.CloseReason().empty() ? std::string() : " (" + link->ws.CloseReason() + ")");
    link->ws.Close();
    return false;
}

} // namespace xiaozhi

#endif  // CROSSINK_AI_VOICE
