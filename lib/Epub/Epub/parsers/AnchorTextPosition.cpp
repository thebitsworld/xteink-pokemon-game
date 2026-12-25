#include "AnchorTextPosition.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Utf8.h>
#include <XmlParserUtils.h>
#include <expat.h>

#include <cstring>
#include <initializer_list>

#include "../htmlEntities.h"

namespace {

constexpr int READ_SIZE = 1024;
constexpr size_t MAX_WORD_BYTES = 16;
constexpr uint32_t IMAGE_LABEL_CHARS = 9;  // "[Image: " and "]" around a description

struct Finder {
  XML_Parser parser;
  const char* anchor;
  AnchorTextPosition next;  // its word stays empty
  AnchorTextPosition lastDrawn;
  uint32_t depth = 0;
  // Depth of the element that excludes its content from a coordinate, 0 when none does.
  uint32_t visibleExcludedAt = 0;
  uint32_t sourceExcludedAt = 0;
  bool anyDrawn = false;
  bool anchorSeen = false;
  bool found = false;  // lastDrawn is the anchor's text; only its word is still read
  bool done = false;
};

void finish(Finder& f) {
  f.done = true;
  XML_StopParser(f.parser, XML_FALSE);
}

bool isOneOf(const char* name, std::initializer_list<const char*> tags) {
  for (const char* tag : tags) {
    if (strcmp(name, tag) == 0) return true;
  }
  return false;
}

void XMLCALL onStart(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto& f = *static_cast<Finder*>(userData);
  if (f.done) return;
  if (f.found) {
    finish(f);
    return;
  }
  f.depth++;
  if (strcmp(name, "body") == 0) f.next.sourceOffset = 0;
  bool hidden = isOneOf(name, {"head", "style", "script", "title", "rp"});
  if (hidden && f.sourceExcludedAt == 0) f.sourceExcludedAt = f.depth;
  hidden = hidden || strcmp(name, "rt") == 0;
  for (int i = 0; atts[i]; i += 2) {
    if (strcmp(atts[i], "hidden") == 0) hidden = true;
    if (strcmp(atts[i], "id") == 0 && strcmp(atts[i + 1], f.anchor) == 0) f.anchorSeen = true;
  }
  if (hidden && f.visibleExcludedAt == 0) f.visibleExcludedAt = f.depth;
  if (f.visibleExcludedAt == 0 && isOneOf(name, {"img", "image"})) {
    for (int i = 0; atts[i]; i += 2) {
      if (strcmp(atts[i], "alt") != 0 || !atts[i + 1][0]) continue;
      const auto* alt = reinterpret_cast<const unsigned char*>(atts[i + 1]);
      f.next.imageText += IMAGE_LABEL_CHARS;
      while (utf8NextCodepoint(&alt)) f.next.imageText++;
    }
  }
}

void XMLCALL onEnd(void* userData, const XML_Char*) {
  auto& f = *static_cast<Finder*>(userData);
  if (f.done) return;
  if (f.found) {
    finish(f);
    return;
  }
  if (f.visibleExcludedAt == f.depth) f.visibleExcludedAt = 0;
  if (f.sourceExcludedAt == f.depth) f.sourceExcludedAt = 0;
  f.depth--;
}

void XMLCALL onText(void* userData, const XML_Char* text, const int len) {
  auto& f = *static_cast<Finder*>(userData);
  if (f.done) return;
  const auto* ptr = reinterpret_cast<const unsigned char*>(text);
  const auto* const end = ptr + len;
  while (ptr < end) {
    // A page starts at its first drawn character: skipped text would resolve to the page before.
    const auto* const start = ptr;
    const uint32_t cp = utf8NextCodepoint(&ptr);
    const bool drawn = f.visibleExcludedAt == 0 && cp != ' ' && cp != '\t' && cp != '\r' && cp != '\n' && cp != 0xFEFF;
    if (drawn) {
      if (!f.found) f.lastDrawn = f.next;
      f.anyDrawn = true;
      f.found = f.anchorSeen;
    }
    if (f.found) {
      auto& word = f.lastDrawn.word;
      const bool breaks = !drawn || cp == 0xA0 || cp == 0xAD || cp == 0x200B;  // spaces and break marks
      const size_t bytes = ptr - start;
      if (breaks && word.empty()) continue;
      if (breaks || word.size() + bytes > MAX_WORD_BYTES) {
        finish(f);
        return;
      }
      word.append(reinterpret_cast<const char*>(start), bytes);
      continue;
    }
    if (f.visibleExcludedAt == 0) f.next.visibleOffset++;
    if (f.sourceExcludedAt == 0) f.next.sourceOffset++;
  }
}

// Same entity handling as ChapterHtmlSlimParser::defaultHandlerExpand.
void XMLCALL onDefault(void* userData, const XML_Char* text, const int len) {
  if (len < 3 || text[0] != '&' || text[len - 1] != ';') return;
  const char* value = lookupHtmlEntity(text, static_cast<size_t>(len));
  onText(userData, value ? value : text, value ? static_cast<int>(strlen(value)) : len);
}

}  // namespace

std::optional<AnchorTextPosition> findAnchorTextPosition(const std::string& htmlPath, const std::string& anchor) {
  FsFile file;
  if (!Storage.openFileForRead("ATP", htmlPath, file)) return std::nullopt;

  XML_Parser parser = XML_ParserCreate(nullptr);
  if (!parser) {
    LOG_ERR("ATP", "OOM: XML parser");
    file.close();
    return std::nullopt;
  }
  Finder finder{parser, anchor.c_str()};
  XML_SetUserData(parser, &finder);
  XML_SetElementHandler(parser, onStart, onEnd);
  XML_SetCharacterDataHandler(parser, onText);
  XML_SetDefaultHandlerExpand(parser, onDefault);

  while (!finder.done && file.available() > 0) {
    void* const buffer = XML_GetBuffer(parser, READ_SIZE);
    const int len = buffer ? static_cast<int>(file.read(buffer, READ_SIZE)) : 0;
    if (len <= 0 || XML_ParseBuffer(parser, len, file.available() == 0) != XML_STATUS_OK) break;
  }
  destroyXmlParser(parser);
  file.close();
  if (!finder.anchorSeen || !finder.anyDrawn) return std::nullopt;
  return finder.lastDrawn;
}
