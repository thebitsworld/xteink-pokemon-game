#pragma once

// PLAN 134: a Lua app draws inside the part of the panel the reader's bezel leaves visible (Settings > Display >
// Screen Calibration). LuaRunner moves every drawing call by the view's origin and reports the view's size as the
// screen; a touch comes back in the app's coordinates, held inside the view.

namespace lua_view {

struct View {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

struct Point {
  int x = 0;
  int y = 0;
};

// A screen point in app coordinates; a touch on the bezel band counts as the nearest edge of the view.
inline Point toApp(const View& v, const int screenX, const int screenY) {
  auto clamp = [](const int value, const int high) { return value < 0 ? 0 : (value > high ? high : value); };
  return {clamp(screenX - v.x, v.width > 0 ? v.width - 1 : 0), clamp(screenY - v.y, v.height > 0 ? v.height - 1 : 0)};
}

// Left edge of a line `textWidth` wide centred in the view (smudge.centered_text); wider lines start at the view.
inline int centredX(const View& v, const int textWidth) {
  return textWidth >= v.width ? v.x : v.x + (v.width - textWidth) / 2;
}

}  // namespace lua_view
