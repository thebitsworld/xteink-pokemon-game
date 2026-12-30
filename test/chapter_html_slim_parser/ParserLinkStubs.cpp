#include <BidiUtils.h>
#include <Epub/Page.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/converters/ImageDecoderFactory.h>
#include <Epub/converters/ImageDimsProbe.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <Epub/tables/CompactTableLayout.h>
#include <GfxRenderer.h>

#include <algorithm>

// Words divide at their hyphens only.
std::vector<Hyphenator::BreakInfo> Hyphenator::breakOffsets(const std::string& word, bool) {
  std::vector<BreakInfo> breaks;
  for (size_t at = word.find('-'); at != std::string::npos && at + 1 < word.size(); at = word.find('-', at + 1)) {
    breaks.push_back({at + 1, false});
  }
  return breaks;
}

namespace BidiUtils {
bool startsWithRtl(const char*, int) { return false; }
int detectParagraphLevel(const char*, int fallbackLevel, int) { return fallbackLevel; }
bool computeVisualWordOrder(const std::vector<std::string>& words, bool, std::vector<uint16_t>& order) {
  order.resize(words.size());
  for (size_t index = 0; index < words.size(); ++index) order[index] = static_cast<uint16_t>(index);
  return true;
}
}  // namespace BidiUtils

TextBlock::TextBlock(const std::vector<std::string>& words, const std::vector<int16_t>& wordXpos,
                     const std::vector<EpdFontFamily::Style>& wordStyles, const std::vector<uint8_t>&,
                     const std::vector<uint16_t>&, const std::vector<uint16_t>&, const std::vector<uint8_t>& wordFlags,
                     const std::vector<bool>&, const BlockStyle& blockStyle, std::vector<std::string> rubyTexts,
                     const std::vector<uint8_t>& wordSizes, const char*, int8_t characterSpacing,
                     const std::vector<uint32_t>& fontFamilies, const std::vector<SourceRange>& sourceRanges)
    : blockStyle(blockStyle),
      characterSpacing(characterSpacing),
      numWords(static_cast<uint16_t>(words.size())),
      rubyTexts(std::move(rubyTexts)) {
  if (!fontFamilies.empty()) {
    wordFamilies = std::make_unique<uint32_t[]>(fontFamilies.size());
    std::copy(fontFamilies.begin(), fontFamilies.end(), wordFamilies.get());
  }
  if (wordXpos.empty()) return;
  const size_t sourceBytes = sourceRanges.size() * sizeof(SourceRange);
  // Offsets and text go last, the offsets on an even byte.
  const size_t stylesStart = sourceBytes + wordXpos.size() * sizeof(int16_t) + wordFlags.size() + wordSizes.size();
  size_t textStart = stylesStart + words.size();
  textStart += textStart % 2;
  size_t chars = 0;
  for (const auto& word : words) chars += word.size() + 1;
  arena = std::make_unique<uint8_t[]>(textStart + words.size() * sizeof(uint16_t) + chars);
  auto* offsets = reinterpret_cast<uint16_t*>(arena.get() + textStart);
  auto* text = reinterpret_cast<char*>(offsets + words.size());
  textBytes = static_cast<uint16_t>(chars);
  textOffArr = offsets;
  textArr = text;
  for (size_t i = 0, at = 0; i < words.size(); at += words[i++].size() + 1) {
    offsets[i] = static_cast<uint16_t>(at);
    std::memcpy(text + at, words[i].c_str(), words[i].size() + 1);
  }
  for (size_t i = 0; i < words.size(); ++i) {
    arena[stylesStart + i] = i < wordStyles.size() ? static_cast<uint8_t>(wordStyles[i]) : 0;
  }
  stylesArr = arena.get() + stylesStart;
  if (sourceBytes) {
    sourceRangesArr = reinterpret_cast<const SourceRange*>(arena.get());
    std::memcpy(arena.get(), sourceRanges.data(), sourceBytes);
    sourceRangesPresent = true;
  }
  auto* positions = reinterpret_cast<int16_t*>(arena.get() + sourceBytes);
  std::copy(wordXpos.begin(), wordXpos.end(), positions);
  xposArr = positions;
  if (!wordSizes.empty()) {
    auto* sizes = arena.get() + sourceBytes + wordXpos.size() * sizeof(int16_t) + wordFlags.size();
    std::copy(wordSizes.begin(), wordSizes.end(), sizes);
    wordSizesArr = sizes;
    wordSizesPresent = true;
  }
  if (!wordFlags.empty()) {
    auto* flags = arena.get() + sourceBytes + wordXpos.size() * sizeof(int16_t);
    std::copy(wordFlags.begin(), wordFlags.end(), flags);
    wordFlagsArr = flags;
    wordFlagsPresent = true;
  }
}
bool TextBlock::hasRuby() const { return false; }

bool ImageDecoderFactory::isFormatSupported(const std::string& path) { return path.ends_with(".jpg"); }
namespace {
class FixtureImageDecoder final : public ImageToFramebufferDecoder {
 public:
  bool decodeToFramebuffer(const std::string&, GfxRenderer&, const RenderConfig&) override { return false; }
  bool getDimensions(const std::string&, ImageDimensions& dims) const override {
    GfxRenderer::fileProbeHadLoan = GfxRenderer::loanActive;
    dims = {800, 200};
    return true;
  }
  const char* getFormatName() const override { return "JPEG"; }
};
}  // namespace
bool ImageDecoderFactory::supportsMemorySource(const std::string&) { return false; }
ImageToFramebufferDecoder* ImageDecoderFactory::getDecoder(const std::string&) {
  static FixtureImageDecoder decoder;
  return &decoder;
}

ImageBlock::ImageBlock(std::string imagePath, std::string sourcePath, const int16_t width, const int16_t height)
    : imagePath(std::move(imagePath)), sourcePath(std::move(sourcePath)), width(width), height(height) {}

void PageImage::render(GfxRenderer&, int, int, int, bool) {}
void PageImage::renderPlaceholder(GfxRenderer&, int, int, bool) const {}
bool PageImage::serialize(Print&) { return false; }

CompactTableLayout::CompactTableLayout(GfxRenderer& renderer, int, uint16_t, uint16_t, uint16_t, uint8_t,
                                       BlockStyle tableStyle, int8_t characterSpacing)
    : renderer_(renderer), tableStyle_(tableStyle), characterSpacing_(characterSpacing) {}
bool CompactTableLayout::beginRow() { return true; }
bool CompactTableLayout::beginCell(bool, uint8_t, uint32_t, const BlockStyle&) { return true; }
bool CompactTableLayout::appendWord(std::string_view, EpdFontFamily::Style, bool, bool, uint8_t, uint32_t, bool, bool) {
  return true;
}
bool CompactTableLayout::endCell(const std::vector<std::pair<int, FootnoteEntry>>&) { return true; }
CompactTableLayout::RowResult CompactTableLayout::finishRow(TableFragmentRow&, std::vector<std::shared_ptr<TextBlock>>&,
                                                            std::vector<FootnoteEntry>&, uint32_t&) {
  return RowResult::Ok;
}

void PageLine::render(GfxRenderer&, int, int, int, bool) {}
bool PageLine::serialize(Print&) { return false; }
void PageHorizontalRule::render(GfxRenderer&, int, int, int, bool) {}
bool PageHorizontalRule::serialize(Print&) { return false; }
void PageTableFragment::render(GfxRenderer&, int, int, int, bool) {}
bool PageTableFragment::serialize(Print&) { return false; }

PageDropCap::PageDropCap(uint8_t size, uint16_t scale, EpdFontFamily::Style style, const char* source, int16_t x,
                         int16_t y, uint32_t family)
    : PageElement(x, y), fontSize(size), fontFamily(family), scale256(scale), style(style) {
  std::strncpy(text, source, MAX_TEXT_BYTES);
}
void PageDropCap::render(GfxRenderer&, int, int, int, bool) {}
bool PageDropCap::serialize(Print&) { return false; }
void PageBorderBox::render(GfxRenderer&, int, int, int, bool) {}
bool PageBorderBox::serialize(Print&) { return false; }

int TextBlock::resolvedFontId(const GfxRenderer& r, int font) const {
  return r.getFontIdForSize(font, blockStyle.fontSize);
}
int TextBlock::wordFontId(const GfxRenderer& r, int font, uint16_t i) const {
  return r.resolveBookFont(resolvedFontId(r, font), wordFamilies ? wordFamilies[i] : 0, wordFontSize(i));
}
int TextBlock::maxAscender(const GfxRenderer& r, int font) const {
  int result = r.getFontAscenderSize(resolvedFontId(r, font));
  for (uint16_t i = 0; i < numWords; ++i) result = std::max(result, r.getFontAscenderSize(wordFontId(r, font, i)));
  return result;
}
RuledLineLayout::Ink TextBlock::measureInk(const GfxRenderer& r, int font) const {
  const auto bounds = r.getTextVerticalBounds(font, "");
  return {bounds.top, bounds.bottom};
}
RuledLineLayout TextBlock::ruledLayout(const GfxRenderer& r, int font, int requested) const {
  return RuledLineLayout::center(r, font, requested, {0, r.getFontAscenderSize(font)});
}
int TextBlock::maxLineHeight(const GfxRenderer& r, int font) const {
  int result = r.getLineHeight(resolvedFontId(r, font));
  for (uint16_t i = 0; i < numWords; ++i) result = std::max(result, r.getLineHeight(wordFontId(r, font, i)));
  return result;
}
