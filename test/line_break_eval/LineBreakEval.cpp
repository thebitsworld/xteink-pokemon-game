// Line breaks with hyphenation on: filled line by line (what bounded layouts still use) against chosen over the whole
// paragraph. Usage: LineBreakEval <texts dir> [picture dir]
#include <Epub/ParsedText.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <Epub/hyphenation/LanguageRegistry.h>
#include <Epub/hyphenation/generated/hyph-de.trie.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <builtinFonts/notosans_10_bold.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_regular.h>
#include <esp_heap_caps.h>
#include <malloc.h>
#include <zlib.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <new>
#include <string>
#include <vector>

namespace {
size_t heapNow = 0, heapPeak = 0, arenaPeak = 0;
size_t arenaBytes() { return 1024 * 1024 - fakeheap::internal.free; }
void notePeak() {
  heapPeak = std::max(heapPeak, heapNow + arenaBytes());
  arenaPeak = std::max(arenaPeak, arenaBytes());
}
}  // namespace

void* operator new(size_t n) {
  void* p = malloc(n);
  if (!p) throw std::bad_alloc();
  heapNow += malloc_usable_size(p);
  notePeak();
  return p;
}
void operator delete(void* p) noexcept {
  if (p) heapNow -= malloc_usable_size(p);
  free(p);
}
void operator delete(void* p, size_t) noexcept { operator delete(p); }

// What the reader's slow core pays for: words asked for their hyphenation points, text and spaces measured.
namespace {
size_t asked = 0, measured = 0, spaces = 0;
}
extern "C" {
std::vector<Hyphenator::BreakInfo>
__real__ZN10Hyphenator12breakOffsetsERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEb(const std::string&, bool);
std::vector<Hyphenator::BreakInfo>
__wrap__ZN10Hyphenator12breakOffsetsERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEb(const std::string& word,
                                                                                           bool fallback) {
  ++asked;
  return __real__ZN10Hyphenator12breakOffsetsERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEEb(word, fallback);
}
int __real__ZNK11GfxRenderer15getTextAdvanceXEiPKcN13EpdFontFamily5StyleEja(const GfxRenderer*, int, const char*,
                                                                              EpdFontFamily::Style, uint32_t, int8_t);
int __wrap__ZNK11GfxRenderer15getTextAdvanceXEiPKcN13EpdFontFamily5StyleEja(const GfxRenderer* r, int font, const char* text,
                                                                              EpdFontFamily::Style style, uint32_t next,
                                                                              int8_t spacing) {
  ++measured;
  return __real__ZNK11GfxRenderer15getTextAdvanceXEiPKcN13EpdFontFamily5StyleEja(r, font, text, style, next, spacing);
}
int __real__ZNK11GfxRenderer15getSpaceAdvanceEijjN13EpdFontFamily5StyleE(const GfxRenderer*, int, uint32_t, uint32_t,
                                                                          EpdFontFamily::Style);
int __wrap__ZNK11GfxRenderer15getSpaceAdvanceEijjN13EpdFontFamily5StyleE(const GfxRenderer* r, int font, uint32_t left,
                                                                          uint32_t right, EpdFontFamily::Style style) {
  ++spaces;
  return __real__ZNK11GfxRenderer15getSpaceAdvanceEijjN13EpdFontFamily5StyleE(r, font, left, right, style);
}
}

namespace {

enum FontId { F10 = 10, F12 = 12, F14 = 14, F16 = 16 };
constexpr size_t LINE_BY_LINE = 100000;  // a line limit: ParsedText then fills each line in turn, as before PLAN 264
constexpr size_t FLUSH_WORDS = 320;      // the parser lays out a longer paragraph in parts of about this size

EpdFont f10(&notosans_10_regular), f10b(&notosans_10_bold), f12(&notosans_12_regular), f14(&notosans_14_regular),
    f16(&notosans_16_regular);

using Paragraph = std::vector<std::string>;

struct Line {
  std::shared_ptr<TextBlock> block;
  bool last;
};

struct Totals {
  size_t lines = 0, judged = 0, loose = 0, veryLoose = 0, hyphens = 0, hyphenPairs = 0, overfull = 0, alone = 0;
  double sum = 0, squares = 0, worst = 0, seconds = 0, neighbours = 0;
  size_t peak = 0;
  double asked = 0, measured = 0, spaces = 0;  // per 100 words
  double askedPerLine = 0;
};

std::vector<Line> layOut(const GfxRenderer& r, int font, int width, const Paragraph& words, bool justify, size_t limit) {
  BlockStyle style;
  style.alignment = justify ? CssTextAlign::Justify : CssTextAlign::Left;
  style.textIndentDefined = true;
  style.textIndent = 20;
  ParsedText text(false, false, true, false, false, 0, style);
  std::vector<Line> lines;
  const auto take = [&](std::shared_ptr<TextBlock> block, uint32_t, uint32_t) { lines.push_back({block, false}); };
  uint32_t offset = 0;
  for (const auto& word : words) {
    text.addWord(word, EpdFontFamily::REGULAR, false, false, false, 0, offset, offset);
    offset += word.size() + 1;
    if (text.size() > FLUSH_WORDS) text.layoutAndExtractLines(r, font, width, take, false, limit);
  }
  text.layoutAndExtractLines(r, font, width, take, true, limit);
  if (!lines.empty()) lines.back().last = true;
  return lines;
}

int wordWidth(const GfxRenderer& r, int font, const TextBlock& block, uint16_t i) {
  return r.getTextAdvanceX(font, block.wordText(i), EpdFontFamily::REGULAR, 0, 0);
}

void judge(const GfxRenderer& r, int font, int width, const std::vector<Line>& lines, Totals& t) {
  const double space = r.getSpaceWidth(font, EpdFontFamily::REGULAR);
  bool hyphenBefore = false;
  double before = -1;
  for (const auto& line : lines) {
    const auto& block = *line.block;
    const uint16_t last = block.wordCount() - 1;
    ++t.lines;
    t.overfull += block.wordXpos(last) + wordWidth(r, font, block, last) > width;
    const bool hyphen = block.wordEndsWithInsertedHyphen(last);
    t.hyphens += hyphen;
    t.hyphenPairs += hyphen && hyphenBefore;
    hyphenBefore = hyphen;
    if (line.last) continue;
    t.alone += last == 0;
    int gaps = 0, room = 0;
    for (uint16_t i = 0; i < last; ++i) {
      if (!block.wordHasSpaceBefore(i + 1)) continue;
      room += block.wordXpos(i + 1) - block.wordXpos(i) - wordWidth(r, font, block, i);
      ++gaps;
    }
    if (!gaps) continue;
    const double gap = room / space / gaps;  // 1 = an ordinary space
    ++t.judged;
    t.sum += gap;
    t.squares += gap * gap;
    t.worst = std::max(t.worst, gap);
    t.loose += gap > 2;
    t.veryLoose += gap > 3;
    if (before >= 0) t.neighbours += std::fabs(gap - before);
    before = gap;
  }
}

void put32(std::vector<uint8_t>& v, uint32_t x) {
  for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s));
}
void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  put32(out, data.size());
  std::vector<uint8_t> body(type, type + 4);
  body.insert(body.end(), data.begin(), data.end());
  out.insert(out.end(), body.begin(), body.end());
  put32(out, crc32(0, body.data(), body.size()));
}
void writePng(const std::string& path, const GfxRenderer& r) {
  const int w = r.getScreenWidth(), h = r.getScreenHeight();
  std::vector<uint8_t> raw;
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < w; ++x) raw.push_back(r.isPixelBlack(x, y) ? 0x11 : 0xFF);
  }
  uLongf size = compressBound(raw.size());
  std::vector<uint8_t> z(size);
  compress2(z.data(), &size, raw.data(), raw.size(), 9);
  z.resize(size);
  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'}, head;
  put32(head, w);
  put32(head, h);
  for (const int b : {8, 0, 0, 0, 0}) head.push_back(b);
  chunk(png, "IHDR", head);
  chunk(png, "IDAT", z);
  chunk(png, "IEND", {});
  std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(png.data()), png.size());
}

bool germanPatterns(const char* tag, ExternalHyphenationPatterns& out) {
  if (strcmp(tag, "de")) return false;
  out.patterns = de_patterns;
  out.identity = 1;
  return true;
}

// What the layout arena takes at most and still holds while the lines are built, for a paragraph in one part.
void printArena(const GfxRenderer& r, const std::vector<Paragraph>& text, size_t count) {
  Paragraph words;
  while (words.size() < count)
    for (const auto& paragraph : text) words.insert(words.end(), paragraph.begin(), paragraph.end());
  words.resize(count);
  for (const int width : {340, 508}) {
    for (int how = 0; how < 2; ++how) {
      BlockStyle style;
      style.alignment = CssTextAlign::Justify;
      ParsedText paragraph(false, false, true, false, false, 0, style);
      for (const auto& word : words) paragraph.addWord(word, EpdFontFamily::REGULAR);
      const size_t before = arenaBytes();
      size_t held = 0;
      arenaPeak = 0;
      paragraph.layoutAndExtractLines(
          r, F14, width, [&](std::shared_ptr<TextBlock>, uint32_t, uint32_t) { held = std::max(held, arenaBytes()); },
          true, how ? SIZE_MAX : LINE_BY_LINE);
      printf("arena, %zu words at %d px, %s: peak %zu B, held while the lines are built %zu B\n", count, width,
             how ? "new" : "old", arenaPeak - before, held - before);
    }
  }
}

std::vector<Paragraph> readText(const std::string& path) {
  std::vector<Paragraph> text;
  std::ifstream in(path);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    Paragraph words;
    for (size_t at = 0; at < line.size();) {
      const size_t end = std::min(line.find(' ', at), line.size());
      if (end > at) words.push_back(line.substr(at, end - at));
      at = end + 1;
    }
    if (!words.empty()) text.push_back(std::move(words));
  }
  return text;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  fakeheap::reset(/*psram=*/false);  // as on the X3: the layout arena counts too
  FontDecompressor decompressor;
  if (!decompressor.init()) return 1;
  // Two X3 pages (528x792) side by side.
  HalDisplay display(1072, 792);
  GfxRenderer r(display);
  r.begin();
  FontCacheManager cache(r.getFontMap(), r.getSdCardFonts());
  cache.setFontDecompressor(&decompressor);
  r.setFontCacheManager(&cache);
  r.insertFont(F10, EpdFontFamily(&f10, &f10b));
  r.insertFont(F12, EpdFontFamily(&f12));
  r.insertFont(F14, EpdFontFamily(&f14));
  r.insertFont(F16, EpdFontFamily(&f16));
  r.setOrientation(GfxRenderer::LandscapeCounterClockwise);
  setExternalHyphenationLookup(germanPatterns);
  heapPeak = 0;

  printf("%-3s %-4s %-5s %-4s | lines  gap  sd    step  >2    >3    max  | hyph/100 pairs | over 1-word | us/word "
         "peak KB | per 100 words: asked measured spaces | asked per line\n",
         "", "font", "width", "how");
  for (const std::string language : {"en", "de", "vi"}) {
    Hyphenator::setPreferredLanguage(language);
    const auto text = readText(std::string(argv[1]) + "/" + language + ".txt");
    Totals sums[2];
    for (const int font : {F12, F14, F16}) {
      for (const int width : {340, 460, 508, 760}) {
        Totals both[2];
        // Taken in turns, the best of many: the machine does other work too.
        double best[2] = {1e9, 1e9};
        for (int round = 0; round < 60; ++round) {
          for (int how = 0; how < 2; ++how) {
            const auto start = std::chrono::steady_clock::now();
            for (const auto& words : text) layOut(r, font, width, words, true, how ? SIZE_MAX : LINE_BY_LINE);
            best[how] =
                std::min(best[how], std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
          }
        }
        size_t count = 0;
        for (const auto& words : text) count += words.size();
        for (int how = 0; how < 2; ++how) {
          auto& t = both[how];
          const size_t limit = how ? SIZE_MAX : LINE_BY_LINE;
          // Every paragraph begins at a few widths, so chance does not decide.
          for (int shift = 0; shift < 40; shift += 4)
            for (const auto& words : text)
              judge(r, font, width - shift, layOut(r, font, width - shift, words, true, limit), t);
          t.seconds = best[how] / count;
          const size_t base = heapNow;
          heapPeak = 0;
          Paragraph longest;
          for (const auto& words : text) longest.insert(longest.end(), words.begin(), words.end());
          asked = measured = spaces = 0;
          const size_t lines = layOut(r, font, width, longest, true, limit).size();
          t.askedPerLine = double(asked) / lines;
          t.peak = heapPeak - base;
          t.asked = 100.0 * asked / count, t.measured = 100.0 * measured / count, t.spaces = 100.0 * spaces / count;
        }
        for (int how = 0; how < 2; ++how) {
          const auto& t = both[how];
          const double mean = t.sum / t.judged;
          printf("%-3s %-4d %-5d %-4s | %5zu %5.2f %5.2f %5.2f %4.1f%% %4.1f%% %5.1f | %5.1f %6zu | %4zu %6zu | "
                 "%6.3f %6.1f | %4.0f %4.0f %4.0f | %4.2f\n",
                 language.c_str(), font, width, how ? "new" : "old", t.lines, mean,
                 std::sqrt(std::max(0.0, t.squares / t.judged - mean * mean)), t.neighbours / t.judged,
                 100.0 * t.loose / t.judged, 100.0 * t.veryLoose / t.judged, t.worst, 100.0 * t.hyphens / t.lines,
                 t.hyphenPairs, t.overfull, t.alone, t.seconds * 1e6, t.peak / 1024.0, t.asked,
                 t.measured, t.spaces, t.askedPerLine);
          auto& s = sums[how];
          s.lines += t.lines, s.judged += t.judged, s.loose += t.loose, s.veryLoose += t.veryLoose;
          s.hyphens += t.hyphens, s.hyphenPairs += t.hyphenPairs, s.overfull += t.overfull;
          s.alone += t.alone, s.sum += t.sum;
          s.squares += t.squares, s.worst = std::max(s.worst, t.worst), s.seconds += t.seconds;
          s.asked += t.asked, s.measured += t.measured, s.spaces += t.spaces;
          s.askedPerLine += t.askedPerLine;
          s.neighbours += t.neighbours, s.peak = std::max(s.peak, t.peak);
        }
        if (argc < 3 || (width != 508 && width != 340)) continue;
        r.clearScreen(0xFF);
        for (int how = 0; how < 2; ++how) {
          const int left = how * 544 + (528 - width) / 2, lineHeight = r.getLineHeight(font);
          r.drawText(F10, left, 4, how ? "paragraph" : "line by line", true, EpdFontFamily::BOLD);
          int y = 30;
          for (const auto& words : text)
            for (const auto& line : layOut(r, font, width, words, true, how ? SIZE_MAX : LINE_BY_LINE)) {
              if (y + lineHeight > 792) break;
              line.block->render(r, font, left, y);
              y += lineHeight;
            }
        }
        const std::string name = language + "-" + std::to_string(font) + "pt-" + std::to_string(width) + ".png";
        writePng(std::string(argv[2]) + "/" + name, r);
      }
    }
    for (int how = 0; how < 2; ++how) {
      const auto& s = sums[how];
      const double mean = s.sum / s.judged;
      printf("%-3s ALL        %-4s | %5zu %5.2f %5.2f %5.2f %4.1f%% %4.1f%% %5.1f | %5.1f %6zu | %4zu %6zu | "
             "%6.3f %6.1f | %4.0f %4.0f %4.0f | %4.2f\n",
             language.c_str(), how ? "new" : "old", s.lines, mean, std::sqrt(s.squares / s.judged - mean * mean),
             s.neighbours / s.judged, 100.0 * s.loose / s.judged, 100.0 * s.veryLoose / s.judged, s.worst,
             100.0 * s.hyphens / s.lines, s.hyphenPairs, s.overfull, s.alone, s.seconds / 12 * 1e6, s.peak / 1024.0,
             s.asked / 12, s.measured / 12, s.spaces / 12, s.askedPerLine / 12);
    }
    printArena(r, text, 350);
  }
  r.setFontCacheManager(nullptr);
  return 0;
}
