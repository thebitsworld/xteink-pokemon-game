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
