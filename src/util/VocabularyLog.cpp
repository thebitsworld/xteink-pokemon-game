#include "VocabularyLog.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WordOfDay.h>

#include <cstdio>

#include "CrossPointSettings.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "util/Dictionary.h"

namespace vocabulary_log {
namespace {
constexpr uint32_t MAX_ENTRY_BYTES = 4096;
constexpr size_t DEFINITION_BYTES = 300;

std::string placeBook;
std::string placeAuthor;
std::string placeChapter;
int placePage = -1;
}  // namespace

void setPlace(const std::string& book, const std::string& author, const std::string& chapter, const int page) {
  placeBook = book;
  placeAuthor = author;
  placeChapter = chapter;
  placePage = page;
}

void append(const std::string& bookCachePath, const std::string& word) {
  if (!SETTINGS.saveVocabulary || word.empty()) return;

  std::string definition;
  const char* const cachePath = bookCachePath.empty() ? nullptr : bookCachePath.c_str();
  if (Dictionary::exists(cachePath)) {
    const std::string raw = Dictionary::lookupBrief(word, MAX_ENTRY_BYTES, cachePath);
    if (!raw.empty()) definition = word_of_day::shortDefinition(raw, word, DEFINITION_BYTES);
  }

  JsonDocument doc;
  doc["word"] = word;
  doc["definition"] = definition;
  ReadingStatsDateTime now;
  if (getCurrentLocalReadingStatsDateTime(now)) {
    char time[24];
    snprintf(time, sizeof(time), "%04u-%02u-%02u %02u:%02u", static_cast<unsigned>(now.date.year),
             static_cast<unsigned>(now.date.month), static_cast<unsigned>(now.date.day),
             static_cast<unsigned>(now.hour), static_cast<unsigned>(now.minute));
    doc["time"] = time;
  }
  if (!placeBook.empty()) doc["book"] = placeBook;
  if (!placeAuthor.empty()) doc["author"] = placeAuthor;
  if (!placeChapter.empty()) doc["chapter"] = placeChapter;
  if (placePage >= 0) doc["page"] = placePage;

  std::string line;
  serializeJson(doc, line);
  line += '\n';

  HalFile file = Storage.open(PATH, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) {
    LOG_ERR("VOCAB", "cannot open %s", PATH);
    return;
  }
  if (file.write(reinterpret_cast<const uint8_t*>(line.data()), line.size()) != line.size()) {
    LOG_ERR("VOCAB", "write failed");
  }
  file.close();
}

}  // namespace vocabulary_log
