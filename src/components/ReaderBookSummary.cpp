#include "ReaderBookSummary.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <algorithm>
#include <string>

#include "InkTheme.h"
#include "UITheme.h"
#include "fontIds.h"

namespace {
// Space between the header rule and the chapter line's glyph box.
constexpr int kChapterTopGap = 4;

bool hasChapter(const char* chapter) { return chapter != nullptr && chapter[0] != '\0'; }

int chapterLineHeight(const GfxRenderer& renderer, const char* chapter) {
  return hasChapter(chapter) ? kChapterTopGap + renderer.getLineHeight(renderer.filenameFontId(inkTheme(renderer).body.id)) : 0;
}
}  // namespace

namespace ReaderBookSummary {

int height(const GfxRenderer& renderer, const char* chapter) {
  return chapterLineHeight(renderer, chapter) + UITheme::getInstance().getMetrics().tabBarHeight;
}

// New UI: the chapter in the body face, the progress line under it in the secondary face, a hairline below.
void draw(const GfxRenderer& renderer, const Rect& rect, const char* chapter, const char* progress) {
  const auto& t = inkTheme(renderer);
  const int left = std::max(rect.x, t.margin);
  const int width = std::min(rect.x + rect.width, renderer.getScreenWidth() - t.margin) - left;
  const int chapterHeight = chapterLineHeight(renderer, chapter);
  renderer.fillRect(rect.x, rect.y, rect.width, height(renderer, chapter), false);
  if (chapterHeight > 0) {
    const ink::Font font{renderer.filenameFontId(t.body.id), t.body.style};
    ink::textFit(renderer, font, left, rect.y + kChapterTopGap, chapter, width);
  }
  const int rowTop = rect.y + chapterHeight;
  const int rowH = UITheme::getInstance().getMetrics().tabBarHeight;
  if (progress != nullptr) {
    ink::textFit(renderer, t.secondary, left, ink::textTopForCentre(renderer, t.secondary, rowTop + rowH / 2),
                 progress, width);
  }
  renderer.fillRect(left, rowTop + rowH - t.hairline, width, t.hairline, true);
}

}  // namespace ReaderBookSummary
