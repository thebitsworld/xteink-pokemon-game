#pragma once

#if CROSSINK_AI_VOICE

// xteink-pokemon (PLAN 105): Ask AI answered by xiaozhi in writing, free once the reader is bound at xiaozhi.me.
// One WebSocket session per question: the hello, a short message given as if it was heard (XzDetect, the text from
// AiXiaozhiTaskText), the server's MCP calls for the page and the passage answered here from the task's context
// (no SD card, no app task), the answer collected from the "tts sentence_start" messages, the voice frames dropped.
// It ends a moment after "tts stop", or on a time-out. Built with the voice assistant only (the WebSocket).

#include <memory>
#include <string>

#include "ai_provider.h"

/** A provider for one reader task; nullptr with `why` when xiaozhi cannot do this task (the recap). */
std::unique_ptr<AiProvider> AiMakeXiaozhiTextProvider(const AiTaskContext& context, std::string* why);

#endif  // CROSSINK_AI_VOICE
