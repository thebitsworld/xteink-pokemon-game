#pragma once

#if CROSSINK_AI_VOICE

// xteink-pokemon: from inkdesk-metalio (main/ai_voice.*), on src/platform/PlusAudio; CROSSINK_AI_VOICE only.
//
// A spoken conversation with the chosen assistant, push to talk:
//   xiaozhi         WebSocket, Opus 16 kHz up, Opus down, device tools over MCP
//   Gemini          Gemini Live (WebSocket), PCM 16 kHz up, 24 kHz down, function calls
//   ChatGPT         Realtime (WebSocket), PCM 24 kHz both ways, function calls
//   Claude          no voice of its own: the words heard by Gemini or ChatGPT
//                   (speech to text), Claude's streamed answer read sentence by
//                   sentence by the same lender (text to speech)
// One task owns the microphone, the speaker and the connection (the
// PlusAudio rule). The screen sets "talking" while the button is held,
// reads the state and transcript, and runs the device tools the assistant
// asks for (they touch the app, so they run on the app's task). The session
// closes by itself a while after the last turn, radio and audio off.

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "ai_audio.h"
#include <ai_proto.h>

class AiVoice {
public:
    enum class State {
        kIdle,       // not started / closed
        kConnecting,
        kActivation, // xiaozhi: show the code, wait for the owner to type it at xiaozhi.me
        kReady,      // connected, waiting for the button
        kListening,  // the mic is on
        kThinking,   // sent, waiting for the answer
        kSpeaking,
        kError,
    };
    struct Line {
        bool user = true;
        std::string text;
    };
    struct View {
        State state = State::kIdle;
        std::string error;           // kError: why
        std::string code, code_note; // kActivation
        std::vector<Line> lines;     // the conversation, oldest first
        int version = 0;
        bool closed_idle = false;    // closed after the quiet time
    };
    struct ToolCall {
        std::string id;              // the vendor's call id (MCP: the JSON-RPC id)
        const AiTool* tool = nullptr;
        AiToolArgs args;
    };

    AiVoice();
    ~AiVoice();
    /** Start a session with `vendor` (connects in the background); false with `why` if it cannot. */
    bool Start(AiVendor vendor, std::string* why);
    /** The push-to-talk button is held (true) or let go (false). */
    void Talk(bool down);
    /** Close (waits up to a few seconds for the task to end). */
    void Stop();
    bool Running() const;
    View Get() const;
    /** A tool the assistant wants run (by the app's task); then ToolDone. */
    bool PopTool(ToolCall* out);
    void ToolDone(const ToolCall& call, const std::string& result, bool error);
    /** The session closes this long after the last turn (default 60 s). */
    void SetIdleClose(int seconds) { idle_close_s_ = seconds; }
    /** Live interpreting Vietnamese <-> English (PLAN 42) instead of the assistant; set before Start. */
    void SetInterpret(bool on) { interpret_ = on; }

    // ---- for the sessions (ai_voice.cc) ----
    struct Shared;

private:
    static void TaskMain(void* arg);
    void Run();
    std::shared_ptr<Shared> sh_;
    AiVendor vendor_ = AiVendor::kXiaozhi;
    void* task_ = nullptr;
    int idle_close_s_ = 60;
    bool interpret_ = false;
};

#endif  // CROSSINK_AI_VOICE
