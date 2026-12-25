#include <HalStorage.h>
#include <uzlib.h>

#include <cassert>
#include <cstdlib>
#include <new>

#include <Epub/ImageTextSpans.h>

#include "ClippingStore.h"
#include "activities/reader/ClippingOffsetUpgrade.h"
#include "activities/reader/ReadingStatsUtils.h"

namespace {
bool failArray = false;
}
void* operator new[](size_t size, const std::nothrow_t&) noexcept {
  if (std::exchange(failArray, false)) return nullptr;
  return std::malloc(size ? size : 1);
}
void operator delete[](void* bytes) noexcept { std::free(bytes); }
void operator delete[](void* bytes, const std::nothrow_t&) noexcept { std::free(bytes); }
bool ReadingStatsDate::isValid() const { return false; }
uint32_t readingStatsDayIndex(const ReadingStatsDate&) { return 0; }
void SyncPending::SessionMarker::mark(const std::string&, uint8_t) {}

namespace {
constexpr char BOOK[] = "/book.epub";
ClippingStore& store = ClippingStore::getInstance();
template <class T>
void pod(std::string& out, T value) {
  out.append(reinterpret_cast<const char*>(&value), sizeof(value));
}
void string(std::string& out, const std::string& value) {
  pod(out, static_cast<uint32_t>(value.size()));
  out += value;
}
std::string path() {
  return "/.crosspoint/clippings/epub_" + std::to_string(uzlib_crc32(BOOK, sizeof(BOOK) - 1, 0)) + ".bin";
}
std::string bytes(const std::string& name) {
  const auto& v = fake::files.at(name)->bytes;
  return {v.begin(), v.end()};
}
std::string fixture(uint8_t version = 7, uint16_t count = 2, uint32_t sourceStart = UINT32_MAX,
                    uint32_t sourceEnd = UINT32_MAX) {
  std::string out;
  pod(out, version);
  pod(out, count);
  string(out, "Title");
  string(out, "Author");
  string(out, BOOK);
  if (version >= 5) {
    pod(out, uint16_t(1));
    string(out, version >= 6 ? "0123456789abcdefdeleted" : "legacy-deleted");
  }
  for (uint16_t i = 0; i < count; ++i) {
    for (uint16_t x : {i, uint16_t(0), uint16_t(0), uint16_t(1), uint16_t(0), uint16_t(2), uint16_t(3), uint16_t(0)})
      pod(out, x);
    pod(out, uint32_t(0));
    if (version >= 3) pod(out, uint32_t(123));
    if (version >= 4) pod(out, uint16_t(UINT16_MAX));
    if (version >= 7) {
      pod(out, sourceStart);
      pod(out, sourceEnd);
    }
    if (version >= 5) {
      string(out, version >= 6 ? "0123456789abcdefexisting" : "legacy");
      pod(out, uint8_t(version >= 6 ? 3 : 1));
    }
    out.append(CLIPPING_CHAPTER_TITLE_MAX, '\0');
    if (version == 1)
      pod(out, uint32_t(7));
    else
      pod(out, uint16_t(7));
    out += "passage";
  }
  return out;
}
bool load() { return store.loadForBook(BOOK, "Title", "Author", "epub"); }
auto add() { return store.addClipping(0, 0, 0, 1, 0, 2, 3, "Chapter", 0, "new passage", UINT16_MAX, 123); }
void reset() {
  failArray = false;
  store.unload();
  fake::reset();
}
void cannotMutate(const std::string& original) {
  assert(!store.hasClippings());
  assert(add() == ClippingStore::AddResult::SaveFailed);
  assert(!store.removeClippingAt(0));
  assert(!store.cacheResolvedLayoutRange(0, 0, 0, 1, 123));
  assert(!store.saveToFile());
  store.clearAll();
  store.unload();
  assert(bytes(path()) == original);
}

// A chapter of 40 words, five to a page, with a description drawn after the tenth ("word 09").
struct Range {
  uint32_t start, end;
  bool valid() const { return start < end; }
};
struct FakePage {
  std::vector<std::pair<std::string, Range>> words;
};
struct FakeSection {
  std::vector<FakePage> pages;
  ImageTextSpans spans;
  uint16_t pageCount = 0;

  explicit FakeSection(const bool image) {
    for (uint32_t i = 0; i < 40; ++i) {
      if (i % 5 == 0) pages.emplace_back();
      const std::string word = (i < 10 ? "word0" : "word") + std::to_string(i);
      // The first word of a page is drawn indented; the last goes on after a hyphen, as the layout inserts them.
      const std::string drawn = (i % 5 == 0 ? "\xe2\x80\x83" : "") + word + (i % 5 == 4 ? "-" : "");
      pages.back().words.push_back({drawn, {i * 7, i * 7 + 6}});
      if (image && i == 9) {
        pages.back().words.push_back({"[Image:", {70, 70}});
        spans.add({70, 70, 30, 30});
      }
    }
    pageCount = static_cast<uint16_t>(pages.size());
  }
  const FakePage* loadPage(const int page) const { return &pages.at(page); }
  std::optional<uint16_t> getPageForVisibleTextOffset(const uint32_t offset) const {
    return static_cast<uint16_t>(std::min<uint32_t>(offset / 35, pageCount - 1U));
  }
  bool hasImageText() const { return !spans.empty(); }
  uint32_t sourceOffsetWithoutImageText(const uint32_t offset) const { return spans.sourceWithout(offset); }
};
constexpr auto eachFakeWord = [](const FakePage& page, auto&& visit) {
  for (const auto& [word, range] : page.words)
    if (!visit(range, word.c_str())) return;
};
void settle(const FakeSection& section) {
  ClippingOffsetUpgrade::settle(section, store, 0, eachFakeWord);
}
void expectRange(const uint32_t start, const uint32_t end, const ClippingOffsetKind kind) {
  const Clipping* clip = store.clippingAt(store.clippingCount() - 1);
  assert(clip->sourceStart == start && clip->sourceEnd == end && clip->offsetKind == kind);
}
// Words 20 to 22, saved with `shift` more characters before them.
void addWords(const std::string& text, const uint32_t shift, const ClippingOffsetKind kind) {
  assert(store.addClipping(0, 4, 4, 8, 0, 2, 3, "Chapter", 0, text, UINT16_MAX, 123, 140 + shift, 160 + shift) ==
         ClippingStore::AddResult::Added);
  const_cast<Clipping*>(store.clippingAt(store.clippingCount() - 1))->offsetKind = kind;
}

void offsetsCountedWithImageTextAreConverted() {
  using enum ClippingOffsetKind;
  const std::string quote = "word20 word21 word22";
  const FakeSection plain(false), images(true);

  // A file of v2.19.x: its ranges count image descriptions. Here they are words 20 to 22.
  reset();
  fake::add(path(), fixture(7, 1, 170, 190));
  assert(load());
  expectRange(170, 190, CountsImageText);
  const auto shown = ClippingOffsetUpgrade::rangeIn(images, *store.clippingAt(0));  // while the chapter is built
  assert(shown.start == 140 && shown.end == 160);
  settle(images);
  expectRange(140, 160, Text);
  store.unload();
  assert(load());
  expectRange(140, 160, Text);
  settle(images);  // once
  expectRange(140, 160, Text);

  // Without images nothing moves, before the image neither.
  reset();
  fake::add(path(), fixture(7, 1, 140, 160));
  assert(load());
  settle(plain);
  expectRange(140, 160, Text);
  reset();
  fake::add(path(), fixture(7, 1, 7, 20));
  assert(load());
  settle(images);
  expectRange(7, 20, Text);

  // A clipping of the description alone is left without a range.
  reset();
  fake::add(path(), fixture(7, 1, 72, 98));
  assert(load());
  settle(images);
  expectRange(UINT32_MAX, UINT32_MAX, Text);

  // New clippings count as the layout does.
  reset();
  assert(load());
  assert(store.addClipping(0, 4, 4, 8, 0, 2, 3, "Chapter", 0, quote, UINT16_MAX, 123, 140, 160) ==
         ClippingStore::AddResult::Added);
  store.unload();
  assert(load());
  expectRange(140, 160, Text);

  // From the server: the text tells. Counted now, counted before, and text that is at neither place.
  reset();
  assert(load());
  addWords(quote, 0, Unknown);
  settle(images);
  expectRange(140, 160, Text);
  addWords(quote, 30, Unknown);
  settle(images);
  expectRange(140, 160, Text);
  addWords("another edition", 30, Unknown);
  settle(images);
  expectRange(170, 190, Text);
  addWords(quote, 30, Unknown);
  settle(plain);
  expectRange(170, 190, Text);

  // Downloads are marked as such on the card, and a second download leaves a settled range alone.
  reset();
  const std::string key = "0123456789abcdefdownloaded";
  Clipping download;
  download.sourceStart = 170;
  download.sourceEnd = 190;
  assert(ClippingStore::mergeFromSync(BOOK, download, quote, key, false));
  assert(load());
  expectRange(170, 190, Unknown);
  settle(images);
  expectRange(140, 160, Text);
  store.unload();
  assert(ClippingStore::mergeFromSync(BOOK, download, quote, key, false));
  assert(load());
  expectRange(140, 160, Text);
  reset();
}
}  // namespace
int main() {
  offsetsCountedWithImageTextAreConverted();
  // Every readable version still loads and rewrites in CrossInk's v7 format.
  for (uint8_t version = 1; version <= 7; ++version) {
    reset();
    fake::add(path(), fixture(version));
    assert(load());
    assert(store.clippingCount() == 2);
    std::string text;
    assert(store.readClippingText(1, text) && text == "passage");
    assert(add() == ClippingStore::AddResult::Added);
    store.unload();
    assert(load());
    assert(store.clippingCount() == 3);
  }
  reset();
  assert(load());
  assert(store.addClipping(0, 1, 2, 3, 0, 5, 6, "Chapter", 1, "same passage", UINT16_MAX, 123, 100, 180) ==
         ClippingStore::AddResult::Added);
  store.unload();
  assert(load());
  assert(store.clippingAt(0)->sourceStart == 100 && store.clippingAt(0)->sourceEnd == 180);
  reset();
  fake::add(path(), fixture(6));
  assert(load());
  assert(!store.cacheSourceRange(0, 20, UINT32_MAX));
  assert(store.cacheSourceRange(0, UINT32_MAX, 40));
  store.unload();
  assert(load());
  assert(store.clippingAt(0)->sourceStart == 20 && store.clippingAt(0)->sourceEnd == 40);
  reset();
  const auto invalidSource = fixture(7, 1, 40, 20);
  fake::add(path(), invalidSource);
  assert(!load());
  cannotMutate(invalidSource);
  reset();
  assert(load());
  assert(store.addClipping(0, 0, 0, 1, 0, 0, 1, "", 0, "fragment", UINT16_MAX, 123, UINT32_MAX, 0) ==
         ClippingStore::AddResult::Added);
  store.unload();
  assert(load());
  assert(clippingSourceRangeBlocked(*store.clippingAt(0)));
  assert(!store.cacheSourceRange(0, 0, 20));
  bool edgeMatch = false;
  assert(store.clippingTextMatchesEdges(*store.clippingAt(0), "frag", "ment", edgeMatch) && edgeMatch);
  assert(store.clippingTextMatchesEdges(*store.clippingAt(0), "other", "ment", edgeMatch) && !edgeMatch);
  reset();
  fake::add(path(), fixture(6));
  assert(load());
  assert(store.cacheSourceRange(0, UINT32_MAX, 0));
  assert(clippingSourceRangeBlocked(*store.clippingAt(0)));
  assert(store.clippingAt(0)->layoutSignature == 0);
  // Every truncation boundary, including a complete first record and partial second.
  for (uint8_t version = 1; version <= 7; ++version) {
    const std::string good = fixture(version);
    for (size_t cut = 0; cut < good.size(); ++cut) {
      reset();
      const auto truncated = good.substr(0, cut);
      fake::add(path(), truncated);
      assert(!load());
      cannotMutate(truncated);
    }
  }
  const std::string good = fixture();
  reset();
  std::string huge;
  pod(huge, uint8_t(4));
  pod(huge, uint16_t(1));
  pod(huge, UINT32_MAX);
  fake::add(path(), huge);
  assert(!load());
  cannotMutate(huge);
  reset();
  fake::add(path(), good);
  failArray = true;
  assert(!load());
  cannotMutate(good);
  reset();
  assert(load());
  failArray = true;
  assert(add() == ClippingStore::AddResult::SaveFailed);
  assert(!store.hasClippings());
  assert(!fake::files.contains(path()));
  assert(add() == ClippingStore::AddResult::Added);
  // Allocation failure during a rewrite leaves both disk and index intact.
  const auto saved = bytes(path());
  failArray = true;
  assert(add() == ClippingStore::AddResult::SaveFailed);
  assert(store.clippingCount() == 1 && bytes(path()) == saved);
  store.unload();
  reset();
  fake::add(path(), fixture(4, CLIPPING_MAX_PER_BOOK));
  assert(load());
  assert(add() == ClippingStore::AddResult::LimitReached);
  reset();
  fake::add(path() + ".bak", good);
  assert(load());
  assert(store.clippingCount() == 2);
  assert(fake::files.contains(path()) && !fake::files.contains(path() + ".bak"));
  reset();
  fake::add(path() + ".bak", good);
  fake::failRename = 0;
  assert(!load());
  assert(add() == ClippingStore::AddResult::SaveFailed);
  store.unload();
  assert(bytes(path() + ".bak") == good && !fake::files.contains(path()));
  reset();
  fake::add(path(), good);
  assert(load());
  assert(!store.loadForBook(BOOK, "T", "A", "xtc"));
  cannotMutate(good);
  reset();
  fake::add(path(), good);
  assert(load());
  fake::failWrite = 0;
  assert(!store.removeClippingAt(0));
  assert(store.clippingCount() == 2 && bytes(path()) == good);
  fake::failSyncPath = path() + ".tmp";
  assert(!store.removeClippingAt(0));
  assert(store.clippingCount() == 2 && bytes(path()) == good);
  fake::failClosePath = path() + ".tmp";
  assert(!store.removeClippingAt(0));
  assert(store.clippingCount() == 2 && bytes(path()) == good);
  assert(store.saveToFile());
  reset();
}
