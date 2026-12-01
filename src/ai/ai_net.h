#pragma once

// xteink-pokemon: from inkdesk-metalio (main/ai_net.*); the WebSocket comes with the voice assistant.
//
// Network for the assistant: an HTTPS request whose answer is handed over
// as it arrives (server-sent events), and a WebSocket with a queue of whole
// messages. TLS always checks the server against the ESP-IDF certificate
// bundle. Only the host and path are logged: never a header (the keys), a
// query or a body. Wi-Fi must be connected.
//
// Both give up when nothing arrives for a while, so pulling the network in
// the middle of an answer ends it with an error instead of hanging.

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <string>

#include <ai_proto.h>

struct AiHttpResult {
    int status = 0;     // 0: no answer (network, TLS); -1: cancelled
    std::string error;  // why, for the screen (AiText)
    std::string body;   // the body when not streamed (or an error's, up to 8 KB)
};

/**
 * Send `r`. On a 2xx answer each piece of the body goes to `on_data`
 * (return false to stop); without `on_data` the body is kept in the result
 * (up to `max_body`). `cancel` (may be nullptr) is checked about every
 * 0.3 s. `idle_ms`: no data that long and the request fails.
 */
AiHttpResult AiHttp(const AiRequest& r, const std::function<bool(const char*, size_t)>& on_data,
                    const std::atomic<bool>* cancel, int idle_ms = 25000, size_t max_body = 2 * 1024 * 1024);

/** "host/path" of a URL for the log (no query, no user info). */
std::string AiLogUrl(const std::string& url);

/**
 * Start joining the last network the reader joined (as Desk does). On the app's task: Arduino's WiFi.begin may write
 * NVS, which a task with its stack in PSRAM must not. `started` is true when this call turned Wi-Fi on. "" when
 * joining (or already connected), else why not (for the screen).
 */
std::string AiWifiBegin(bool* started);
/** Wait up to `timeout_ms` for the connection (any task). "" when connected, else why not. */
std::string AiWifiWait(const std::atomic<bool>* cancel, int timeout_ms = 20000);
/** Wi-Fi off (the app's task). */
void AiWifiDown();
