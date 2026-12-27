#include <Epub.h>
#include <GfxRenderer.h>
#include <PrintSerialization.h>
#include <Serialization.h>
#include <ZipFile.h>

#include "Epub/Page.h"
#include "Epub/hyphenation/Hyphenator.h"
#include "Epub/parsers/ChapterHtmlSlimParser.h"
#include "sync/ProgressBookIterator.h"

#include <deque>

Epub::Epub(std::string path, const std::string& cacheDir) : filepath(std::move(path)), cachePath(cacheDir) {}
Epub::~Epub() = default;

const std::string& Epub::getCachePath() const { return cachePath; }
const std::string& Epub::getPath() const { return filepath; }
void ProgressBookIterator::rememberPath(const std::string&, const std::string&) {}
const std::string& Epub::getLanguage() const {
  static const std::string language = "en";
  return language;
}
BookMetadataCache::SpineEntry Epub::getSpineItem(int) const { return {}; }
std::vector<BookMetadataCache::TocEntry> testTocEntries;
BookMetadataCache::TocEntry Epub::getTocItem(int i) const { return testTocEntries.at(i); }
int Epub::getTocItemsCount() const { return testTocEntries.size(); }
int Epub::getTocIndexForSpineIndex(int spine) const {
  for (size_t i = 0; i < testTocEntries.size(); ++i)
    if (testTocEntries[i].spineIndex == spine) return i;
  return -1;
}
bool Epub::beginStagedChapter(const std::string&, ZipFileStreamReader& stream) const {
  return !stagedChaptersRefused && stream.begin();
}
bool Epub::readItemContentsToStream(const std::string&, Print&, size_t, bool) const { return false; }

uint32_t testHyphenationIdentity = 1;
uint32_t Hyphenator::patternIdentity(const std::string&) { return testHyphenationIdentity; }

void Hyphenator::setPreferredLanguage(const std::string&) {}

ChapterHtmlSlimParser::~ChapterHtmlSlimParser() = default;
bool ChapterHtmlSlimParser::prewarmSectionAdvanceStep() { return false; }
// The chapter bytes each layout step reads up to, one page a step; none: the parser does not start.
std::deque<size_t> testParseSteps;
bool ChapterHtmlSlimParser::beginParse() { return !testParseSteps.empty(); }
ChapterHtmlSlimParser::ParseStatus ChapterHtmlSlimParser::parseStep() {
  if (testParseSteps.empty()) return ParseStatus::Done;
  const size_t wanted = testParseSteps.front();
  testParseSteps.pop_front();
  if (extendStagedInput_ && !extendStagedInput_(stagedInputContext_, wanted)) return ParseStatus::Error;
  completePageFn(std::make_unique<Page>(), 0, 0, 0, 0);
  return ParseStatus::More;
}
bool ChapterHtmlSlimParser::finishParse() { return true; }
void ChapterHtmlSlimParser::abortParse() {}
void ChapterHtmlSlimParser::releaseInputFile() {}

bool Page::serialize(Print& file) const {
  constexpr uint32_t marker = 0x50414745;
  return serialization::tryWritePod(file, marker);
}

std::unique_ptr<Page> Page::deserialize(FsFile& file) {
  uint32_t marker = 0;
  if (!serialization::tryReadPod(file, marker) || marker != 0x50414745) return nullptr;
  return std::make_unique<Page>();
}

uint16_t Page::imageEstimateUnits(uint16_t, uint16_t) const { return 0; }
