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
