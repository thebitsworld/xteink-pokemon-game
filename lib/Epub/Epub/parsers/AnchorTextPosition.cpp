#include "AnchorTextPosition.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Utf8.h>
#include <XmlParserUtils.h>
#include <expat.h>

#include <cstring>
#include <initializer_list>

#include "../htmlEntities.h"
#include "AnchorAttributes.h"

namespace {

constexpr int READ_SIZE = 1024;

struct Finder {
  XML_Parser parser;
  const char* anchor;
  AnchorTextPosition next;
  AnchorTextPosition lastDrawn;
  uint32_t depth = 0;
  // Depth of the element that excludes its content from a coordinate, 0 when none does.
  uint32_t visibleExcludedAt = 0;
  uint32_t sourceExcludedAt = 0;
  bool anyDrawn = false;
  bool anchorSeen = false;
  bool done = false;
};

bool isOneOf(const char* name, std::initializer_list<const char*> tags) {
  for (const char* tag : tags) {
    if (strcmp(name, tag) == 0) return true;
  }
  return false;
}

void XMLCALL onStart(void* userData, const XML_Char* name, const XML_Char** atts) {
  auto& f = *static_cast<Finder*>(userData);
  f.depth++;
  if (strcmp(name, "body") == 0) f.next.sourceOffset = 0;
  bool hidden = isOneOf(name, {"head", "style", "script", "title", "rp"});
  if (hidden && f.sourceExcludedAt == 0) f.sourceExcludedAt = f.depth;
  hidden = hidden || strcmp(name, "rt") == 0;
  if (AnchorAttributes(name, atts).matches(f.anchor)) f.anchorSeen = true;
  for (int i = 0; atts[i]; i += 2) {
    if (strcmp(atts[i], "hidden") == 0) hidden = true;
  }
  if (hidden && f.visibleExcludedAt == 0) f.visibleExcludedAt = f.depth;
}

void XMLCALL onEnd(void* userData, const XML_Char*) {
  auto& f = *static_cast<Finder*>(userData);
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
    const uint32_t cp = utf8NextCodepoint(&ptr);
    const bool drawn = f.visibleExcludedAt == 0 && cp != ' ' && cp != '\t' && cp != '\r' && cp != '\n' && cp != 0xFEFF;
    if (drawn) {
      f.lastDrawn = f.next;
      f.anyDrawn = true;
      if (f.anchorSeen) {
        f.done = true;
        XML_StopParser(f.parser, XML_FALSE);
        return;
      }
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
