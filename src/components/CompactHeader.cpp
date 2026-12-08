#include "CompactHeader.h"

#include <GfxRenderer.h>

#include "InkTheme.h"
#include "UITheme.h"

// A plain title header in the new UI's look (GUI.drawHeader: the status line, the title, a hairline), sized by the
// theme's header height.
namespace CompactHeader {
int height(const ThemeMetrics& metrics) { return metrics.headerHeight; }

int headerBottomY(const ThemeMetrics& metrics) { return metrics.topPadding + height(metrics); }

int contentTop(const ThemeMetrics& metrics) { return headerBottomY(metrics) + inkUiTheme().gap / 2; }

Rect headerRect(const GfxRenderer& renderer) {
  return UITheme::getHeaderRect(renderer, height(UITheme::getInstance().getMetrics()));
}

int headerBottomY(const GfxRenderer& renderer) {
  const auto header = headerRect(renderer);
  return header.y + header.height;
}

int contentTop(const GfxRenderer& renderer) { return headerBottomY(renderer) + inkUiTheme().gap / 2; }

// The date already shows in the status line, so showDate has nothing left to add.
void drawTitle(const GfxRenderer& renderer, const char* title, const bool, const Rect* headerOverride) {
  GUI.drawHeader(renderer, headerOverride ? *headerOverride : headerRect(renderer), title);
}
}  // namespace CompactHeader
