#pragma once

#if CROSSINK_AI_VOICE

// xteink-pokemon: from inkdesk-metalio (main/ai_xiaozhi.*), CROSSINK_AI_VOICE only.
//
// xiaozhi on the public xiaozhi.me server (or the address in the settings):
// the OTA (configuration) call that hands out the WebSocket address, the
// first-run activation code the owner types at xiaozhi.me, and opening the
// WebSocket with the "hello" exchange. The reader ignores the firmware this
// server offers: it never updates itself from there.

#include <atomic>
#include <string>

#include "ai_net.h"
#include <ai_proto.h>

namespace xiaozhi {

enum class Check { kReady, kNeedsCode, kFailed };

struct Status {
    Check check = Check::kFailed;
    std::string code, message; // kNeedsCode: show these
    std::string error;         // kFailed: why (AiText)
    XzConfig config;           // kReady: where to connect
};

/** The OTA call (Wi-Fi joined). Blocking, a few seconds; a ready answer is kept 30 min. */
Status CheckConfig();
/** Forget the kept answer (the server moved, a session could not open). */
void ForgetConfig();
/**
 * One activation poll after the code was shown: true once the owner has
 * bound the device at xiaozhi.me (then CheckConfig again for the address).
 */
bool PollActivation(std::string* error);

/** An open conversation channel: the WebSocket after both hellos. */
struct Link {
    AiWebSocket ws;
    std::string session_id;
    int server_rate = 16000;  // Opus sample rate the server sends
    int server_frame_ms = 60;
};
/** Connect and exchange hellos (blocking up to ~15 s). */
bool Open(const XzConfig& config, Link* link, std::string* error);

} // namespace xiaozhi

#endif  // CROSSINK_AI_VOICE
