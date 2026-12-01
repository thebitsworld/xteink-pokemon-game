#include "InkArt.h"

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalStorage.h>

#include <algorithm>
#include <vector>

// Pixel art cropped to its inked area and scaled up by a whole factor (the renderer only scales down), centred in
// the box. The species sprites are 120x90 with the Pokemon in the middle half.
bool inkDrawPixelArt(const GfxRenderer& renderer, const char* path, int x, int y, int w, int h) {
  if (!path) return false;
  FsFile file;
  if (!Storage.openFileForRead("HOME", path, file)) return false;
  Bitmap bitmap(file);
  const bool parsed = bitmap.parseHeaders() == BmpReaderError::Ok;
  const int bw = parsed ? bitmap.getWidth() : 0, bh = parsed ? bitmap.getHeight() : 0;
  if (bw <= 0 || bh <= 0 || bw > 256 || bh > 256) {
    const bool ok = parsed && renderer.drawBitmap(bitmap, x, y, w, h);
    file.close();
    return ok;
  }
  std::vector<uint8_t> ink(static_cast<size_t>(bw) * bh, 0);
  std::vector<uint8_t> out((bw + 3) / 4), rowBytes(bitmap.getRowBytes());
  int minX = bw, minY = bh, maxX = -1, maxY = -1;
  for (int by = 0; by < bh; ++by) {
    if (bitmap.readNextRow(out.data(), rowBytes.data()) != BmpReaderError::Ok) {
      file.close();
      return false;
    }
    const int row = bitmap.isTopDown() ? by : bh - 1 - by;
    for (int bx = 0; bx < bw; ++bx) {
      if (((out[bx / 4] >> (6 - (bx * 2) % 8)) & 0x3) < 3) {
        ink[static_cast<size_t>(row) * bw + bx] = 1;
        minX = std::min(minX, bx), maxX = std::max(maxX, bx);
        minY = std::min(minY, row), maxY = std::max(maxY, row);
      }
    }
  }
  file.close();
  if (maxX < 0) return false;
  const int cw = maxX - minX + 1, ch = maxY - minY + 1;
  if (cw > w || ch > h) {
    // Bigger than the box (a large species in a party slot): shrink, aspect kept, nearest neighbour from each
    // destination pixel's centre, instead of spilling over the box at 1x.
    if (w <= 0 || h <= 0) return false;
    const bool widthBound = static_cast<long>(cw) * h >= static_cast<long>(ch) * w;
    const int dw = widthBound ? w : std::max(1, cw * h / ch), dh = widthBound ? std::max(1, ch * w / cw) : h;
    const int ox = x + (w - dw) / 2, oy = y + (h - dh) / 2;
    for (int dy = 0; dy < dh; ++dy) {
      const int row = minY + (2 * dy + 1) * ch / (2 * dh);
      for (int dx = 0; dx < dw;) {
        if (!ink[static_cast<size_t>(row) * bw + minX + (2 * dx + 1) * cw / (2 * dw)]) {
          ++dx;
          continue;
        }
        const int start = dx;
        while (dx < dw && ink[static_cast<size_t>(row) * bw + minX + (2 * dx + 1) * cw / (2 * dw)]) ++dx;
        renderer.fillRect(ox + start, oy + dy, dx - start, 1, true);
      }
    }
    return true;
  }
  const int scale = std::max(1, std::min(w / cw, h / ch));
  const int ox = x + (w - cw * scale) / 2, oy = y + (h - ch * scale) / 2;
  for (int row = minY; row <= maxY; ++row) {
    for (int col = minX; col <= maxX; ++col) {
      if (ink[static_cast<size_t>(row) * bw + col]) {
        renderer.fillRect(ox + (col - minX) * scale, oy + (row - minY) * scale, scale, scale, true);
      }
    }
  }
  return true;
}

// Whole picture fitted into the box (up or down, aspect kept, centred), nearest neighbour, drawn as runs of black.
bool inkDrawBitmapFit(const GfxRenderer& renderer, const char* path, int x, int y, int w, int h) {
  if (!path || w <= 0 || h <= 0) return false;
  FsFile file;
  if (!Storage.openFileForRead("ART", path, file)) return false;
  Bitmap bitmap(file);
  if (bitmap.parseHeaders() != BmpReaderError::Ok || bitmap.getWidth() <= 0 || bitmap.getHeight() <= 0) {
    file.close();
    return false;
  }
  const int bw = bitmap.getWidth(), bh = bitmap.getHeight();
  // Scale in 1/256 steps: the smaller of the two fits.
  const int scale = std::min(w * 256 / bw, h * 256 / bh);
  if (scale <= 0) {
    file.close();
    return false;
  }
  const int outW = bw * scale / 256, outH = bh * scale / 256;
  const int ox = x + (w - outW) / 2, oy = y + (h - outH) / 2;
  std::vector<uint8_t> out((bw + 3) / 4), rowBytes(bitmap.getRowBytes());
  for (int by = 0; by < bh; ++by) {
    if (bitmap.readNextRow(out.data(), rowBytes.data()) != BmpReaderError::Ok) {
      file.close();
      return false;
    }
    const int row = bitmap.isTopDown() ? by : bh - 1 - by;
    const int y0 = oy + row * scale / 256, y1 = oy + (row + 1) * scale / 256;
    if (y1 <= y0) continue;
    int runStart = -1;
    for (int bx = 0; bx <= bw; ++bx) {
      const bool black = bx < bw && ((out[bx / 4] >> (6 - (bx * 2) % 8)) & 0x3) < 3;
      if (black && runStart < 0) runStart = bx;
      if (!black && runStart >= 0) {
        const int x0 = ox + runStart * scale / 256, x1 = ox + bx * scale / 256;
        if (x1 > x0) renderer.fillRect(x0, y0, x1 - x0, y1 - y0, true);
        runStart = -1;
      }
    }
  }
  file.close();
  return true;
}
