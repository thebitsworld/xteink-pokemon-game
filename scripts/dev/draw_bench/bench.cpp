// The drawing of text pages as the X3 / X4 do it: measuring the words, the font prewarm, the black and white pass, the
// two gray planes in strips of 80 rows. Runs the real renderer, text blocks and fonts on memory planes. Built for the
// host and for the ESP32-C3 (rv32sim.cpp runs that one and counts instructions and cycles); see run.sh.
#include <Epub/blocks/TextBlock.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <SdCardFont.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_regular.h>

#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#ifdef __riscv
extern "C" int simMark(int op, const char* name);  // op 1: start counting, 0: stop and print
extern "C" int simPrint(const char* format, ...);
#define printf simPrint
#else
#include <chrono>
static std::chrono::steady_clock::time_point started;
static int simMark(int op, const char* name) {
  const auto now = std::chrono::steady_clock::now();
  if (op) {
    started = now;
  } else {
    printf("%s host_us=%.0f\n", name, std::chrono::duration<double, std::micro>(now - started).count());
  }
  return 0;
}
#endif

namespace {
constexpr const char* LATIN =
    "The lamps along the harbour had been lit an hour before the ferry came in, and the wind that carried the smell of "
    "tar and wet rope up the hill now carried voices too. Nobody on the quay expected a stranger. When the last of the "
    "carts had rolled away, a tall woman in a grey travelling coat stood alone beside two trunks, reading the names "
    "above the shops as though one of them might answer her. \"You will want the inn,\" said the boy who swept the "
    "steps, \"but it is full, it is always full in October.\" She smiled, gave him a coin, and asked instead for the "
    "house with the green door. He knew it, of course; everyone did. It had been empty for eleven years. ";
constexpr const char* VIETNAMESE =
    "Đèn dọc bến cảng đã được thắp từ một giờ trước khi chuyến phà cập bến, và cơn gió mang mùi hắc ín với dây thừng ướt "
    "lên đồi giờ đây mang theo cả tiếng người. Không ai trên bến chờ một người lạ. Khi chiếc xe cuối cùng đã lăn bánh, "
    "một người phụ nữ cao lớn mặc áo khoác xám đứng một mình bên hai chiếc rương, đọc tên những cửa hiệu như thể một "
    "trong số đó sẽ trả lời bà. “Bà nên tới quán trọ,” cậu bé quét bậc thềm nói, “nhưng quán đầy rồi, tháng Mười lúc nào "
    "cũng đầy.” Bà mỉm cười, cho cậu một đồng xu, rồi hỏi đường tới ngôi nhà có cánh cửa xanh. Dĩ nhiên cậu biết; ai "
    "cũng biết. Ngôi nhà ấy đã bỏ trống mười một năm nay. ";
constexpr const char* GERMAN =
    "Die Laternen am Hafen brannten schon seit einer Stunde, als die Fähre endlich anlegte, und der Wind, der den Geruch "
    "von Teer und nassen Tauen den Hügel hinauftrug, brachte nun auch Stimmen mit. Niemand am Kai erwartete einen "
    "Fremden. Als der letzte Karren über das Straßenpflaster gerollt war, stand eine große Frau im grauen Reisemantel "
    "allein neben zwei Koffern und las die Namen über den Geschäften, als könnte einer davon ihr antworten. „Sie wollen "
    "gewiss ins Gasthaus“, sagte der Junge, der die Stufen fegte, „aber es ist voll, im Oktober ist es immer voll.“ Sie "
    "lächelte, gab ihm eine Münze und fragte stattdessen nach dem Haus mit der grünen Tür. ";

using Lines = std::vector<std::pair<int, std::unique_ptr<TextBlock>>>;
struct Face {
  int font;
  EpdFontFamily::Style style;
};
// The face of a line on the page with six of them: headings, a caption and a note between body text.
Face faceOf(const size_t line, const int font, const bool sixFaces) {
  if (sixFaces && line == 0) return {16, EpdFontFamily::BOLD};
  if (sixFaces && line == 5) return {14, EpdFontFamily::BOLD};
  if (sixFaces && line == 9) return {12, EpdFontFamily::BOLD};
  if (sixFaces && line == 10) return {12, EpdFontFamily::REGULAR};
  if (sixFaces && line == 16) return {10, EpdFontFamily::REGULAR};
  return {font, EpdFontFamily::REGULAR};
}

Lines layOut(GfxRenderer& renderer, const int font, const char* text, const int margin, const int bottom,
             const bool sixFaces) {
  const int width = renderer.getScreenWidth() - 2 * margin;
  const int lineHeight = renderer.getLineHeight(font) * 11 / 10;
  const int space = renderer.getTextAdvanceX(font, " ", EpdFontFamily::REGULAR);
  Lines lines;
  std::vector<std::string> words;
  std::vector<int> widths;
  int used = 0;
  int y = margin;
  const char* p = text;
  while (y + lineHeight <= bottom) {
    if (!*p) p = text;
    const char* end = p;
    while (*end && *end != ' ') ++end;
    std::string word(p, end);
    p = *end ? end + 1 : end;
    const int advance = renderer.getTextAdvanceX(font, word.c_str(), EpdFontFamily::REGULAR);
    if (!words.empty() && used + space + advance > width) {
      std::vector<int16_t> xs;
      const int gaps = std::max<int>(1, words.size() - 1);
      const int extra = width - used;
      int x = 0;
      for (size_t i = 0; i < words.size(); ++i) {
        xs.push_back(x + extra * static_cast<int>(i) / gaps);
        x += widths[i] + space;
      }
      const std::vector<EpdFontFamily::Style> styles(words.size(), faceOf(lines.size(), font, sixFaces).style);
      lines.emplace_back(y, new TextBlock(words, xs, styles, {}, {}, {}, {}, {}));
      y += lineHeight;
      words.clear();
      widths.clear();
      used = 0;
    }
    used += advance + (words.empty() ? 0 : space);
    words.push_back(word);
    widths.push_back(advance);
  }
  return lines;
}

// A card font with the same letters as a built-in one, in the .cpfont format.
std::vector<uint8_t> cardFont(const EpdFontData& data, FontDecompressor& decompressor) {
  std::vector<uint8_t> bytes(64), pixels;
  uint32_t glyphCount = 0;
  for (uint32_t i = 0; i < data.intervalCount; ++i)
    glyphCount = std::max<uint32_t>(glyphCount, data.intervals[i].offset + data.intervals[i].last - data.intervals[i].first + 1);
  const auto append = [&bytes](const auto& value) {
    const auto* p = reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(value));
  };
  memcpy(bytes.data(), "CPFONT\0\0", 8);
  const auto put16 = [&](int o, uint16_t v) { memcpy(bytes.data() + o, &v, 2); };
  const auto put32 = [&](int o, uint32_t v) { memcpy(bytes.data() + o, &v, 4); };
  put16(8, CPFONT_VERSION);
  put16(10, 1);
  bytes[12] = 1;
  put32(36, data.intervalCount);
  put32(40, glyphCount);
  bytes[44] = data.advanceY;
  put16(45, data.ascender);
  put16(47, static_cast<uint16_t>(data.descender));
  put32(56, 64);
  for (uint32_t i = 0; i < data.intervalCount; ++i) append(data.intervals[i]);
  for (uint32_t i = 0; i < glyphCount; ++i) {
    EpdGlyph glyph = data.glyph[i];
    const int size = (glyph.width * glyph.height + 3) / 4;
    const uint8_t* bitmap = size ? decompressor.getBitmap(&data, &data.glyph[i], i) : nullptr;
    glyph.dataOffset = pixels.size();
    glyph.dataLength = bitmap ? size : 0;
    if (bitmap) pixels.insert(pixels.end(), bitmap, bitmap + size);
    append(glyph);
  }
  bytes.insert(bytes.end(), pixels.begin(), pixels.end());
  return bytes;
}

uint32_t hashOf(const std::vector<uint8_t>& bytes) {
  uint32_t h = 2166136261u;
  for (const uint8_t b : bytes) h = (h ^ b) * 16777619u;
  return h;
}

struct Case {
  const char* name;
  int font;
  const char* text;
  int margin;
  int part;  // percent of the page filled with text (the rest a picture)
  GfxRenderer::Orientation orientation;
  bool prewarm;
  bool sixFaces = false;  // more faces than the four page slots of FontDecompressor
};
}  // namespace

int main() {
  fakeheap::reset(false);
  HalDisplay display(792, 528);
  GfxRenderer renderer(display);
  renderer.begin();
  EpdFont f10(&notosans_10_regular), f12(&notosans_12_regular), b12(&notosans_12_bold), f14(&notosans_14_regular),
      b14(&notosans_14_bold), f16(&notosans_16_regular), b16(&notosans_16_bold);
  renderer.insertFont(10, EpdFontFamily(&f10));
  renderer.insertFont(12, EpdFontFamily(&f12, &b12));
  renderer.insertFont(14, EpdFontFamily(&f14, &b14));
  renderer.insertFont(16, EpdFontFamily(&f16, &b16));
  FontDecompressor decompressor;
  decompressor.init();
  FontCacheManager fonts(renderer.getFontMap(), renderer.getSdCardFonts());
  fonts.setFontDecompressor(&decompressor);
  renderer.setFontCacheManager(&fonts);
  SdCardFont card;
  Storage.put("card.cpfont", cardFont(notosans_14_regular, decompressor));
  if (!card.load("card.cpfont")) return 2;
  renderer.insertFont(1, EpdFontFamily(card.getEpdFont()));
  renderer.registerSdCardFont(1, &card);

  constexpr auto P = GfxRenderer::Portrait;
  constexpr auto L = GfxRenderer::LandscapeCounterClockwise;
  const Case cases[] = {
      {"latin14", 14, LATIN, 20, 100, P, true},      {"german14", 14, GERMAN, 20, 100, P, true},
      {"viet14", 14, VIETNAMESE, 20, 100, P, true},
      {"viet12", 12, VIETNAMESE, 20, 100, P, true},  {"dense10", 10, LATIN, 6, 100, P, true},
      {"latin16", 16, LATIN, 20, 100, P, true},      {"half14+img", 14, LATIN, 20, 50, P, true},
      {"card14", 1, VIETNAMESE, 20, 100, P, true},   {"landscape14", 14, LATIN, 20, 100, L, true},
      {"sixfaces", 14, LATIN, 20, 100, P, true, true},
      {"viet14cold", 14, VIETNAMESE, 20, 100, P, false},
  };
  for (const Case& c : cases) {
    renderer.setOrientation(c.orientation);
    if (c.font == 1) card.buildAdvanceTable(c.text, 0x01);
    const Lines lines = layOut(renderer, c.font, c.text, c.margin, (renderer.getScreenHeight() - c.margin) * c.part / 100,
                               c.sixFaces);
    size_t glyphs = 0;
    for (const auto& [y, line] : lines)
      for (int i = 0; i < line->wordCount(); ++i)
        for (const char* p = line->wordText(i); *p; ++p) glyphs += (*p & 0xC0) != 0x80;
    printf("== %s: lines %u, characters %u\n", c.name, (unsigned)lines.size(), (unsigned)glyphs);
    const auto draw = [&] {
      for (size_t i = 0; i < lines.size(); ++i)
        lines[i].second->render(renderer, faceOf(i, c.font, c.sixFaces).font, c.margin, lines[i].first, true);
    };
    simMark(1, "measure");
    for (const auto& [y, line] : lines)
      for (int i = 0; i < line->wordCount(); ++i)
        renderer.getTextAdvanceX(c.font, line->wordText(i), EpdFontFamily::REGULAR);
    simMark(0, "measure");
    decompressor.clearCache();
    simMark(1, "prewarm");
    std::optional<FontCacheManager::PrewarmScope> scope;
    if (c.prewarm) {
      scope.emplace(fonts, FontCacheManager::PreparationPolicy::Normal);
      draw();
      if (!scope->endScanAndPrewarm()) printf("prewarm failed\n");
    }
    simMark(0, "prewarm");
    const size_t stride = renderer.getDisplayWidthBytes();
    const int height = renderer.getDisplayHeight();
    std::vector<uint8_t> planes[2];
    std::vector<uint8_t> scratch(stride * 160);
    const auto before = [&](const char* what) {
      planes[0].assign(stride * height, 0);
      planes[1].assign(stride * height, 0);
      decompressor.resetStats();
      Storage.data("card.cpfont").readCalls = 0;
      simMark(1, what);
    };
    const auto after = [&](const char* what) {
      simMark(0, what);
      const auto& stats = decompressor.getStats();
      printf("   bitmaps %u, groups inflated %u, card reads %u, planes %08x %08x\n", (unsigned)stats.getBitmapCalls,
             (unsigned)stats.cacheMisses, (unsigned)Storage.data("card.cpfont").readCalls, (unsigned)hashOf(planes[0]),
             (unsigned)hashOf(planes[1]));
    };
    const auto hashFrame = [&] {
      const uint8_t* frame = renderer.getFrameBuffer();
      printf("   frame %08x\n", (unsigned)hashOf(std::vector<uint8_t>(frame, frame + stride * height)));
    };
    before("bw");
    renderer.setRenderMode(GfxRenderer::BW);
    renderer.clearScreen();
    draw();
    after("bw");
    hashFrame();
    before("gray");
    {
      const GfxRenderer::TextCullingScope culling(renderer);
      for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
        renderer.setRenderMode(mode);
        for (int y = 0; y < height; y += 80) {
          const int rows = std::min(80, height - y);
          renderer.beginStripTarget(scratch.data(), y, rows);
          renderer.clearScreen(0x00);
          draw();
          renderer.endStripTarget();
          memcpy(planes[mode == GfxRenderer::GRAYSCALE_MSB].data() + y * stride, scratch.data(), rows * stride);
        }
      }
    }
    after("gray");
    renderer.setRenderMode(GfxRenderer::BW);
  }
  renderer.setFontCacheManager(nullptr);
  return 0;
}
