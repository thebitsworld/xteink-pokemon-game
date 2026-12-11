#include "Comic.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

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
    pages_.emplace_back(entryName);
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
  std::sort(pages_.begin(), pages_.end(), [](const std::string& a, const std::string& b) { return naturalLess(a, b); });
}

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

}  // namespace comic
