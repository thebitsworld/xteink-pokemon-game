// Hashes of drawn text over fonts, styles, languages, spacing, planes and orientations, one line a case: the same list
// before and after a change to the text drawing means the same pixels, widths and ink bounds. On the host only.
//   pixels [font.cpfont...]   card fonts to add, each drawn cold (glyphs on demand), prewarmed, and as a menu font
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <SdCardFont.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_regular.h>
#include <builtinFonts/ui_symbols_10.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace {
constexpr const char* TEXTS[] = {
    "AVATAR Toffee, ffi fl fjord “Ty.” (Yo) 0123",
    "Đường về nhà ngắn ngủi, trời ửng hồng; ỷ lại",
    "Straße „Größe“ — Übermaß, Çà øre ñ żółć",
    "e\u0301 a\u0323\u0302 o\u031b\u0309 x\u0300\u0327 ffi\u0301",                   // combining marks
    "中文 \u2603 Привет \U0001F600 \uFFFD end",                                      // missing glyphs
    "Γ ε ω Ωμέγα █ ▄ ▌ ■ \u2015 \u02BB\u2010\u2011\u2212",                          // drawn by hand, aliases
    "a\u00a0b\u2003c\u2009d\u200be\u1680f\u3000g\ufe0fh\u200d\ti",                 // spaces, selectors
    "שָׁלוֹם abc مرحبا لا (12)",
    "\u23FB \u2640\u2642 \u2605 AB fi",
};
uint32_t mix(uint32_t h, const void* data, const size_t size) {
  for (size_t i = 0; i < size; ++i) h = (h ^ static_cast<const uint8_t*>(data)[i]) * 16777619u;
  return h;
}
}  // namespace

int main(int argc, char** argv) {
  fakeheap::reset(false);
  HalDisplay display(792, 528);
  GfxRenderer renderer(display);
  renderer.begin();
  FontDecompressor decompressor;
  decompressor.init();
  FontCacheManager fonts(renderer.getFontMap(), renderer.getSdCardFonts());
  fonts.setFontDecompressor(&decompressor);
  renderer.setFontCacheManager(&fonts);
  EpdFont r10(&notosans_10_regular), r12(&notosans_12_regular), b12(&notosans_12_bold), r16(&notosans_16_regular),
      b16(&notosans_16_bold), symbols(&ui_symbols_10);
  struct Entry {
    std::string name;
    int font;
    bool prewarm;
  };
  std::vector<Entry> entries;
  int next = 100;
  const auto add = [&](const std::string& name, const EpdFontFamily& family, const bool prewarm) {
    renderer.insertFont(++next, family);
    entries.push_back({name, next, prewarm});
    return next;
  };
  add("noto12", EpdFontFamily(&r12, &b12), true);
  add("noto12cold", EpdFontFamily(&r12, &b12), false);
  const int sized = add("noto16", EpdFontFamily(&r16, &b16).withSize(7, 16), true);
  entries.push_back({"noto16to27", renderer.getFontIdForSize(sized, 27), true});  // enlarged bitmaps
  add("symbols", EpdFontFamily(&symbols), false);
  add("fallback", EpdFontFamily(&symbols, nullptr, nullptr, nullptr, &r12), false);
  add("filename", EpdFontFamily(&symbols).withFallbackFonts(&r12, &b12), false);
  add("language", EpdFontFamily(&r10, &symbols).withLanguageFonts(&r16, &b16), false);
  add("menu", EpdFontFamily(&r12, &b12).withUiFonts(&symbols, &b16), false);
  std::vector<std::unique_ptr<SdCardFont>> cards;
  for (int i = 1; i < argc; ++i) {
    std::ifstream file(argv[i], std::ios::binary);
    const std::string path = "font" + std::to_string(i) + ".cpfont";
    Storage.put(path, std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {}));
    for (const bool prewarm : {false, true}) {
      auto card = std::make_unique<SdCardFont>();
      if (!card->load(path.c_str())) return 2;
      const EpdFontFamily family(card->getEpdFont(0), card->getEpdFont(1), card->getEpdFont(2), card->getEpdFont(3));
      const auto name = "card" + std::to_string(i);
      renderer.registerSdCardFont(add(name + (prewarm ? "" : "cold"), family, prewarm), card.get());
      if (!prewarm) {
        // As a book's font without the letters another font lends, and as the font of the menus.
        add(name + "+noto", family.withLanguageFonts(&r12).withFallbackFonts(&r16, &b16), false);
        add(name + "menu", EpdFontFamily(&r12, &b12).withUiFonts(card->getEpdFont(0), card->getEpdFont(1)), false);
      }
      cards.push_back(std::move(card));
    }
  }

  constexpr int STYLES[] = {EpdFontFamily::REGULAR,
                            EpdFontFamily::BOLD,
                            EpdFontFamily::ITALIC,
                            EpdFontFamily::BOLD_ITALIC,
                            EpdFontFamily::SUP,
                            EpdFontFamily::SUB | EpdFontFamily::BOLD,
                            EpdFontFamily::SMALL_CAPS,
                            EpdFontFamily::SMALL_CAPS | EpdFontFamily::ITALIC};
  const size_t stride = renderer.getDisplayWidthBytes();
  std::vector<uint8_t> strip(stride * 200);
  for (const Entry& entry : entries) {
    for (const int bits : STYLES) {
      const auto style = static_cast<EpdFontFamily::Style>(bits);
      uint32_t hash = 2166136261u;
      size_t ink = 0;
      for (const int8_t spacing : {0, 3, -2}) {
        const auto draw = [&] {
          int y = -7;
          for (const char* text : TEXTS) {
            renderer.drawText(entry.font, 5, y, text, true, style, BidiUtils::BidiBaseDir::AUTO, spacing);
            y += 47;
          }
          if (spacing == 0)
            for (int i = 0; i < 9; ++i) renderer.drawTextRotated90CW(entry.font, i * 50, 500, TEXTS[i], true, style);
        };
        decompressor.clearCache();
        for (const auto& card : cards) card->clearCache();
        for (const char* text : TEXTS) {
          const int width = renderer.getTextWidth(entry.font, text, style, BidiUtils::BidiBaseDir::AUTO, spacing);
          const int advance = renderer.getTextAdvanceX(entry.font, text, style, 'V', spacing);
          const auto bounds = renderer.getTextVerticalBounds(entry.font, text, style, BidiUtils::BidiBaseDir::AUTO, spacing);
          const int values[] = {width, advance, bounds.top, bounds.bottom};
          hash = mix(hash, values, sizeof values);
        }
        std::optional<FontCacheManager::PrewarmScope> scope;
        if (entry.prewarm) {
          scope.emplace(fonts, FontCacheManager::PreparationPolicy::Normal);
          draw();
          scope->endScanAndPrewarm();
        }
        for (int orientation = 0; orientation < 4; ++orientation) {
          renderer.setOrientation(static_cast<GfxRenderer::Orientation>(orientation));
          for (const uint8_t darkness : {0, 4}) {
            const GfxRenderer::TextDarknessScope dark(renderer, darkness);
            renderer.setRenderMode(GfxRenderer::BW);
            renderer.clearScreen();
            draw();
            hash = mix(hash, renderer.getFrameBuffer(), stride * renderer.getDisplayHeight());
            for (size_t i = 0; i < stride * renderer.getDisplayHeight(); ++i) ink += renderer.getFrameBuffer()[i] != 0xff;
            for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
              renderer.setRenderMode(mode);
              for (const int top : {0, 200}) {
                renderer.beginStripTarget(strip.data(), top, 200);
                renderer.clearScreen(0x00);
                draw();
                renderer.endStripTarget();
                hash = mix(hash, strip.data(), strip.size());
              }
            }
            renderer.setRenderMode(GfxRenderer::BW);
          }
        }
        renderer.setOrientation(GfxRenderer::Portrait);
      }
      printf("%-14s style %2d ink %7u hash %08x\n", entry.name.c_str(), bits, (unsigned)ink, (unsigned)hash);
    }
  }
  renderer.setFontCacheManager(nullptr);
  return 0;
}
