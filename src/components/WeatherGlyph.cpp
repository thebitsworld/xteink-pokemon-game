#include "WeatherGlyph.h"

#if CROSSINK_DESK

#include <GfxRenderer.h>
#include <I18n.h>

#include "fontIds.h"

void drawWeatherSkyIcon(const GfxRenderer& renderer, const int x, const int y, const int s, const desk::Sky sky,
                        const bool day) {
  using desk::Sky;
  auto disc = [&renderer](const int cx, const int cy, const int r, const Color c) {
    renderer.fillRoundedRect(cx - r, cy - r, 2 * r, 2 * r, r, c);
  };
  auto cloud = [&](const int top, const int h) {
    // A filled silhouette: two bumps over a rounded base.
    disc(x + s * 36 / 100, top + h * 45 / 100, h * 32 / 100, Color::Black);
    disc(x + s * 62 / 100, top + h * 35 / 100, h * 40 / 100, Color::Black);
    renderer.fillRoundedRect(x + s * 10 / 100, top + h * 45 / 100, s * 80 / 100, h * 45 / 100, h * 22 / 100,
                             Color::Black);
  };

  switch (sky) {
    case Sky::Clear:
      if (day) {
        disc(x + s / 2, y + s / 2, s * 22 / 100, Color::Black);
        for (int i = 0; i < 8; ++i) {
          static const int kDx[8] = {0, 71, 100, 71, 0, -71, -100, -71};
          static const int kDy[8] = {-100, -71, 0, 71, 100, 71, 0, -71};
          const int cx = x + s / 2, cy = y + s / 2;
          renderer.drawLine(cx + kDx[i] * s * 32 / 10000, cy + kDy[i] * s * 32 / 10000, cx + kDx[i] * s * 46 / 10000,
                            cy + kDy[i] * s * 46 / 10000, 4, true);
        }
      } else {
        disc(x + s / 2, y + s / 2, s * 34 / 100, Color::Black);
        disc(x + s * 64 / 100, y + s * 38 / 100, s * 30 / 100, Color::White);  // crescent
      }
      break;
    case Sky::PartlyCloudy:
      disc(x + s * 34 / 100, y + s * 34 / 100, s * 22 / 100, Color::Black);
      cloud(y + s * 30 / 100, s * 62 / 100);
      break;
    case Sky::Cloudy:
      cloud(y + s * 15 / 100, s * 70 / 100);
      break;
    case Sky::Fog:
      for (int i = 0; i < 4; ++i) {
        renderer.fillRect(x + s * (i % 2 ? 10 : 20) / 100, y + s * (22 + i * 18) / 100, s * 70 / 100, s * 8 / 100,
                          true);
      }
      break;
    case Sky::Drizzle:
    case Sky::Rain:
    case Sky::Storm:
    case Sky::Snow: {
      cloud(y, s * 62 / 100);
      const int dropTop = y + s * 66 / 100;
      if (sky == Sky::Storm) {
        const int bx[5] = {x + s * 52 / 100, x + s * 38 / 100, x + s * 50 / 100, x + s * 42 / 100, x + s * 64 / 100};
        const int by[5] = {dropTop - 4, dropTop + s * 18 / 100, dropTop + s * 18 / 100, y + s, dropTop + s * 10 / 100};
        renderer.fillPolygon(bx, by, 5, true);
      } else if (sky == Sky::Snow) {
        for (int i = 0; i < 3; ++i) {
          disc(x + s * (28 + i * 22) / 100, dropTop + s * (i % 2 ? 18 : 10) / 100, 4, Color::Black);
        }
      } else {
        const int n = sky == Sky::Drizzle ? 2 : 3;
        for (int i = 0; i < n; ++i) {
          const int dx = x + s * (30 + i * (n == 2 ? 30 : 20)) / 100;
          renderer.drawLine(dx, dropTop, dx - s * 8 / 100, dropTop + s * 26 / 100, 4, true);
        }
      }
      break;
    }
    case Sky::Unknown:
      renderer.drawRoundedRect(x + s / 6, y + s / 6, s * 2 / 3, s * 2 / 3, 3, 8, true);
      renderer.drawText(UI_12_FONT_ID, x + s / 2 - renderer.getTextWidth(UI_12_FONT_ID, "?", EpdFontFamily::BOLD) / 2,
                        y + s / 2 - 12, "?", true, EpdFontFamily::BOLD);
      break;
  }
}

const char* weatherSkyText(const desk::Sky s) {
  switch (s) {
    case desk::Sky::Clear:
      return tr(STR_DESK_SKY_CLEAR);
    case desk::Sky::PartlyCloudy:
      return tr(STR_DESK_SKY_PARTLY);
    case desk::Sky::Cloudy:
      return tr(STR_DESK_SKY_CLOUDY);
    case desk::Sky::Fog:
      return tr(STR_DESK_SKY_FOG);
    case desk::Sky::Drizzle:
      return tr(STR_DESK_SKY_DRIZZLE);
    case desk::Sky::Rain:
      return tr(STR_DESK_SKY_RAIN);
    case desk::Sky::Storm:
      return tr(STR_DESK_SKY_STORM);
    case desk::Sky::Snow:
      return tr(STR_DESK_SKY_SNOW);
    case desk::Sky::Unknown:
      break;
  }
  return tr(STR_DESK_SKY_UNKNOWN);
}

#endif
