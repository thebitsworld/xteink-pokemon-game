#pragma once

#if CROSSINK_AI && CROSSINK_ASK_AI  // Ask AI in the reader (CROSSINK_ASK_AI, built on no reader since 2026-12-16)

// xteink-pokemon (PLAN 106c): answers kept on the card, /.crosspoint/ai-cache/ (index.txt + <key>.txt), so the same
// question asked of the same AI again is shown at once without a network call. At most 200 answers / 1 MB, the
// oldest dropped (lib/AiCore/ai_cache.h). The app's task only (SD card).

#include <ai_cache.h>

#include <string>

namespace aicache {

/** The answer kept for `key`, if any (it becomes the newest). */
bool load(const std::string& key, AiCachedAnswer* out);
/** Keep `answer` under `key`, dropping the oldest past the limits. */
void save(const std::string& key, const AiCachedAnswer& answer);

}  // namespace aicache

#endif  // CROSSINK_AI && CROSSINK_ASK_AI
