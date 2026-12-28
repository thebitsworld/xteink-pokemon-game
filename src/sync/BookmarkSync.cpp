#include "BookmarkSync.h"

#include <Arduino.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <KOReaderCredentialStore.h>
#include <Logging.h>
#include <Memory.h>
#include <ProgressMapper.h>
#include <Utf8.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "BookSyncFile.h"
#include "BookmarkStore.h"
#include "SyncFiles.h"
#include "clippings/ClippingIdentity.h"

namespace BookmarkSync {
using BookmarkSyncState::Entries;
using BookmarkSyncState::Entry;
using BookmarkSyncState::Place;
using BookmarkSyncState::State;

namespace {
constexpr uint8_t VERSION = 1;
constexpr const char* FILE_NAME = "/bookmark-sync.bin";
constexpr size_t MAX_SUMMARY = 72;
// Finding a place reads its chapter: this many a sync, the rest at the next one.
constexpr size_t MAX_MAPPED_PER_SYNC = 48;
constexpr size_t MAX_LOOKED_UP_PER_OPEN = 8;
constexpr float NOT_FOUND = -2.0f;  // Entry::progress of an incoming bookmark whose text is not in this book
constexpr int FINE_PAGES = 10001;  // a chapter cut finely enough to carry Bookmark::progress

PositionCoordinateSpace coordinates() {
  return KOREADER_STORE.getMatchMethod() == DocumentMatchMethod::FILENAME ? PositionCoordinateSpace::SourceDocument
                                                                          : PositionCoordinateSpace::CurrentDocument;
}

std::string summaryOf(const Bookmark& bookmark) {
  std::string text = bookmark.snippet[0] ? bookmark.snippet : bookmark.chapterTitle;
  for (char& c : text)
    if (static_cast<unsigned char>(c) < 0x20) c = ' ';
  text.resize(utf8SafeTruncateBuffer(text.data(), static_cast<int>(std::min(text.size(), MAX_SUMMARY))));
  const size_t first = text.find_first_not_of(' ');
  if (first == std::string::npos) return {};
  return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

// The list is held in RAM as a whole. On an X3 with a book open there may be no room: then it is left alone.
bool roomToLoad(const std::string& path) {
  FsFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("BKSYNC", path, file)) return true;
  const size_t size = file.size();
  file.close();
  if (ESP.getFreeHeap() > size * 2 + 24 * 1024) return true;
  LOG_ERR("BKSYNC", "Not enough memory for the bookmark sync record (%u bytes)", static_cast<unsigned>(size));
  return false;
}

bool readEntry(SyncFiles::Reader& reader, Entry& entry) {
  uint8_t state = 0;
  if (!reader.pod(state) || state > static_cast<uint8_t>(State::IncomingDeleted) || !reader.pod(entry.spine) ||
      !reader.pod(entry.progress) || !reader.pod(entry.percentage) || !reader.read(entry.id, 16) ||
      !reader.string16(entry.xpath, BookmarkSyncState::MAX_XPATH) || !reader.string16(entry.summary, MAX_SUMMARY * 4))
    return false;
  entry.id[16] = '\0';
  entry.state = static_cast<State>(state);
  return BookmarkSyncState::validId(entry.id);
}

// The place of a bookmark that came without a chapter and page of its own (KOReader's plugin sends none).
bool lookUp(const std::shared_ptr<Epub>& epub, Entry& entry) {
  int guess = 0;
  std::sscanf(entry.xpath.c_str(), "/body/DocFragment[%d]", &guess);
  guess = std::clamp(guess - 1, 0, std::max(0, epub->getSpineItemsCount() - 1));
  const KOReaderPosition place{entry.xpath, entry.percentage};
  auto position = ProgressMapper::toCrossPoint(epub, place, guess, FINE_PAGES, coordinates());
  if (position.valid && position.spineIndex != guess)
    position = ProgressMapper::toCrossPoint(epub, place, position.spineIndex, FINE_PAGES, coordinates());
  if (!position.valid || position.spineIndex < 0 || position.spineIndex >= epub->getSpineItemsCount() ||
      position.totalPages < 1)
    return false;
  entry.spine = static_cast<uint16_t>(position.spineIndex);
  entry.progress =
      std::clamp(static_cast<float>(position.pageNumber) / static_cast<float>(position.totalPages), 0.0f, 0.9999f);
  return true;
}
// BookmarkStore cannot include this file: its host tests build without it.
struct RegisterHook {
  RegisterHook() { BookmarkStore::removeHook = &onRemoved; }
} registerHook;
}  // namespace

bool scopeFor(const std::string& document, char (&scope)[17]) {
  const std::string server = KOREADER_STORE.getBaseUrl();
  return bookmarkSyncIdentity(
      std::to_string(server.size()) + ":" + server + KOREADER_STORE.getUsername() + "#" + document, scope);
}

bool load(const std::string& cachePath, char (&scope)[17], Entries& entries) {
  entries.clear();
  scope[0] = '\0';
  if (cachePath.empty() || !roomToLoad(cachePath + FILE_NAME)) return false;
  SyncFiles::Reader reader((cachePath + FILE_NAME).c_str());
  uint8_t version = 0;
  uint16_t count = 0;
  if (reader.open() == SyncFiles::Reader::Source::None || !reader.pod(version) || version != VERSION ||
      !reader.read(scope, 16) || !reader.pod(count) || count > BookmarkSyncState::MAX_ENTRIES) {
    scope[0] = '\0';
    return false;
  }
  scope[16] = '\0';
  for (uint16_t i = 0; i < count; ++i) {
    Entry entry;
    if (!readEntry(reader, entry)) {
      entries.clear();
      scope[0] = '\0';
      return false;
    }
    entries.push_back(std::move(entry));
  }
  return true;
}

bool save(const std::string& cachePath, const char* scope, const Entries& entries) {
  if (cachePath.empty() || !Storage.exists(cachePath.c_str())) return false;
  SyncFiles::Writer writer((cachePath + FILE_NAME).c_str());
  bool ok = writer.open() && writer.pod(VERSION) && writer.write(scope, 16) &&
            writer.pod(static_cast<uint16_t>(entries.size()));
  for (const auto& entry : entries)
    ok = ok && writer.pod(static_cast<uint8_t>(entry.state)) && writer.pod(entry.spine) && writer.pod(entry.progress) &&
         writer.pod(entry.percentage) && writer.write(entry.id, 16) && writer.string16(entry.xpath) &&
         writer.string16(entry.summary);
  ok = ok && writer.commit();
  if (!ok) LOG_ERR("BKSYNC", "Cannot save the bookmark sync record");
  return ok;
}

bool prepare(const std::shared_ptr<Epub>& epub, const std::string& document, size_t* pending) {
  if (pending) *pending = 0;
  if (!epub || document.empty()) return false;
  char scope[17];
  if (!scopeFor(document, scope)) return false;

  BookmarkStore store;
  if (!store.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub") || !store.isWritable()) {
    // Never taken for "no bookmarks": that would let the server's copy decide alone.
    LOG_ERR("BKSYNC", "Bookmarks unreadable; not syncing them");
    return false;
  }
  const auto& bookmarks = store.getBookmarks();
  std::vector<Place> places;
  places.reserve(bookmarks.size());
  for (const auto& bookmark : bookmarks) places.push_back({bookmark.spineIndex, bookmark.progress});

  const std::string cachePath = epub->getCachePath();
  char savedScope[17];
  Entries entries;
  // Without the room for it the record must not be taken for a missing one: that would forget deletions.
  if (!roomToLoad(cachePath + FILE_NAME)) return false;
  load(cachePath, savedScope, entries);
  bool changed = strcmp(savedScope, scope) != 0;
  if (changed) BookmarkSyncState::scopeChanged(entries);
  changed = BookmarkSyncState::dropLost(entries, places) || changed;

  size_t mapped = 0;
  size_t left = 0;
  for (size_t i = 0; i < bookmarks.size(); ++i) {
    if (BookmarkSyncState::known(entries, places[i])) continue;
    if (mapped >= MAX_MAPPED_PER_SYNC || entries.size() >= BookmarkSyncState::MAX_ENTRIES) {
      ++left;
      continue;
    }
    ++mapped;
    const auto& bookmark = bookmarks[i];
    if (bookmark.spineIndex >= epub->getSpineItemsCount()) continue;
    const float progress = std::clamp(bookmark.progress, 0.0f, 1.0f);
    const CrossPointPosition position{bookmark.spineIndex,
                                      static_cast<int>(progress * static_cast<float>(FINE_PAGES - 1) + 0.5f),
                                      FINE_PAGES};
    const auto place = ProgressMapper::toKOReader(epub, position, coordinates());
    Entry entry;
    if (!place.valid || place.xpath.empty() || place.xpath.size() > BookmarkSyncState::MAX_XPATH ||
        !std::isfinite(place.percentage) || place.percentage < 0 || place.percentage > 1 ||
        !bookmarkSyncIdentity(place.xpath, entry.id)) {
      LOG_ERR("BKSYNC", "No place in the text for a bookmark in chapter %u", bookmark.spineIndex);
      continue;
    }
    entry.spine = bookmark.spineIndex;
    entry.progress = bookmark.progress;
    entry.percentage = place.percentage;
    entry.xpath = place.xpath;
    entry.summary = summaryOf(bookmark);
    BookmarkSyncState::add(entries, std::move(entry));
    changed = true;
  }
  if (left) LOG_INF("BKSYNC", "%u bookmarks wait for the next sync", static_cast<unsigned>(left));
  if (changed && !save(cachePath, scope, entries)) return false;
  if (pending) *pending = std::count_if(entries.begin(), entries.end(), BookmarkSyncState::toSend);
  return true;
}

bool prepare(const std::string& bookPath, const std::string& document, size_t* pending) {
  if (pending) *pending = 0;
  if (!FsHelpers::hasEpubExtension(bookPath)) return false;
  std::shared_ptr<Epub> epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
  if (!epub || !epub->load(true, true, Epub::XLocationLoadMode::Immediate, true)) {
    LOG_ERR("BKSYNC", "Cannot load the book for its bookmarks");
    return false;
  }
  return prepare(epub, document, pending);
}

void applyIncoming(const std::shared_ptr<Epub>& epub) {
  if (!epub) return;
  const std::string cachePath = epub->getCachePath();
  if (!Storage.exists((cachePath + FILE_NAME).c_str())) return;
  char scope[17];
  Entries entries;
  if (!load(cachePath, scope, entries) || std::none_of(entries.begin(), entries.end(), BookmarkSyncState::toApply))
    return;

  BookmarkStore store;
  if (!store.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub") || !store.isWritable()) return;
  std::vector<Bookmark> remove;
  std::vector<Bookmark> add;
  std::vector<size_t> added;
  size_t lookedUp = 0;
  bool gaveUp = false;
  for (size_t i = 0; i < entries.size(); ++i) {
    auto& entry = entries[i];
    if (entry.state == State::IncomingDeleted) {
      Bookmark bookmark{};
      bookmark.spineIndex = entry.spine;
      bookmark.progress = entry.progress;
      remove.push_back(bookmark);
    } else if (entry.state == State::Incoming) {
      // A negative place: only the text position came.
      if (entry.progress < 0) {
        if (entry.progress <= NOT_FOUND || lookedUp >= MAX_LOOKED_UP_PER_OPEN) continue;
        ++lookedUp;
        if (!lookUp(epub, entry)) {
          entry.progress = NOT_FOUND;
          gaveUp = true;
          continue;
        }
      }
      if (entry.spine >= epub->getSpineItemsCount()) continue;
      Bookmark bookmark{};
      bookmark.spineIndex = entry.spine;
      bookmark.progress = entry.progress;
      const int toc = epub->getTocIndexForSpineIndex(entry.spine);
      snprintf(bookmark.chapterTitle, sizeof(bookmark.chapterTitle), "%s",
               toc >= 0 ? epub->getTocItem(toc).title.c_str() : "");
      bookmark.chapterTitle[utf8SafeTruncateBuffer(bookmark.chapterTitle,
                                                   static_cast<int>(strlen(bookmark.chapterTitle)))] = '\0';
      snprintf(bookmark.snippet, sizeof(bookmark.snippet), "%s", entry.summary.c_str());
      bookmark.snippet[utf8SafeTruncateBuffer(bookmark.snippet, static_cast<int>(strlen(bookmark.snippet)))] = '\0';
      add.push_back(bookmark);
      added.push_back(i);
    }
  }
  if (remove.empty() && add.empty()) {
    if (gaveUp) save(cachePath, scope, entries);
    return;
  }
  if (!store.applySynced(remove, add)) {
    LOG_ERR("BKSYNC", "Cannot store synced bookmarks; trying again at the next open");
    return;
  }
  for (const size_t i : added) {
    entries[i].state = State::Synced;
    entries[i].summary.clear();
  }
  std::erase_if(entries, [](const Entry& e) { return e.state == State::IncomingDeleted; });
  // Not saved: the same changes are made again at the next open, which finds them done.
  save(cachePath, scope, entries);
  LOG_INF("BKSYNC", "Bookmarks from the server: %u added, %u removed", static_cast<unsigned>(add.size()),
          static_cast<unsigned>(remove.size()));
}

void onRemoved(const BookmarkStore& store, const Bookmark* bookmarks, const size_t count) {
  if (!count || store.loadedBookType() != "epub") return;
  const std::string cachePath = BookSyncFile::cachePathFor(store.loadedBookPath());
  if (cachePath.empty() || !Storage.exists((cachePath + FILE_NAME).c_str())) return;  // never synced
  char scope[17];
  Entries entries;
  if (!load(cachePath, scope, entries)) return;
  bool changed = false;
  for (size_t i = 0; i < count; ++i)
    changed = BookmarkSyncState::removed(entries, {bookmarks[i].spineIndex, bookmarks[i].progress}) || changed;
  if (changed) save(cachePath, scope, entries);
}
}  // namespace BookmarkSync
