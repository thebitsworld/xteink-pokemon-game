#include "BookmarksUpload.h"

#include <ArduinoJson.h>
#include <HalStorage.h>
#include <JsonFileReader.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "JsonFileWriter.h"
#include "clippings/ClippingIdentity.h"
#include "sync/BookSyncFile.h"
#include "sync/BookmarkSync.h"

namespace BookmarksUpload {
namespace {
using BookmarkSyncState::Entries;
using BookmarkSyncState::Entry;
using BookmarkSyncState::State;
using Result = StatsUploadClient::Result;

constexpr const char* TAG = "BKSYNC";
constexpr const char* STAGING_PATH = "/.crosspoint/bookmark-sync.tmp";
constexpr size_t PAGE = 10;
constexpr size_t MAX_RESPONSE_BYTES = 24 * 1024;
constexpr unsigned MAX_PAGES = 100;       // tombstones stay on the server for good
constexpr uint16_t CHAPTER_PAGES = 10000;  // `pc`: Bookmark::progress sent as a page of this many

Result parseStaged(JsonDocument& json) {
  FsFile file;
  if (!Storage.openFileForRead(TAG, STAGING_PATH, file)) return Result::InvalidResponse;
  serialization::JsonFileReader reader(file);
  const auto error = deserializeJson(json, reader);
  const bool closed = file.close();
  if (error || reader.failed() || !closed) {
    LOG_ERR(TAG, "Cannot parse the bookmark list: %s", error.c_str());
    return error == DeserializationError::NoMemory ? Result::LowMemory : Result::InvalidResponse;
  }
  return Result::Ok;
}

bool stage(const JsonDocument& json) {
  FsFile file;
  if (json.overflowed() || !Storage.openFileForWrite(TAG, STAGING_PATH, file)) return false;
  JsonUploadWriter writer(file);
  const bool written = serializeJson(json, writer) == measureJson(json) && writer.finish() && file.sync();
  return file.close() && written;
}

struct Page {
  uint64_t cursor = 0;
  bool more = false;
};

Result fetchPage(StatsUploadClient& client, const std::string& document, const uint64_t cursor, const size_t limit) {
  char endpoint[112];
  snprintf(endpoint, sizeof(endpoint), "/api/v1/bookmarks/%s?cursor=%llu&limit=%u", document.c_str(),
           static_cast<unsigned long long>(cursor), static_cast<unsigned>(limit));
  return client.get(endpoint, STAGING_PATH, MAX_RESPONSE_BYTES);
}

// The fetched page into `entries` (null: only checks that the server has the list).
Result readPage(const uint64_t cursor, const size_t limit, Page& page, Entries* entries, bool* changed) {
  JsonDocument json;
  const auto parsed = parseStaged(json);
  if (parsed != Result::Ok) {
    // A web page answering every address with 200 is a server without the list, not a broken one.
    return !entries && parsed == Result::InvalidResponse ? Result::Unsupported : parsed;
  }
  if (json["sync_version"] != 2) return Result::Unsupported;
  if (!json["cursor"].is<uint64_t>() || !json["more"].is<bool>() || !json["items"].is<JsonArray>())
    return Result::InvalidResponse;
  page.cursor = json["cursor"].as<uint64_t>();
  page.more = json["more"].as<bool>();
  const auto items = json["items"].as<JsonArray>();
  if (items.size() > limit || page.cursor < cursor || (items.size() && page.cursor <= cursor) ||
      (page.more && !items.size()))
    return Result::InvalidResponse;
  if (!entries) return Result::Ok;
  for (const JsonObjectConst item : items) {
    Entry entry;
    const char* id = item["id"].as<const char*>();
    if (!BookmarkSyncState::validId(id)) continue;  // KOReader's plugin names its own "ko-..."
    memcpy(entry.id, id, sizeof(entry.id));
    if (item["deleted"].as<int>() != 0) {
      *changed = BookmarkSyncState::received(*entries, entry, true) || *changed;
      continue;
    }
    const char* xpath = item["xpath"].as<const char*>();
    const float percentage = item["percentage"] | -1.0f;
    char expected[17];
    if (!xpath || !xpath[0] || strlen(xpath) > BookmarkSyncState::MAX_XPATH || !std::isfinite(percentage) ||
        percentage < 0 || percentage > 1 || !bookmarkSyncIdentity(xpath, expected) || strcmp(expected, id) != 0)
      continue;
    entry.xpath = xpath;
    entry.percentage = percentage;
    entry.summary = item["name"].as<const char*>() && item["name"].as<const char*>()[0] ? item["name"] | ""
                                                                                        : item["summary"] | "";
    entry.summary.resize(utf8SafeTruncateBuffer(entry.summary.data(),
                                                static_cast<int>(std::min<size_t>(entry.summary.size(), 63))));
    const uint16_t pages = item["pc"] | uint16_t{0};
    if (item["si"].is<uint16_t>() && item["pp"].is<uint16_t>() && pages > 0) {
      entry.spine = item["si"].as<uint16_t>();
      entry.progress = std::min(static_cast<float>(item["pp"].as<uint16_t>()) / static_cast<float>(pages), 0.9999f);
    } else {
      entry.progress = -1.0f;  // looked up in the text when the book opens
    }
    *changed = BookmarkSyncState::received(*entries, entry, false) || *changed;
  }
  return Result::Ok;
}
}  // namespace

Result sync(const std::string& path, const std::string& document, const Cancel cancel, void* context) {
  StatsUploadClient::lastHttpCode = 0;
  if (document.size() != 32 || document.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
    return Result::InvalidResponse;
  const std::string cachePath = BookSyncFile::cachePathFor(path);
  char scope[17];
  char prepared[17];
  Entries entries;
  if (!BookmarkSync::scopeFor(document, scope) || !BookmarkSync::load(cachePath, prepared, entries) ||
      strcmp(scope, prepared) != 0)
    return Result::Skipped;
  entries = Entries{};  // not held during a request: the X3 / X4 need the heap for TLS

  ScopedCleanup cleanup{[] { Storage.remove(STAGING_PATH); }};
  StatsUploadClient client;
  Page page;
  // Asked before anything is sent: an older server takes the bookmarks and never gives deletions back.
  auto probed = fetchPage(client, document, 0, 1);
  if (probed == Result::Ok) probed = readPage(0, 1, page, nullptr, nullptr);
  if (probed != Result::Ok) return probed;

  const std::string endpoint = "/api/v1/bookmarks/" + document;
  bool any = false;
  // Deletions first, then what is new here, then the server's list.
  for (const State wanted : {State::Deleted, State::New}) {
    for (;;) {
      if (cancel && cancel(context)) return Result::Cancelled;
      std::vector<std::string> ids;
      {
        if (!BookmarkSync::load(cachePath, prepared, entries)) return Result::InvalidResponse;
        JsonDocument json;
        auto items = json["items"].to<JsonArray>();
        for (const auto& entry : entries) {
          if (ids.size() == PAGE) break;
          if (entry.state != wanted || std::find(ids.begin(), ids.end(), entry.id) != ids.end()) continue;
          ids.emplace_back(entry.id);
          auto item = items.add<JsonObject>();
          item["id"] = std::string(entry.id);  // a copy: a const array would be kept by address
          if (wanted == State::Deleted) {
            item["deleted"] = 1;
            continue;
          }
          item["xpath"] = entry.xpath;
          item["percentage"] = entry.percentage;
          item["summary"] = entry.summary;
          item["si"] = entry.spine;
          item["pc"] = CHAPTER_PAGES;
          item["pp"] = static_cast<uint16_t>(entry.progress * CHAPTER_PAGES + 0.5f);
          // No "name": this reader has no labels, and leaving it out keeps one given on another reader.
        }
        entries = Entries{};
        if (ids.empty()) break;
        if (!stage(json)) {
          LOG_ERR(TAG, "Cannot stage bookmarks");
          return Result::InvalidResponse;
        }
      }
      const auto result = client.putFile(endpoint.c_str(), STAGING_PATH, static_cast<unsigned>(ids.size()));
      if (result != Result::Ok) return result;
      if (!BookmarkSync::load(cachePath, prepared, entries)) return Result::InvalidResponse;
      for (const auto& id : ids) BookmarkSyncState::sent(entries, id.c_str());
      if (!BookmarkSync::save(cachePath, scope, entries)) return Result::InvalidResponse;
      any = true;
    }
  }
  client.close();

  bool changed = false;
  page = {};
  for (unsigned i = 0; i < MAX_PAGES; ++i) {
    if (cancel && cancel(context)) return Result::Cancelled;
    entries = Entries{};
    auto result = fetchPage(client, document, page.cursor, PAGE);
    if (result != Result::Ok) return result;
    if (!BookmarkSync::load(cachePath, prepared, entries)) return Result::InvalidResponse;
    bool pageChanged = false;
    result = readPage(page.cursor, PAGE, page, &entries, &pageChanged);
    if (result != Result::Ok) return result;
    if (pageChanged && !BookmarkSync::save(cachePath, scope, entries)) return Result::InvalidResponse;
    changed = changed || pageChanged;
    if (!page.more) return any || changed ? Result::Ok : Result::Skipped;
  }
  LOG_ERR(TAG, "Bookmark list longer than %u pages", MAX_PAGES);
  return Result::Ok;
}
}  // namespace BookmarksUpload
