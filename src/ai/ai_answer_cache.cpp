#include "ai_answer_cache.h"

#if CROSSINK_AI && CROSSINK_ASK_AI  // Ask AI in the reader (CROSSINK_ASK_AI, built on no reader since 2026-12-16)

#include <HalStorage.h>
#include <Logging.h>

namespace aicache {
namespace {

constexpr const char* kDir = "/.crosspoint/ai-cache";
constexpr const char* kIndex = "/.crosspoint/ai-cache/index.txt";
constexpr size_t kMaxIndexBytes = 16 * 1024;  // 200 lines of ~24 bytes
constexpr size_t kMaxAnswerBytes = 64 * 1024;

std::string answerPath(const std::string& key) { return std::string(kDir) + "/" + key + ".txt"; }

AiCacheIndex readIndex() {
  AiCacheIndex index;
  std::string text;
  if (Storage.exists(kIndex) && Storage.readFileToString("AICACHE", kIndex, kMaxIndexBytes, text)) index.Parse(text);
  return index;
}

bool writeText(const std::string& path, const std::string& text) {
  HalFile file;
  if (!Storage.openFileForWrite("AICACHE", path, file)) return false;
  const size_t written = file.write(text.data(), text.size());
  file.close();
  return written == text.size();
}

}  // namespace

bool load(const std::string& key, AiCachedAnswer* out) {
  if (!AiCacheKeyValid(key)) return false;
  AiCacheIndex index = readIndex();
  if (!index.Has(key)) return false;
  std::string file;
  const std::string path = answerPath(key);
  if (!Storage.exists(path.c_str()) || !Storage.readFileToString("AICACHE", path, kMaxAnswerBytes, file) ||
      !AiCacheDecode(file, out)) {
    index.Remove(key);  // its file is gone or damaged
    writeText(kIndex, index.Serialize());
    return false;
  }
  index.Touch(key);
  writeText(kIndex, index.Serialize());
  LOG_INF("AICACHE", "hit %s (%u bytes)", key.c_str(), static_cast<unsigned>(file.size()));
  return true;
}

void save(const std::string& key, const AiCachedAnswer& answer) {
  if (!AiCacheKeyValid(key) || answer.text.empty()) return;
  const std::string file = AiCacheEncode(answer);
  if (file.size() > kMaxAnswerBytes) return;
  if (!Storage.ensureDirectoryExists(kDir)) return;
  if (!writeText(answerPath(key), file)) {
    LOG_ERR("AICACHE", "could not write %s", key.c_str());
    return;
  }
  AiCacheIndex index = readIndex();
  for (const std::string& old : index.Add(key, file.size())) {
    Storage.remove(answerPath(old).c_str());
  }
  writeText(kIndex, index.Serialize());
  LOG_INF("AICACHE", "kept %s (%u answers, %u bytes)", key.c_str(), static_cast<unsigned>(index.Count()),
          static_cast<unsigned>(index.Bytes()));
}

}  // namespace aicache

#endif  // CROSSINK_AI && CROSSINK_ASK_AI
