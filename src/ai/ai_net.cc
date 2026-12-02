#include "ai_net.h"

#if CROSSINK_AI

#include <algorithm>
#include <chrono>
#include <cstring>
#include <memory>

// Arduino's IPAddress.h before lwip's headers (lwip defines INADDR_NONE as a macro).
#include <WiFi.h>

#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_http_client.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_rom_sys.h>

#include "WifiControl.h"
#include "network/WifiPowerSaveGuard.h"
#include "WifiCredentialStore.h"

#define TAG "AiNet"

namespace {

constexpr int kConnectMs = 15000;
constexpr int kReadSliceMs = 300; // a read waits this long, then the cancel flag is checked
// The first bytes of an answer: a model that thinks first (effort Vừa / Cao)
// may say nothing for a while (seen: over 15 s on gemini-3.8-flash). Waited
// for in slices, so a cancel is seen.
constexpr int kHeaderSliceMs = 2000;
constexpr int kHeaderWaitMs = 90000;
constexpr size_t kMaxErrorBody = 8 * 1024;

struct ClientDeleter {
    void operator()(esp_http_client* c) const { esp_http_client_cleanup(c); }
};

esp_http_client_method_t Method(const std::string& m) {
    if (m == "GET") return HTTP_METHOD_GET;
    if (m == "PUT") return HTTP_METHOD_PUT;
    if (m == "DELETE") return HTTP_METHOD_DELETE;
    return HTTP_METHOD_POST;
}

} // namespace

std::string AiLogUrl(const std::string& url) {
    size_t start = url.find("://");
    start = start == std::string::npos ? 0 : start + 3;
    std::string rest = url.substr(start);
    rest = rest.substr(0, rest.find_first_of("?#"));
    const size_t at = rest.find('@');
    if (at != std::string::npos && at < rest.find('/')) rest.erase(0, at + 1);
    return rest;
}

AiHttpResult AiHttp(const AiRequest& r, const std::function<bool(const char*, size_t)>& on_data,
                    const std::atomic<bool>* cancel, int idle_ms, size_t max_body) {
    AiHttpResult res;
    const int64_t t0 = esp_timer_get_time();
    WifiPowerSaveGuard noPowerSave;  // streamed answers and speech arrive in bursts: no modem sleep while they do
    ESP_LOGI(TAG, "%s %s (%u bytes, internal heap %u)", r.method.c_str(), AiLogUrl(r.url).c_str(),
             static_cast<unsigned>(r.body.size()), static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
    esp_http_client_config_t cfg = {};
    cfg.url = r.url.c_str();
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.timeout_ms = kConnectMs;
    cfg.buffer_size = 4096;
    cfg.buffer_size_tx = 2048;
    cfg.user_agent = "xteink-pokemon";
    cfg.disable_auto_redirect = true;
    cfg.keep_alive_enable = false;
    cfg.addr_type = HTTP_ADDR_TYPE_INET;
    std::unique_ptr<esp_http_client, ClientDeleter> c(esp_http_client_init(&cfg));
    if (!c) {
        res.error = AiText("Not enough memory to connect", "Không đủ bộ nhớ để mở kết nối");
        return res;
    }
    esp_http_client_set_method(c.get(), Method(r.method));
    for (const auto& [name, value] : r.headers) esp_http_client_set_header(c.get(), name.c_str(), value.c_str());
    if (!r.body.empty()) esp_http_client_set_header(c.get(), "Content-Type", r.content_type.c_str());
    if (esp_http_client_open(c.get(), static_cast<int>(r.body.size())) != ESP_OK) {
        res.error = AiText("Could not connect (network or TLS certificate)", "Không kết nối được (mạng hoặc chứng chỉ TLS)");
        ESP_LOGW(TAG, "%s: open failed", AiLogUrl(r.url).c_str());
        return res;
    }
    for (size_t sent = 0; sent < r.body.size();) {
        if (cancel && cancel->load()) {
            esp_http_client_close(c.get());
            res.status = -1;
            return res;
        }
        const int n = esp_http_client_write(c.get(), r.body.data() + sent,
                                            static_cast<int>(std::min<size_t>(r.body.size() - sent, 8192)));
        if (n <= 0) {
            res.error = AiText("The network dropped while sending", "Mất mạng khi gửi câu hỏi");
            esp_http_client_close(c.get());
            return res;
        }
        sent += static_cast<size_t>(n);
    }
    esp_http_client_set_timeout_ms(c.get(), kHeaderSliceMs);
    int64_t got = -ESP_ERR_HTTP_EAGAIN;
    for (int waited = 0; got == -ESP_ERR_HTTP_EAGAIN && waited < kHeaderWaitMs; waited += kHeaderSliceMs) {
        if (cancel && cancel->load()) {
            esp_http_client_close(c.get());
            res.status = -1;
            return res;
        }
        got = esp_http_client_fetch_headers(c.get());
    }
    if (got < 0) {
        res.error = got == -ESP_ERR_HTTP_EAGAIN ? AiText("No answer from the server after 90 s", "Máy chủ không trả lời sau 90 giây") : AiText("The server did not answer", "Máy chủ không trả lời");
        esp_http_client_close(c.get());
        return res;
    }
    res.status = esp_http_client_get_status_code(c.get());
    const bool ok = res.status >= 200 && res.status < 300;
    esp_http_client_set_timeout_ms(c.get(), kReadSliceMs);
    std::unique_ptr<char, decltype(&free)> buf(static_cast<char*>(heap_caps_malloc(2048, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), &free);
    if (!buf) {
        res.status = 0;
        res.error = AiText("Not enough memory", "Không đủ bộ nhớ");
        esp_http_client_close(c.get());
        return res;
    }
    int64_t last = esp_timer_get_time();
    size_t total = 0;
    while (true) {
        if (cancel && cancel->load()) {
            res.status = -1;
            break;
        }
        const int n = esp_http_client_read(c.get(), buf.get(), 2048);
        if (n == -ESP_ERR_HTTP_EAGAIN) {
            if ((esp_timer_get_time() - last) / 1000 > idle_ms) {
                res.status = 0;
                res.error = AiText("No data for too long (network lost?)", "Quá lâu không có trả lời (mất mạng?)");
                break;
            }
            continue;
        }
        if (n < 0) {
            res.status = 0;
            res.error = AiText("The network dropped midway", "Mất mạng giữa chừng");
            break;
        }
        if (n == 0) {
            if (!esp_http_client_is_complete_data_received(c.get()) && esp_http_client_get_content_length(c.get()) > 0) {
                res.status = 0;
                res.error = AiText("The answer was cut off (network lost?)", "Câu trả lời bị cắt (mất mạng?)");
            }
            break;
        }
        last = esp_timer_get_time();
        total += static_cast<size_t>(n);
        if (ok && on_data) {
            if (!on_data(buf.get(), static_cast<size_t>(n))) break;
        } else {
            const size_t cap = ok ? max_body : kMaxErrorBody;
            if (res.body.size() < cap) res.body.append(buf.get(), std::min(static_cast<size_t>(n), cap - res.body.size()));
        }
    }
    esp_http_client_close(c.get());
    ESP_LOGI(TAG, "-> %d, %u bytes in %d ms", res.status, static_cast<unsigned>(total),
             static_cast<int>((esp_timer_get_time() - t0) / 1000));
    return res;
}

#if CROSSINK_AI_VOICE

#include <esp_websocket_client.h>

namespace {
constexpr size_t kMaxWsQueue = 4 * 1024 * 1024; // queued messages, bytes (PSRAM)
constexpr size_t kMaxWsMessage = 1024 * 1024;
} // namespace

// ---- WebSocket ------------------------------------------------------------------------

AiWebSocket::~AiWebSocket() { Close(); }

void AiWebSocket::OnEvent(void* arg, const char* base, int32_t id, void* data) {
    auto* self = static_cast<AiWebSocket*>(arg);
    auto* e = static_cast<esp_websocket_event_data_t*>(data);
    switch (id) {
    case WEBSOCKET_EVENT_CONNECTED:
        self->connected_ = true;
        self->cv_.notify_all();
        break;
    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_ERROR: {
        std::lock_guard<std::mutex> lock(self->mu_);
        if (self->reason_.empty()) {
            self->reason_ = id == WEBSOCKET_EVENT_ERROR ? AiText("connection error", "lỗi kết nối") : AiText("the server closed the connection", "máy chủ đóng kết nối");
        }
        self->connected_ = false;
        self->closed_ = true;
        self->cv_.notify_all();
        break;
    }
    case WEBSOCKET_EVENT_DATA: {
        if (e == nullptr) break;
        const uint8_t op = e->op_code;
        std::lock_guard<std::mutex> lock(self->mu_);
        if (op == 0x08) { // close frame: its code and reason
            if (e->data_len >= 2) {
                const int code = (static_cast<uint8_t>(e->data_ptr[0]) << 8) | static_cast<uint8_t>(e->data_ptr[1]);
                self->reason_ = AiText("closed ", "đóng ") + std::to_string(code);
                if (e->data_len > 2) self->reason_ += ": " + std::string(e->data_ptr + 2, std::min(e->data_len - 2, 160));
            }
            break;
        }
        if (op != 0x00 && op != 0x01 && op != 0x02) break; // ping / pong
        if (op != 0x00 && e->payload_offset == 0) {
            self->partial_ = Msg();
            self->partial_.binary = op == 0x02;
        }
        if (e->data_len > 0 && self->partial_.data.size() + e->data_len <= kMaxWsMessage) {
            self->partial_.data.append(e->data_ptr, e->data_len);
        }
        const bool frame_done = e->payload_offset + e->data_len >= e->payload_len;
#if CROSSINK_SERIAL_INPUT
        { // test builds: when each piece of a received message comes in
            static int64_t last_us = 0;
            const int64_t now = esp_timer_get_time();
            esp_rom_printf("[VDIAG %lu] ws rx %d B at %d of %d (+%d ms)\n", (unsigned long)(now / 1000), e->data_len,
                           e->payload_offset, e->payload_len, last_us ? (int)((now - last_us) / 1000) : -1);
            last_us = now;
        }
#endif
        if (frame_done && e->fin) {
            if (self->queued_bytes_ + self->partial_.data.size() <= kMaxWsQueue) {
                self->queued_bytes_ += self->partial_.data.size();
                self->queue_.push_back(std::move(self->partial_));
            } else {
                ESP_LOGW(TAG, "receive queue full: message dropped");
            }
            self->partial_ = Msg();
            self->cv_.notify_all();
        }
        break;
    }
    default:
        break;
    }
    (void)base;
}

bool AiWebSocket::Connect(const std::string& url, const AiHeaders& headers, int timeout_ms, std::string* error) {
    Close();
    connected_ = false;
    closed_ = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        queue_.clear();
        queued_bytes_ = 0;
        reason_.clear();
    }
    headers_.clear();
    for (const auto& [k, v] : headers) headers_ += k + ": " + v + "\r\n";
    ESP_LOGI(TAG, "websocket %s (internal heap %u)", AiLogUrl(url).c_str(),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
    esp_log_level_set("websocket_client", ESP_LOG_WARN); // its debug lines carry the handshake
    esp_websocket_client_config_t cfg = {};
    cfg.uri = url.c_str();
    cfg.headers = headers_.empty() ? nullptr : headers_.c_str();
    cfg.crt_bundle_attach = esp_crt_bundle_attach;
    cfg.disable_auto_reconnect = true;
    cfg.buffer_size = 4096;
    cfg.task_stack = 6144;
    cfg.task_prio = 5;
    cfg.network_timeout_ms = 10000;
    cfg.reconnect_timeout_ms = 10000;
    cfg.ping_interval_sec = 10;
    cfg.pingpong_timeout_sec = 25;
    // A long spoken answer queues seconds of audio ahead of the pong (the server talks faster than a slow link
    // carries), so a missing pong closed a working session (Gemini Live, 2026-12-02). A dead link still ends in a
    // send or read timeout.
    cfg.disable_pingpong_discon = true;
    auto client = esp_websocket_client_init(&cfg);
    if (client == nullptr) {
        *error = AiText("Not enough memory for the WebSocket", "Không đủ bộ nhớ cho WebSocket");
        return false;
    }
    client_ = client;
    esp_websocket_register_events(client, WEBSOCKET_EVENT_ANY, &AiWebSocket::OnEvent, this);
    if (esp_websocket_client_start(client) != ESP_OK) {
        *error = AiText("The WebSocket did not open", "Không mở được WebSocket");
        Close();
        return false;
    }
    std::unique_lock<std::mutex> lock(mu_);
    cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this] { return connected_.load() || closed_.load(); });
    if (!connected_) {
        *error = AiText("Could not connect to the server", "Không kết nối được tới máy chủ") + (reason_.empty() ? std::string() : " (" + reason_ + ")");
        lock.unlock();
        Close();
        return false;
    }
    return true;
}

// A panel refresh holds both cores at the top priority for ~0.7 s on the Plus (epdiy's feeders), above the Wi-Fi task:
// frames are lost and TCP's retransmission backs off for seconds. A 5 s send limit closed the session after a refresh
// (Gemini Live, 2026-12-02); this one rides that out.
constexpr int kWsSendTimeoutMs = 20000;

bool AiWebSocket::SendText(const std::string& text) {
    if (client_ == nullptr || !connected_) return false;
    return esp_websocket_client_send_text(static_cast<esp_websocket_client_handle_t>(client_), text.data(),
                                          static_cast<int>(text.size()), pdMS_TO_TICKS(kWsSendTimeoutMs)) >= 0;
}

bool AiWebSocket::SendBinary(const void* data, size_t len) {
    if (client_ == nullptr || !connected_) return false;
    return esp_websocket_client_send_bin(static_cast<esp_websocket_client_handle_t>(client_),
                                         static_cast<const char*>(data), static_cast<int>(len), pdMS_TO_TICKS(kWsSendTimeoutMs)) >= 0;
}

bool AiWebSocket::Pop(Msg* out, int timeout_ms) {
    std::unique_lock<std::mutex> lock(mu_);
    if (queue_.empty() && timeout_ms > 0) {
        cv_.wait_for(lock, std::chrono::milliseconds(timeout_ms), [this] { return !queue_.empty() || closed_.load(); });
    }
    if (queue_.empty()) return false;
    *out = std::move(queue_.front());
    queue_.pop_front();
    queued_bytes_ -= std::min(queued_bytes_, out->data.size());
    return true;
}

std::string AiWebSocket::CloseReason() const {
    std::lock_guard<std::mutex> lock(mu_);
    return reason_;
}

void AiWebSocket::Close() {
    if (client_ == nullptr) return;
    auto client = static_cast<esp_websocket_client_handle_t>(client_);
    if (connected_) esp_websocket_client_close(client, pdMS_TO_TICKS(1500));
    esp_websocket_client_destroy(client); // stops its task; no events after this
    client_ = nullptr;
    connected_ = false;
}

#endif  // CROSSINK_AI_VOICE

// ---- Wi-Fi ----------------------------------------------------------------------------

std::string AiWifiBegin(bool* started) {
    *started = false;
    if (WiFi.status() == WL_CONNECTED) return {};
    if (!wifictl::allowed()) return AiText("Wi-Fi is off: turn it on in Settings > System",
                                           "Wi-Fi đang tắt: bật trong Cài đặt > Hệ thống");
    const std::string ssid = WIFI_STORE.getLastConnectedSsid();
    const auto credential = ssid.empty() ? std::nullopt : WIFI_STORE.findCredential(ssid);
    if (!credential) return AiText("No saved Wi-Fi network: join one in Settings first",
                                   "Chưa có Wi-Fi đã lưu: hãy kết nối một mạng trong Cài đặt");
    WiFi.mode(WIFI_STA);
    WiFi.begin(credential->ssid.c_str(), credential->password.c_str());
    *started = true;
    return {};
}

std::string AiWifiWait(const std::atomic<bool>* cancel, int timeout_ms) {
    const int64_t t0 = esp_timer_get_time();
    while (WiFi.status() != WL_CONNECTED && (esp_timer_get_time() - t0) / 1000 < timeout_ms) {
        if (cancel && cancel->load()) return AiText("Cancelled", "Đã huỷ");
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (WiFi.status() != WL_CONNECTED) {
        ESP_LOGW(TAG, "Wi-Fi did not connect");
        return AiText("Wi-Fi did not connect", "Không kết nối được Wi-Fi");
    }
    ESP_LOGI(TAG, "Wi-Fi up in %d ms", static_cast<int>((esp_timer_get_time() - t0) / 1000));
    return {};
}

void AiWifiDown() {
    WiFi.disconnect(true);
    vTaskDelay(pdMS_TO_TICKS(30));
    WiFi.mode(WIFI_OFF);
}

#endif  // CROSSINK_AI
