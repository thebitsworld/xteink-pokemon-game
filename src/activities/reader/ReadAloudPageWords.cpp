#include "ReadAloudPageWords.h"

#if CROSSINK_TTS

#include <Epub/blocks/TextBlock.h>

#include <algorithm>
#include <iterator>
#include <string>

namespace readaloud {
namespace {

bool known(const uint32_t offset) { return offset != UNKNOWN_OFFSET; }

bool hasEmSpacePrefix(const char* text) {
  return text && static_cast<unsigned char>(text[0]) == 0xE2 && static_cast<unsigned char>(text[1]) == 0x80 &&
         static_cast<unsigned char>(text[2]) == 0x83;
}

bool hasVisibleText(const char* text) {
  for (const char* p = text + (hasEmSpacePrefix(text) ? 3 : 0); *p; ++p) {
    if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') return true;
  }
  return false;
}

// Bullets the parser adds in front of a list item that has no text of its own.
bool isBullet(const std::string& text) {
  static constexpr const char* BULLETS[] = {"\xE2\x80\xA2", "\xE2\x97\xA6", "\xE2\x96\xAA", "\xE2\x80\xA3"};
  return std::any_of(std::begin(BULLETS), std::end(BULLETS), [&text](const char* bullet) { return text == bullet; });
}

// "12", "[12]", "(3)", "*": what a footnote reference looks like when it is not a superscript.
bool isNoteLabel(const std::string& text) {
  size_t begin = 0;
  size_t end = text.size();
  while (begin < end && (text[begin] == '[' || text[begin] == '(')) ++begin;
  while (end > begin && (text[end - 1] == ']' || text[end - 1] == ')')) --end;
  if (begin == end) return false;
  const std::string core = text.substr(begin, end - begin);
  if (core == "*" || core == "\xE2\x80\xA0" || core == "\xE2\x80\xA1") return true;  // * dagger double-dagger
  if (core.size() > 3) return false;
  return std::all_of(core.begin(), core.end(), [](const char c) { return c >= '0' && c <= '9'; });
}

struct LineCollector {
  std::vector<Word>* out = nullptr;
  bool havePrevious = false;
  // The previous line that had words.
  int previousY = 0;
  int previousLineHeight = 0;
  int previousFirstX = 0;
  BlockStyle previousStyle;
  uint32_t previousEnd = UNKNOWN_OFFSET;
  bool previousHyphen = false;
};

bool sameBlockLook(const BlockStyle& a, const BlockStyle& b) {
  return a.fontSize == b.fontSize && a.fontScale == b.fontScale && a.alignment == b.alignment &&
         a.leftInset() == b.leftInset() && a.rightInset() == b.rightInset() && a.isRtl == b.isRtl;
}

// The first word of a line that is not the first on the page.
bool startsParagraph(const LineCollector& c, const PageTextLine& line, const BlockStyle& style, const int firstX,
                     const Word& word) {
  if (!sameBlockLook(style, c.previousStyle)) return true;
  // A margin or a blank line above it.
  if (c.previousLineHeight > 0 && line.yPos - c.previousY > c.previousLineHeight * 3 / 2) return true;
  // Two blocks meet with nothing between them in the source; within a block the line before would end in a space,
  // or in the hyphen of a split word.
  if (known(word.start) && word.start == c.previousEnd && !c.previousHyphen) return true;
  // A first-line indent.
  const bool leftAligned = style.alignment == CssTextAlign::Justify || style.alignment == CssTextAlign::Left;
  return leftAligned && !style.isRtl && style.textIndent > 0 && firstX > c.previousFirstX + 1;
}

bool collectLine(const PageTextLine& line, void* context) {
  auto& c = *static_cast<LineCollector*>(context);
  if (!line.block || !line.block->valid()) return true;
  const TextBlock& block = *line.block;
  const BlockStyle& style = block.getBlockStyle();
  bool firstOnLine = true;
  int firstX = 0;
  for (uint16_t i = 0; i < block.wordCount(); ++i) {
    if (block.wordHidden(i)) continue;
    const char* text = block.wordText(i);  // the first word keeps its drop-cap letter
    if (!hasVisibleText(text)) continue;
    Word word;
    word.text = text;
    const auto range = block.wordSourceRange(i);
    if (range.known()) {
      word.start = range.start;
      word.end = range.end;
    }
    if (hasEmSpacePrefix(text)) word.flags |= PARAGRAPH_START;
    if (block.wordEndsWithInsertedHyphen(i)) word.flags |= DISC_HYPHEN;
    if (block.wordStyle(i) & EpdFontFamily::SUP) word.flags |= PAGE_SUPERSCRIPT;
    if (block.wordLinkId(i) != 0) word.flags |= PAGE_IN_LINK;
    if (firstOnLine) {
      firstOnLine = false;
      firstX = block.wordXpos(i);
      if (c.havePrevious && startsParagraph(c, line, style, firstX, word)) word.flags |= PARAGRAPH_START;
    }
    c.previousEnd = word.end;
    c.previousHyphen = (word.flags & DISC_HYPHEN) != 0;
    c.out->push_back(std::move(word));
  }
  if (!firstOnLine) {
    c.havePrevious = true;
    c.previousY = line.yPos;
    c.previousLineHeight = style.lineHeight;
    c.previousFirstX = firstX;
    c.previousStyle = style;
  }
  return true;
}

}  // namespace

void orderPageWords(std::vector<Word>& words, const size_t first) {
  const auto begin = words.begin() + static_cast<std::ptrdiff_t>(first);
  const size_t n = words.size() - first;
  if (n == 0) return;
  Word* w = words.data() + first;

  // Source order. With an unknown start the order is not known, so the page is left as it is.
  const bool sortable = std::none_of(begin, words.end(), [](const Word& word) { return !known(word.start); });
  if (sortable) {
    std::stable_sort(begin, words.end(), [](const Word& a, const Word& b) { return a.start < b.start; });
  }

  // Words that share a start offset are synthetic: a list marker shares it with the first word of its item, and the
  // words of "[Image: alt]" all share one, which is also the start of the text after the image. In a group the last
  // word is the real one, except in an image group, where the alt text ends at the word with the closing bracket.
  for (size_t i = 0; i < n;) {
    size_t j = i + 1;
    while (j < n && known(w[i].start) && w[j].start == w[i].start) ++j;
    if (j - i >= 2) {
      size_t skipEnd = j - 1;
      if (w[i].text.compare(0, 7, "[Image:") == 0) {
        skipEnd = i + 1;
        while (skipEnd < j && w[skipEnd - 1].text.back() != ']') ++skipEnd;
      }
      for (size_t k = i; k < skipEnd; ++k) w[k].flags |= SKIP;
    } else if (isBullet(w[i].text)) {
      w[i].flags |= SKIP;
    }
    i = j;
  }

  // Footnote references: a superscript inside a link, or a bracketed or numeric link glued to the word before it.
  for (size_t i = 0; i < n; ++i) {
    if (!(w[i].flags & PAGE_IN_LINK)) continue;
    const bool glued = i > 0 && known(w[i].start) && w[i - 1].end == w[i].start;
    if ((w[i].flags & PAGE_SUPERSCRIPT) || (glued && isNoteLabel(w[i].text))) w[i].flags |= SKIP;
  }

  bool carryParagraph = false;
  for (size_t i = 0; i < n; ++i) {
    if (w[i].flags & SKIP) {
      carryParagraph = carryParagraph || (w[i].flags & PARAGRAPH_START);
    } else if (carryParagraph) {
      w[i].flags |= PARAGRAPH_START;
      carryParagraph = false;
    }
    w[i].flags &= static_cast<uint8_t>(~(PAGE_SUPERSCRIPT | PAGE_IN_LINK));
  }
}

void collectPageWords(const Page& page, std::vector<Word>& out) {
  const size_t first = out.size();
  LineCollector collector;
  collector.out = &out;
  page.forEachTextLine(&collectLine, &collector);
  orderPageWords(out, first);
}

}  // namespace readaloud

#endif
