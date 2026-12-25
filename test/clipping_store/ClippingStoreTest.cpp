#include <HalStorage.h>
#include <uzlib.h>

#include <cassert>
#include <cstdlib>
#include <new>
#include <tuple>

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

// A chapter of 40 words, five to a page, with a description after the tenth ("word 09") that is drawn or not. Words
// 30 to 32 say what words 20 to 22 do.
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
  mutable int loads = 0;

  enum class Image { None, Displayed, Placeholder };
  explicit FakeSection(const Image image, const uint16_t length = 30) {
    for (uint32_t i = 0; i < 40; ++i) {
      if (i % 5 == 0) pages.emplace_back();
      const uint32_t name = i >= 30 && i < 33 ? i - 10 : i;
      const std::string word = (name < 10 ? "word0" : "word") + std::to_string(name);
      // The first word of a page is drawn indented; the last goes on after a hyphen, as the layout inserts them.
      const std::string drawn = (i % 5 == 0 ? "\xe2\x80\x83" : "") + word + (i % 5 == 4 ? "-" : "");
      pages.back().words.push_back({drawn, {i * 7, i * 7 + 6}});
      if (image != Image::None && i == 9) {
        const bool shown = image == Image::Placeholder;
        if (shown) pages.back().words.push_back({"[Image:", {70, 70}});
        spans.add({70, 70, shown ? length : uint16_t{0}, length, shown});
      }
    }
    pageCount = static_cast<uint16_t>(pages.size());
  }
  const FakePage* loadPage(const int page) const {
    ++loads;
    return &pages.at(page);
  }
  std::optional<uint16_t> getPageForVisibleTextOffset(const uint32_t offset) const {
    return static_cast<uint16_t>(std::min<uint32_t>(offset / 35, pageCount - 1U));
  }
  bool hasImageText() const { return !spans.empty(); }
  uint32_t sourceOffsetWithoutImageText(const uint32_t offset) const { return spans.sourceWithout(offset); }
  uint32_t sourceOffsetWithoutAnyImageText(const uint32_t offset) const { return spans.sourceWithoutAll(offset); }
  uint32_t imageTextSignature() const { return spans.signature(); }
};
constexpr auto eachFakeWord = [](const FakePage& page, auto&& visit) {
  for (const auto& [word, range] : page.words)
    if (!visit(range, word.c_str())) return;
};
void settle(const FakeSection& section) { ClippingOffsetUpgrade::settle(section, store, 0, eachFakeWord); }
void expectRange(const uint32_t start, const uint32_t end, const ClippingOffsetKind kind) {
  const Clipping* clip = store.clippingAt(store.clippingCount() - 1);
  assert(clip->sourceStart == start && clip->sourceEnd == end && clip->offsetKind == kind);
}
void expectShown(const FakeSection& section, const uint32_t start, const uint32_t end) {
  const auto shown = ClippingOffsetUpgrade::rangeIn(section, *store.clippingAt(store.clippingCount() - 1));
  assert(shown.start == start && shown.end == end);
}
void addText(const std::string& text, const uint32_t start, const uint32_t end, const ClippingOffsetKind kind) {
  assert(store.addClipping(0, 4, 4, 8, 0, 2, 3, "Chapter", 0, text, UINT16_MAX, 123, start, end) ==
         ClippingStore::AddResult::Added);
  const_cast<Clipping*>(store.clippingAt(store.clippingCount() - 1))->offsetKind = kind;
}
// One clipping alone, as read from the card again.
void saved(const std::string& text, const uint32_t start, const uint32_t end, const ClippingOffsetKind kind) {
  reset();
  assert(load());
  addText(text, start, end, kind);
  addText("other", 0, 1, Clipping{}.offsetKind);
  assert(store.removeClippingAt(1));  // writes the file with the first one's kind
  store.unload();
  assert(load());
  assert(store.clippingAt(0)->offsetKind == kind);
}
void reopen() {
  store.unload();
  assert(load());
}

void offsetsCountedWithImageTextAreConverted() {
  using enum ClippingOffsetKind;
  using enum FakeSection::Image;
  const std::string quote = "word20 word21\nword22";  // words 20 to 22 lie at 140 to 160
  const FakeSection plain(None), display(Displayed), placeholder(Placeholder);

  for (const auto kind : {CountsImageText, Unknown}) {
    // Saved with the description drawn or not, first opened with it drawn or not.
    for (const uint32_t shift : {0, 30}) {
      for (const auto* section : {&display, &placeholder}) {
        saved(quote, 140 + shift, 160 + shift, kind);
        settle(*section);
        expectRange(140, 160, Text);
        reopen();
        expectRange(140, 160, Text);
        for (const auto* later : {&placeholder, &display}) {  // the setting changed and changed back
          settle(*later);
          expectRange(140, 160, Text);
          expectShown(*later, 140, 160);
        }
      }
    }

    // A text that is at none of the places keeps its range on the card and is shown as v2.19.x shows it.
    saved("another edition", 170, 190, kind);
    const std::string before = bytes(path());
    settle(placeholder);
    expectRange(170, 190, kind);
    expectShown(placeholder, 140, 160);
    expectShown(display, 170, 190);
    int loads = placeholder.loads;
    settle(placeholder);  // Not looked for again at every page...
    assert(placeholder.loads == loads);
    loads = display.loads;
    settle(display);  // ... but in another layout,
    assert(display.loads > loads);
    reopen();
    assert(bytes(path()) == before);
    loads = placeholder.loads;
    settle(placeholder);  // and when the book is opened again.
    assert(placeholder.loads > loads);

    // Nothing to compare with: the same.
    saved("", 170, 190, kind);
    settle(placeholder);
    expectRange(170, 190, kind);
  }

  // Memory ran short for some descriptions only: no layout tells how much was counted. Another one that draws the same
  // descriptions does, once the text was looked for in vain in the first.
  FakeSection two(Displayed), sameTwo(Displayed);
  two.spans.add({77, 77, 0, 20, false});
  sameTwo.spans.clear();
  sameTwo.spans.add({70, 70, 0, 30, false});
  sameTwo.spans.add({77, 77, 20, 20, true});
  saved(quote, 160, 180, CountsImageText);
  settle(two);
  expectRange(160, 180, CountsImageText);
  settle(sameTwo);
  expectRange(140, 160, Text);

  // v2.19.1 after this firmware: it marks a settled range as its own. Back here it is not converted twice.
  saved(quote, 170, 190, CountsImageText);
  settle(placeholder);
  expectRange(140, 160, Text);
  assert(store.saveToFile());
  store.unload();
  saved(quote, 140, 160, CountsImageText);  // what v2.19.1 writes
  settle(placeholder);
  expectRange(140, 160, Text);

  // The same words again as far away as the description is long: both ways of counting find them, so neither is taken.
  const FakeSection far(Placeholder, 70);
  saved(quote, 210, 230, CountsImageText);
  settle(far);
  expectRange(210, 230, CountsImageText);
  expectShown(far, 140, 160);
  // More words decide it.
  saved("word20 word21 word22 word23", 210, 237, CountsImageText);
  settle(far);
  expectRange(140, 167, Text);

  // The words between the first and the last count too, on every page the text goes over.
  saved("word20 wrong word22", 170, 190, CountsImageText);
  settle(placeholder);
  expectRange(170, 190, CountsImageText);
  saved("word23 word24 word25 word26", 191, 218, CountsImageText);
  settle(placeholder);
  expectRange(161, 188, Text);
  saved("word23 word24 word25 wrong", 191, 218, CountsImageText);
  settle(placeholder);
  expectRange(191, 218, CountsImageText);
  // Part of a word, and spaces and soft hyphens that the page does not draw.
  saved("rd20\xc2\xa0wo\xc2\xadrd21  word", 172, 188, CountsImageText);
  settle(placeholder);
  expectRange(142, 158, Text);
  // Over the description, which the text has when it was drawn.
  saved("word09 [Image: word10", 63, 106, CountsImageText);
  settle(placeholder);
  expectRange(63, 76, Text);

  // Before the image, or without one, there is nothing to convert, look for or write.
  for (const auto* section : {&placeholder, &plain}) {
    saved("any text", 7, 20, CountsImageText);
    const int loads = section->loads;
    settle(*section);
    expectRange(7, 20, CountsImageText);
    expectShown(*section, 7, 20);
    assert(section->loads == loads);
  }

  // A place between two words ends the search at the pages around it, whether it is on one page or between two.
  // Here as saved: 181 is a space on page 5, 174 the one between pages 4 and 5.
  for (const auto& [offset, estimate, loads] : {std::tuple{181u, 5, 1}, {174u, 4, 2}, {174u, 5, 2}, {181u, 2, 4}}) {
    const int before = placeholder.loads;
    assert(!SourcePageSearch::pageAt(placeholder, offset, estimate, eachFakeWord));
    assert(placeholder.loads - before == loads);
  }
  for (const int estimate : {0, 4, 7}) {
    assert(SourcePageSearch::pageAt(placeholder, 142, estimate, eachFakeWord) == 4);
    assert(!SourcePageSearch::pageAt(placeholder, 5000, estimate, eachFakeWord));
  }
  saved("nowhere", 181, 195, CountsImageText);  // tried at 151, a word, and at 181: 2 + 1 pages
  const int settleLoads = placeholder.loads;
  settle(placeholder);
  expectRange(181, 195, CountsImageText);
  assert(placeholder.loads - settleLoads == 3);

  // A clipping of the description alone is found as one without a range, and keeps the one it has.
  saved("tree", 72, 98, CountsImageText);
  settle(placeholder);
  expectRange(72, 98, CountsImageText);
  assert(!ClippingOffsetUpgrade::hasPlaceIn(placeholder, *store.clippingAt(0)));

  // New clippings count as the layout does.
  saved(quote, 140, 160, Text);
  expectRange(140, 160, Text);
  expectShown(placeholder, 140, 160);

  // A text cut at the store's limit, in a word.
  std::string page;
  FakeSection large(Placeholder);
  large.pages.clear();
  for (uint32_t i = 0; i < 100; ++i) {
    if (i % 10 == 0) large.pages.emplace_back();
    const std::string word(99, static_cast<char>('a' + i % 26));
    large.pages.back().words.push_back({word, {i * 100, i * 100 + 99}});
    page += word + " ";
  }
  large.pageCount = 10;
  saved(page.substr(1000, CLIPPING_TEXT_MAX), 1030, 6030, CountsImageText);
  settle(large);
  expectRange(1000, 6000, Text);
  saved(page.substr(1000, CLIPPING_TEXT_MAX - 1) + "#", 1030, 6030, CountsImageText);
  settle(large);
  expectRange(1030, 6030, CountsImageText);

  // Downloads are marked as such on the card, and a second download leaves a settled range alone.
  reset();
  const std::string key = "0123456789abcdefdownloaded";
  Clipping download;
  download.sourceStart = 170;
  download.sourceEnd = 190;
  assert(ClippingStore::mergeFromSync(BOOK, download, quote, key, false));
  assert(load());
  expectRange(170, 190, Unknown);
  settle(placeholder);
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
