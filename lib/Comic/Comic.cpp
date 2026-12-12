#include "Comic.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <utility>

namespace comic {
namespace {

char lower(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }
bool isDigit(const char c) { return c >= '0' && c <= '9'; }

bool endsWithNoCase(const std::string_view text, const std::string_view suffix) {
  if (text.size() < suffix.size()) return false;
  for (size_t i = 0; i < suffix.size(); ++i) {
    if (lower(text[text.size() - suffix.size() + i]) != suffix[i]) return false;
  }
  return true;
}

std::string_view baseName(const std::string_view path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

bool hiddenOrJunk(const std::string_view entryName) {
  if (entryName.empty() || entryName.back() == '/') return true;
  if (entryName.substr(0, 9) == "__MACOSX/" || entryName.find("/__MACOSX/") != std::string_view::npos) return true;
  const std::string_view name = baseName(entryName);
  return name.empty() || name[0] == '.';
}

// Text between <tag> and </tag>, entities &amp; &lt; &gt; &quot; &apos; and numeric ones decoded; trimmed.
std::string tagText(const std::string_view xml, const std::string_view tag) {
  const std::string open = "<" + std::string(tag) + ">";
  const std::string close = "</" + std::string(tag) + ">";
  const size_t start = xml.find(open);
  if (start == std::string_view::npos) return {};
  const size_t from = start + open.size();
  const size_t end = xml.find(close, from);
  if (end == std::string_view::npos) return {};
  const std::string_view raw = xml.substr(from, end - from);
  std::string out;
  out.reserve(raw.size());
  for (size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] != '&') {
      out += raw[i];
      continue;
    }
    const size_t semi = raw.find(';', i);
    if (semi == std::string_view::npos || semi - i > 10) {
      out += raw[i];
      continue;
    }
    const std::string_view entity = raw.substr(i + 1, semi - i - 1);
    uint32_t code = 0;
    if (entity == "amp") code = '&';
    else if (entity == "lt") code = '<';
    else if (entity == "gt") code = '>';
    else if (entity == "quot") code = '"';
    else if (entity == "apos") code = '\'';
    else if (entity.size() > 1 && entity[0] == '#') {
      const bool hex = entity[1] == 'x' || entity[1] == 'X';
      code = static_cast<uint32_t>(std::strtoul(std::string(entity.substr(hex ? 2 : 1)).c_str(), nullptr, hex ? 16 : 10));
    }
    if (code == 0 || code > 0x10FFFF) {
      out += raw[i];
      continue;
    }
    if (code < 0x80) {
      out += static_cast<char>(code);
    } else if (code < 0x800) {
      out += static_cast<char>(0xC0 | (code >> 6));
      out += static_cast<char>(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
      out += static_cast<char>(0xE0 | (code >> 12));
      out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (code >> 18));
      out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (code & 0x3F));
    }
    i = semi;
  }
  const size_t first = out.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  const size_t last = out.find_last_not_of(" \t\r\n");
  return out.substr(first, last - first + 1);
}

}  // namespace

bool isPageName(const std::string_view entryName) {
  if (hiddenOrJunk(entryName)) return false;
  return endsWithNoCase(entryName, ".jpg") || endsWithNoCase(entryName, ".jpeg") ||
         endsWithNoCase(entryName, ".png") || endsWithNoCase(entryName, ".gif");
}

bool naturalLess(const std::string_view a, const std::string_view b) {
  size_t i = 0, j = 0;
  while (i < a.size() && j < b.size()) {
    if (isDigit(a[i]) && isDigit(b[j])) {
      size_t ie = i, je = j;
      while (ie < a.size() && isDigit(a[ie])) ++ie;
      while (je < b.size() && isDigit(b[je])) ++je;
      // Compare the numbers without their leading zeros: longer means bigger, else digit by digit.
      size_t is = i, js = j;
      while (is + 1 < ie && a[is] == '0') ++is;
      while (js + 1 < je && b[js] == '0') ++js;
      if (ie - is != je - js) return ie - is < je - js;
      for (size_t k = 0; k < ie - is; ++k) {
        if (a[is + k] != b[js + k]) return a[is + k] < b[js + k];
      }
      if (ie - i != je - j) return ie - i > je - j;  // same value: more leading zeros first ("01" before "1")
      i = ie;
      j = je;
      continue;
    }
    const char ca = lower(a[i]), cb = lower(b[j]);
    if (ca != cb) return static_cast<unsigned char>(ca) < static_cast<unsigned char>(cb);
    ++i;
    ++j;
  }
  if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j;
  return a < b;  // equal ignoring case: a stable, case-sensitive tie-break
}

void PageList::offer(const std::string_view entryName) {
  if (isPageName(entryName)) {
    order_.push_back(static_cast<uint32_t>(names_.size()));
    names_.append(entryName);
    names_.push_back('\0');
    return;
  }
  if (hiddenOrJunk(entryName)) return;
  const std::string_view name = baseName(entryName);
  if (name.size() == 13 && endsWithNoCase(name, "comicinfo.xml")) {
    // The top-level file wins over one in a folder.
    if (infoEntry_.empty() || entryName.find('/') == std::string_view::npos) infoEntry_ = std::string(entryName);
    return;
  }
  if (endsWithNoCase(name, ".webp") || endsWithNoCase(name, ".bmp") || endsWithNoCase(name, ".avif") ||
      endsWithNoCase(name, ".jxl") || endsWithNoCase(name, ".tif") || endsWithNoCase(name, ".tiff")) {
    ++unsupported_;
  }
}

void PageList::finish() {
  names_.shrink_to_fit();
  order_.shrink_to_fit();
  std::sort(order_.begin(), order_.end(), [this](const uint32_t a, const uint32_t b) {
    return naturalLess(names_.c_str() + a, names_.c_str() + b);
  });
}

std::string_view PageList::at(const size_t index) const { return std::string_view(names_.c_str() + order_[index]); }

std::string Info::displayTitle() const {
  if (!series.empty()) {
    if (!number.empty()) return series + " #" + number;
    return series;
  }
  return title;
}

Info parseComicInfo(const std::string_view xml) {
  Info info;
  info.series = tagText(xml, "Series");
  info.title = tagText(xml, "Title");
  info.number = tagText(xml, "Number");
  info.writer = tagText(xml, "Writer");
  info.manga = tagText(xml, "Manga") == "YesAndRightToLeft";
  return info;
}

Rect fitRect(const int imageWidth, const int imageHeight, const int areaWidth, const int areaHeight,
             const float maxScale) {
  Rect r;
  if (imageWidth <= 0 || imageHeight <= 0 || areaWidth <= 0 || areaHeight <= 0) return r;
  float scale = std::min(static_cast<float>(areaWidth) / imageWidth, static_cast<float>(areaHeight) / imageHeight);
  scale = std::min(scale, maxScale);
  r.width = std::max(1, std::min(areaWidth, static_cast<int>(imageWidth * scale + 0.5f)));
  r.height = std::max(1, std::min(areaHeight, static_cast<int>(imageHeight * scale + 0.5f)));
  r.x = (areaWidth - r.width) / 2;
  r.y = (areaHeight - r.height) / 2;
  return r;
}

Rect zoomTile(const int imageWidth, const int imageHeight, const int index, const bool rightToLeft) {
  Rect r;
  if (imageWidth <= 0 || imageHeight <= 0 || index < 0 || index >= ZOOM_TILES) return r;
  // Half of the image plus half the overlap each way.
  r.width = std::min(imageWidth, (imageWidth * (50 + ZOOM_OVERLAP_PERCENT / 2) + 99) / 100);
  r.height = std::min(imageHeight, (imageHeight * (50 + ZOOM_OVERLAP_PERCENT / 2) + 99) / 100);
  const bool bottom = index >= 2;
  const bool second = (index % 2) == 1;
  const bool right = rightToLeft ? !second : second;
  r.x = right ? imageWidth - r.width : 0;
  r.y = bottom ? imageHeight - r.height : 0;
  return r;
}

namespace {

struct PanelFinder {
  const uint8_t* values;
  int width;
  int height;
  bool rightToLeft;
  int wideGapX;
  int wideGapY;
  int minPartX;
  int minPartY;
  std::vector<Rect> panels;
  bool tooMany = false;

  bool ink(const int x, const int y) const { return values[static_cast<size_t>(y) * width + x] < 3; }

  // Ink pixels allowed in a gutter line: dithering and stray dots leave a few.
  static int tolerance(const int length) { return std::max(1, length / 100); }

  int rowInk(const int y, const Rect& r) const {
    int count = 0;
    for (int x = r.x; x < r.x + r.width; x++) count += ink(x, y) ? 1 : 0;
    return count;
  }

  int columnInk(const int x, const Rect& r) const {
    int count = 0;
    for (int y = r.y; y < r.y + r.height; y++) count += ink(x, y) ? 1 : 0;
    return count;
  }

  // A panel with a frame: near at least two of its edges (within 1/25 of its size: art or a sound effect may stick
  // out past the frame) there is a line at least half ink.
  bool framed(const Rect& p) const {
    int sides = 0;
    const auto strongRow = [&](int y) {
      int count = 0;
      for (int x = p.x; x < p.x + p.width; x++) count += ink(x, y) ? 1 : 0;
      return count * 2 >= p.width;
    };
    const auto strongColumn = [&](int x) {
      int count = 0;
      for (int y = p.y; y < p.y + p.height; y++) count += ink(x, y) ? 1 : 0;
      return count * 2 >= p.height;
    };
    const int depthY = std::max(4, p.height / 25), depthX = std::max(4, p.width / 25);
    const auto anyRow = [&](int from, int step) {
      for (int k = 0; k < depthY; k++) {
        const int y = from + k * step;
        if (y >= p.y && y < p.y + p.height && strongRow(y)) return true;
      }
      return false;
    };
    const auto anyColumn = [&](int from, int step) {
      for (int k = 0; k < depthX; k++) {
        const int x = from + k * step;
        if (x >= p.x && x < p.x + p.width && strongColumn(x)) return true;
      }
      return false;
    };
    sides += anyRow(p.y, 1) ? 1 : 0;
    sides += anyRow(p.y + p.height - 1, -1) ? 1 : 0;
    sides += anyColumn(p.x, 1) ? 1 : 0;
    sides += anyColumn(p.x + p.width - 1, -1) ? 1 : 0;
    return sides >= 2;
  }

  // The region shrunk to its ink; width 0 when it holds none.
  Rect trim(Rect r) const {
    const int rowTol = tolerance(r.width), colTol = tolerance(r.height);
    while (r.height > 0 && rowInk(r.y, r) <= rowTol) {
      r.y++;
      r.height--;
    }
    while (r.height > 0 && rowInk(r.y + r.height - 1, r) <= rowTol) r.height--;
    if (r.height == 0) return Rect{};
    while (r.width > 0 && columnInk(r.x, r) <= colTol) {
      r.x++;
      r.width--;
    }
    while (r.width > 0 && columnInk(r.x + r.width - 1, r) <= colTol) r.width--;
    if (r.width == 0) return Rect{};
    return r;
  }

  // A soft gutter line: art (a branch, a balloon's tail) crosses it, but at most a fifth of it is ink and one of its
  // ends is paper; a line through a panel's inside meets the panel's frame at both ends.
  bool softBlank(const Rect& r, const bool column, const int at) const {
    const int length = column ? r.height : r.width;
    const int end = std::max(3, length / 40);
    int count = 0;
    bool inkAtStart = false, inkAtEnd = false;
    for (int i = 0; i < length; i++) {
      const bool isInk = column ? ink(r.x + at, r.y + i) : ink(r.x + i, r.y + at);
      if (!isInk) continue;
      if (i < end) inkAtStart = true;
      if (i >= length - end) inkAtEnd = true;
      if ((inkAtStart && inkAtEnd) || ++count * 5 > length) return false;
    }
    return true;
  }

  bool lineBlank(const Rect& r, const bool column, const int at, const bool soft) const {
    const int count = column ? columnInk(r.x + at, r) : rowInk(r.y + at, r);
    return count <= tolerance(column ? r.height : r.width) || (soft && softBlank(r, column, at));
  }

  // A panel's frame: a line at least half ink.
  bool frameLine(const Rect& r, const bool column, const int at) const {
    const int length = column ? r.height : r.width;
    if (at < 0 || at >= (column ? r.width : r.height)) return false;
    return (column ? columnInk(r.x + at, r) : rowInk(r.y + at, r)) * 2 >= length;
  }

  bool frameNear(const Rect& r, const bool column, const int from, const int step) const {
    for (int k = 0; k < 3; k++) {
      if (frameLine(r, column, from + k * step)) return true;
    }
    return false;
  }

  // The region cut along its gutters: bands of rows, or (columns) bands of columns. A gutter is a run of blank lines
  // (soft: softBlank() lines too) at least wideGap wide, or narrower - down to one pixel, as gutters of a page drawn
  // at screen size can be - with a panel frame on each side. Bands thinner than minPart join their neighbour.
  std::vector<Rect> split(const Rect& r, const bool columns, const bool soft = false) const {
    const int length = columns ? r.width : r.height;
    const int wideGap = columns ? wideGapX : wideGapY;
    const int minPart = columns ? minPartX : minPartY;
    const int across = columns ? r.height : r.width;
    std::vector<int> profile(length);
    for (int k = 0; k < length; k++) profile[k] = columns ? columnInk(r.x + k, r) : rowInk(r.y + k, r);
    std::vector<std::pair<int, int>> cuts;  // gutters [start, end) along the cut direction, in order
    int i = 0;
    while (i < length) {
      if (!lineBlank(r, columns, i, soft)) {
        i++;
        continue;
      }
      int gapEnd = i;
      while (gapEnd < length && lineBlank(r, columns, gapEnd, soft)) gapEnd++;
      const bool inside = i > 0 && gapEnd < length;
      if (inside && (gapEnd - i >= wideGap || (frameNear(r, columns, i - 1, -1) && frameNear(r, columns, gapEnd, 1)))) {
        cuts.emplace_back(i, gapEnd);
      }
      i = gapEnd;
    }
    // A gutter too thin to stay white at screen size (blurred and dithered to grey): two panel frames side by side -
    // lines at least 60% ink, a few pixels apart - with clearly less ink between them.
    for (int a = 1; a + 2 < length - 1; a++) {
      if (profile[a] * 10 < across * 6) continue;
      for (int b = a + 2; b <= a + 6 && b < length - 1; b++) {
        if (profile[b] * 10 < across * 6) continue;
        int lightest = a + 1;
        for (int k = a + 1; k < b; k++) {
          if (profile[k] < profile[lightest]) lightest = k;
        }
        if (profile[lightest] * 2 <= std::min(profile[a], profile[b])) {
          cuts.emplace_back(lightest, lightest + 1);
          a = b;
        }
        break;
      }
    }
    std::sort(cuts.begin(), cuts.end());
    std::vector<std::pair<int, int>> bands;  // [start, end) along the cut direction
    int bandStart = 0;
    for (const auto& cut : cuts) {
      if (cut.first <= bandStart) {  // overlaps the gutter before
        bandStart = std::max(bandStart, cut.second);
        continue;
      }
      bands.emplace_back(bandStart, cut.first);
      bandStart = cut.second;
    }
    bands.emplace_back(bandStart, length);
    // Slivers: a speck (a page number) is dropped; a stray line of art cut off by a gap in the drawing joins the
    // band before, or the next one.
    for (size_t b = 0; b < bands.size() && bands.size() > 1;) {
      if (bands[b].second - bands[b].first >= minPart) {
        b++;
        continue;
      }
      const Rect sliver = trim(columns ? Rect{r.x + bands[b].first, r.y, bands[b].second - bands[b].first, r.height}
                                       : Rect{r.x, r.y + bands[b].first, r.width, bands[b].second - bands[b].first});
      if (sliver.width == 0 || (sliver.width * 8 < width && sliver.height * 8 < height)) {
        bands.erase(bands.begin() + static_cast<long>(b));
        continue;
      }
      if (b > 0) {
        bands[b - 1].second = bands[b].second;
      } else {
        bands[b + 1].first = bands[b].first;
      }
      bands.erase(bands.begin() + static_cast<long>(b));
    }
    std::vector<Rect> parts;
    if (bands.size() < 2) return parts;
    for (const auto& band : bands) {
      parts.push_back(columns ? Rect{r.x + band.first, r.y, band.second - band.first, r.height}
                              : Rect{r.x, r.y + band.first, r.width, band.second - band.first});
    }
    return parts;
  }

  // Panels as islands of ink: tilted frames, or art bleeding across a gutter, leave no straight line of paper, but
  // paper still parts the panels. Runs of ink are joined row to row (8-connected, union-find); each island big enough
  // to be a panel gives its box, boxes inside another dropped. Idea from Banana Comic Converter's ccSplit (MIT,
  // github.com/seethroughme/Banana-Comic-Converter).
  std::vector<Rect> islands(const Rect& r) const {
    struct Run {
      int y, x0, x1;  // [x0, x1]
    };
    std::vector<Run> runs;
    std::vector<int> parent;
    const auto root = [&](int i) {
      while (parent[i] != i) i = parent[i] = parent[parent[i]];
      return i;
    };
    size_t previousStart = 0, previousEnd = 0;
    for (int y = r.y; y < r.y + r.height; y++) {
      const size_t rowStart = runs.size();
      for (int x = r.x; x < r.x + r.width;) {
        if (!ink(x, y)) {
          x++;
          continue;
        }
        const int x0 = x;
        while (x < r.x + r.width && ink(x, y)) x++;
        const int id = static_cast<int>(runs.size());
        runs.push_back(Run{y, x0, x - 1});
        parent.push_back(id);
        for (size_t p = previousStart; p < previousEnd; p++) {
          if (runs[p].x0 > x || runs[p].x1 < x0 - 1) continue;
          const int a = root(static_cast<int>(p)), b = root(id);
          if (a != b) parent[std::max(a, b)] = std::min(a, b);
        }
      }
      previousStart = rowStart;
      previousEnd = runs.size();
    }
    std::vector<Rect> boxes;
    std::vector<int> boxOf(runs.size(), -1), runBox(runs.size());
    for (size_t i = 0; i < runs.size(); i++) {
      const int top = root(static_cast<int>(i));
      if (boxOf[top] < 0) {
        boxOf[top] = static_cast<int>(boxes.size());
        boxes.push_back(Rect{runs[i].x0, runs[i].y, runs[i].x1 - runs[i].x0 + 1, 1});
      }
      runBox[i] = boxOf[top];
      Rect& b = boxes[boxOf[top]];
      const int x0 = std::min(b.x, runs[i].x0), x1 = std::max(b.x + b.width, runs[i].x1 + 1);
      b.x = x0;
      b.width = x1 - x0;
      b.height = std::max(b.height, runs[i].y - b.y + 1);
    }
    const long pageArea = static_cast<long>(width) * height;
    const int minSide = std::max(8, std::min(width, height) / 27);
    std::vector<Rect> big;
    std::vector<int> bigOf(boxes.size(), -1);
    for (size_t k = 0; k < boxes.size(); k++) {
      const Rect& b = boxes[k];
      if (std::min(b.width, b.height) >= minSide && static_cast<long>(b.width) * b.height * 1000 >= pageArea * 12) {
        bigOf[k] = static_cast<int>(big.size());
        big.push_back(b);
      }
    }
    const auto inside = [](const Rect& a, const Rect& b) {
      return a.x >= b.x - 2 && a.y >= b.y - 2 && a.x + a.width <= b.x + b.width + 2 &&
             a.y + a.height <= b.y + b.height + 2;
    };
    std::vector<int> keepOf(big.size(), -1);
    std::vector<Rect> keep;
    for (size_t i = 0; i < big.size(); i++) {
      bool within = false;
      for (size_t j = 0; j < big.size() && !within; j++) {
        within = j != i && inside(big[i], big[j]) && !(inside(big[j], big[i]) && j > i);
      }
      if (!within) {
        keepOf[i] = static_cast<int>(keep.size());
        keep.push_back(big[i]);
      }
    }
    // A panel island is a frame with its art: its own ink reaches near its box's edge along most of at least three
    // sides (tilted frames and art bleeding off the page leave some slack). Lines of text merged at screen size do
    // not: the paper between lines and words breaks every side.
    for (size_t k = 0; k < big.size(); k++) {
      if (keepOf[k] < 0) continue;
      const Rect& b = big[k];
      std::vector<int> left(b.height, b.width), right(b.height, -1), top(b.width, b.height), bottom(b.width, -1);
      for (size_t i = 0; i < runs.size(); i++) {
        if (bigOf[runBox[i]] != static_cast<int>(k)) continue;
        const int y = runs[i].y - b.y;
        left[y] = std::min(left[y], runs[i].x0 - b.x);
        right[y] = std::max(right[y], runs[i].x1 - b.x);
        for (int x = runs[i].x0 - b.x; x <= runs[i].x1 - b.x; x++) {
          top[x] = std::min(top[x], y);
          bottom[x] = std::max(bottom[x], y);
        }
      }
      const int dx = std::max(3, b.width / 6), dy = std::max(3, b.height / 6);
      int nearLeft = 0, nearRight = 0, nearTop = 0, nearBottom = 0;
      for (int y = 0; y < b.height; y++) {
        nearLeft += left[y] <= dx ? 1 : 0;
        nearRight += right[y] >= b.width - 1 - dx ? 1 : 0;
      }
      for (int x = 0; x < b.width; x++) {
        nearTop += top[x] <= dy ? 1 : 0;
        nearBottom += bottom[x] >= b.height - 1 - dy ? 1 : 0;
      }
      const int sides = (nearLeft * 10 >= b.height * 8 ? 1 : 0) + (nearRight * 10 >= b.height * 8 ? 1 : 0) +
                        (nearTop * 10 >= b.width * 8 ? 1 : 0) + (nearBottom * 10 >= b.width * 8 ? 1 : 0);
      if (sides < 3) return {};
    }
    if (keep.size() < 2) return {};
    separateOverlaps(keep);
    return order(keep, std::max(4, std::max(width, height) * 12 / 1000));
  }

  // Boxes that overlap only along a thin strip (a panel bleeding into its neighbour) are cut apart at the strip's
  // quietest line.
  void separateOverlaps(std::vector<Rect>& boxes) const {
    for (int pass = 0; pass < 2; pass++) {
      for (size_t i = 0; i < boxes.size(); i++) {
        for (size_t j = i + 1; j < boxes.size(); j++) {
          Rect& a = boxes[i];
          Rect& c = boxes[j];
          const int x0 = std::max(a.x, c.x), x1 = std::min(a.x + a.width, c.x + c.width);
          const int y0 = std::max(a.y, c.y), y1 = std::min(a.y + a.height, c.y + c.height);
          const int iw = x1 - x0, ih = y1 - y0;
          if (iw <= 0 || ih <= 0) continue;
          const bool vertical = ih * 10 >= std::min(a.height, c.height) * 8 && iw * 2 <= std::min(a.width, c.width);
          const bool horizontal = iw * 10 >= std::min(a.width, c.width) * 8 && ih * 2 <= std::min(a.height, c.height);
          if (!vertical && !horizontal) continue;
          const Rect strip{x0, y0, iw, ih};
          const int from = vertical ? x0 : y0, to = vertical ? x1 : y1, mid2 = from + to;
          int best = from;
          long bestScore = -1;
          for (int k = from; k < to; k++) {
            const long score = static_cast<long>(vertical ? columnInk(k, strip) : rowInk(k, strip)) * 200 +
                               std::abs(2 * k - mid2);
            if (bestScore < 0 || score < bestScore) {
              bestScore = score;
              best = k;
            }
          }
          Rect& first = (vertical ? a.x <= c.x : a.y <= c.y) ? a : c;
          Rect& second = (&first == &a) ? c : a;
          const int minSide = std::max(8, std::min(width, height) / 27);
          if (vertical) {
            if (best - first.x < minSide || second.x + second.width - best < minSide) continue;
            first.width = best - first.x;
            second.width = second.x + second.width - best;
            second.x = best;
          } else {
            if (best - first.y < minSide || second.y + second.height - best < minSide) continue;
            first.height = best - first.y;
            second.height = second.y + second.height - best;
            second.y = best;
          }
        }
      }
    }
  }

  // Reading order of boxes: cut at a line no box crosses (top first; columns right first for manga) and repeat
  // inside each part; boxes with no clean cut go in rows by their top edge.
  std::vector<Rect> order(std::vector<Rect> boxes, const int tol) const {
    if (boxes.size() <= 1) return boxes;
    std::sort(boxes.begin(), boxes.end(), [](const Rect& a, const Rect& b) { return a.y < b.y; });
    int reach = boxes[0].y + boxes[0].height;
    for (size_t i = 1; i < boxes.size(); i++) {
      if (boxes[i].y >= reach - tol) {
        std::vector<Rect> out = order(std::vector<Rect>(boxes.begin(), boxes.begin() + static_cast<long>(i)), tol);
        const std::vector<Rect> rest = order(std::vector<Rect>(boxes.begin() + static_cast<long>(i), boxes.end()), tol);
        out.insert(out.end(), rest.begin(), rest.end());
        return out;
      }
      reach = std::max(reach, boxes[i].y + boxes[i].height);
    }
    std::vector<Rect> byX = boxes;
    std::sort(byX.begin(), byX.end(), [](const Rect& a, const Rect& b) { return a.x < b.x; });
    reach = byX[0].x + byX[0].width;
    for (size_t i = 1; i < byX.size(); i++) {
      if (byX[i].x >= reach - tol) {
        std::vector<Rect> left = order(std::vector<Rect>(byX.begin(), byX.begin() + static_cast<long>(i)), tol);
        std::vector<Rect> right = order(std::vector<Rect>(byX.begin() + static_cast<long>(i), byX.end()), tol);
        std::vector<Rect>& out = rightToLeft ? right : left;
        const std::vector<Rect>& rest = rightToLeft ? left : right;
        out.insert(out.end(), rest.begin(), rest.end());
        return out;
      }
      reach = std::max(reach, byX[i].x + byX[i].width);
    }
    size_t rowStart = 0;
    for (size_t i = 1; i <= boxes.size(); i++) {
      if (i < boxes.size() && boxes[i].y - boxes[rowStart].y <= 3 * tol) continue;
      std::sort(boxes.begin() + static_cast<long>(rowStart), boxes.begin() + static_cast<long>(i),
                [&](const Rect& a, const Rect& b) {
                  return rightToLeft ? a.x + a.width > b.x + b.width : a.x < b.x;
                });
      rowStart = i;
    }
    return boxes;
  }

  void cut(Rect r, const int depth, const bool allowIslands = true) {
    if (tooMany) return;
    r = trim(r);
    if (r.width == 0) return;
    if (depth < 8) {
      std::vector<Rect> rows = split(r, false);
      if (rows.size() >= 2) {
        for (const Rect& row : rows) cut(row, depth + 1);
        return;
      }
      std::vector<Rect> columns = split(r, true);
      if (columns.size() >= 2) {
        if (rightToLeft) std::reverse(columns.begin(), columns.end());
        for (const Rect& column : columns) cut(column, depth + 1);
        return;
      }
      // No clean gutter either way: try again letting art cross the gutters.
      rows = split(r, false, true);
      if (rows.size() >= 2) {
        for (const Rect& row : rows) cut(row, depth + 1);
        return;
      }
      columns = split(r, true, true);
      if (columns.size() >= 2) {
        if (rightToLeft) std::reverse(columns.begin(), columns.end());
        for (const Rect& column : columns) cut(column, depth + 1);
        return;
      }
      // A big part with no gutter at all: maybe panels parted by tilted or broken gutters.
      if (allowIslands && static_cast<long>(r.width) * r.height * 10 >= static_cast<long>(width) * height * 3) {
        const std::vector<Rect> parts = islands(r);
        if (parts.size() >= 2) {
          for (const Rect& part : parts) cut(part, depth + 1, false);
          return;
        }
      }
    }
    panels.push_back(r);
    if (static_cast<int>(panels.size()) > MAX_PANELS * 2) tooMany = true;
  }
};

}  // namespace

std::vector<Rect> findPanels(const uint8_t* values, const int width, const int height, const bool rightToLeft) {
  if (!values || width < 16 || height < 16) return {};
  PanelFinder finder{values,
                     width,
                     height,
                     rightToLeft,
                     std::max(3, width / 120),
                     std::max(3, height / 120),
                     // Narrower or shorter parts are art split by white inside a panel without a frame.
                     std::max(8, width / 6),
                     std::max(8, height / 10),
                     {},
                     false};
  finder.cut(Rect{0, 0, width, height}, 0);
  if (finder.tooMany) return {};
  // Specks: page numbers, signatures, stray marks.
  const long pageArea = static_cast<long>(width) * height;
  std::vector<Rect> panels;
  for (const Rect& p : finder.panels) {
    const long area = static_cast<long>(p.width) * p.height;
    if (area * 200 < pageArea && p.width * 8 < width && p.height * 8 < height) continue;
    panels.push_back(p);
  }
  if (panels.size() < 2 || static_cast<int>(panels.size()) > MAX_PANELS) return {};
  // Pages of panels have frames; a cover or an illustration split along its white is not worth stepping through.
  int framed = 0;
  for (const Rect& p : panels) {
    if (finder.framed(p)) framed++;
  }
  if (framed * 2 < static_cast<int>(panels.size())) return {};
  // A little paper around each panel, inside the page.
  const int padX = std::max(2, width / 100), padY = std::max(2, height / 100);
  for (Rect& p : panels) {
    const int x0 = std::max(0, p.x - padX), y0 = std::max(0, p.y - padY);
    const int x1 = std::min(width, p.x + p.width + padX), y1 = std::min(height, p.y + p.height + padY);
    p = Rect{x0, y0, x1 - x0, y1 - y0};
  }
  return panels;
}

float panelScale(const Rect& panel, const int screenWidth, const int screenHeight, const float maxZoom) {
  if (panel.width <= 0 || panel.height <= 0) return 1.0f;
  const float scale = std::min(static_cast<float>(screenWidth) / static_cast<float>(panel.width),
                               static_cast<float>(screenHeight) / static_cast<float>(panel.height));
  return std::max(1.0f, std::min(scale, maxZoom));
}

}  // namespace comic
