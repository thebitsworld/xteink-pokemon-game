#include "LibraryStateScan.h"

#include <Arduino.h>
#include <LibraryFileTypes.h>
#include <Logging.h>
#include <Memory.h>

#include <functional>

#include "activities/home/BookActions.h"
#include "activities/home/RecentBookProgress.h"

namespace library_scan {
namespace {
using tab_screens::BookKind;
using tab_screens::BookState;
using tab_screens::CacheFolder;

constexpr uint32_t KEEP_WITHOUT_PSRAM = 1024;  // books; 2 KB while a book is read

BookKind kindOf(const std::string& name) {
  switch (library::fileTypeFor(name)) {
    case library::FileEpub:
      return BookKind::Epub;
    case library::FileXtc:
      return BookKind::Xtc;
    case library::FileTxt:
      return BookKind::Txt;
    case library::FileMarkdown:
      return BookKind::Markdown;
    default:
      return BookKind::Other;
  }
}
}  // namespace

bool LibraryStateScan::begin(library::LibraryIndexFile& index, const uint32_t indexGeneration) {
  auto& states = tab_screens::libraryStates();
  const auto now = RecentBookProgress::listRevisions();
  generation = indexGeneration;
  stopListing();
  row = 0;
  books = lookups = listed = busyMs = 0;
  if (!states.open(generation, index.isOpen() ? index.bookCount() : 0, now.epoch, now.paths)) {
    LOG_ERR("LIB", "No memory for the read state of %u books", static_cast<unsigned>(index.bookCount()));
    running = false;
    return true;  // the lists stay empty rather than counting without end
  }
  const auto pending = states.pending();
  running = pending.all() > 0;
  if (pending.recheck > 0 || pending.unknown > LIST_FOLDERS_FROM) {
    folders = makeUniqueNoThrow<tab_screens::CacheFolderSet>();
    root = folders ? Storage.open("/.crosspoint") : HalFile();
    listing = folders && root && root.isDirectory();
    if (!listing) {
      stopListing();
      states.confirmUnread(nullptr);
    }
  }
  return !running;
}

bool LibraryStateScan::stale() const {
  const auto now = RecentBookProgress::listRevisions();
  auto& states = tab_screens::libraryStates();
  return !states.current(generation, now.epoch, now.paths) || (!running && states.next(0) >= 0);
}

void LibraryStateScan::stopListing() {
  if (root) root.close();
  root = HalFile();
  folders.reset();
  listing = false;
}

// True when the listing is complete (or gave up).
bool LibraryStateScan::listFolders(const uint32_t startedAt, const uint32_t budgetMs) {
  char entryName[64];
  while (millis() - startedAt < budgetMs) {
    HalFile entry = root.openNextFile();
    if (!entry) {
      const bool failed = root.iterationFailed() || root.allocationFailed();
      root.close();
      listing = false;
      if (failed) {
        LOG_ERR("LIB", "Cannot list the cache folders; looking each book up");
        folders.reset();
      }
      tab_screens::libraryStates().confirmUnread(folders.get());
      return true;
    }
    if (entry.isDirectory()) {
      entry.getName(entryName, sizeof(entryName));
      folders->add(CacheFolder::parse(entryName));
      ++listed;
    }
    entry.close();
  }
  return false;
}

void LibraryStateScan::look(library::LibraryIndexFile& index, const uint16_t ordinal) {
  auto& states = tab_screens::libraryStates();
  const uint32_t before = states.changes();
  library::ClixRecord record{};
  if (!index.readRecord(ordinal, record) || !index.readName(record, name)) {
    states.putBroken(ordinal);
    return;
  }
  ++books;
  const BookKind kind = kindOf(name);
  if (kind != BookKind::Epub && kind != BookKind::Xtc) {
    states.put(ordinal, kind, BookState::Unread, true, 0, before);
    return;
  }
  CacheFolder folder;
  folder.valid = true;
  folder.xtc = kind == BookKind::Xtc;
  bool havePath = false;
  if (folder.xtc) {
    havePath = index.readPath(record, path);
    if (havePath) folder.number = std::hash<std::string>{}(path);
  }
  if (folder.xtc ? !havePath : !index.readPathHash(record, folder.number)) {
    states.putBroken(ordinal);
    return;
  }
  bool maybe = !folders || folders->mayHave(folder);
  if (!maybe && !folder.xtc && folders->mayHaveLegacy()) {
    // Folders named by an older firmware
    havePath = index.readPath(record, path);
    CacheFolder legacy = folder;
    if (havePath) legacy.number = std::hash<std::string>{}(path);
    maybe = !havePath || folders->mayHave(legacy);
  }
  if (!maybe) {
    states.put(ordinal, kind, BookState::Unread, true, folder.tag(), before);
    return;
  }
  if (!havePath && !index.readPath(record, path)) {
    states.putBroken(ordinal);
    return;
  }
  ++lookups;
  bool unsure = false;
  const auto state = BookActions::readStateForList(path, &unsure);
  states.put(ordinal, kind,
             state == BookActions::ListReadState::Unread     ? BookState::Unread
             : state == BookActions::ListReadState::Finished ? BookState::Finished
                                                             : BookState::Opened,
             !unsure, folder.tag(), before);
}

bool LibraryStateScan::step(library::LibraryIndexFile& index, const uint32_t budgetMs) {
  if (!running) return true;
  const uint32_t startedAt = millis();
  auto& states = tab_screens::libraryStates();
  if (!listing || listFolders(startedAt, budgetMs)) {
    while (millis() - startedAt < budgetMs) {
      int next = states.next(row);
      if (next < 0 && row > 0) next = states.next(0);  // changed behind the pass
      if (next < 0) {
        running = false;
        break;
      }
      look(index, static_cast<uint16_t>(next));
      row = static_cast<uint32_t>(next) + 1;
    }
  }
  busyMs += millis() - startedAt;
  if (!running) {
    LOG_INF("LIB", "Read states: %u books, %u folders listed, %u books looked up on the card, %u ms",
            static_cast<unsigned>(books), static_cast<unsigned>(listed), static_cast<unsigned>(lookups),
            static_cast<unsigned>(busyMs));
    stopListing();
  }
  return !running;
}

void LibraryStateScan::end() {
  stopListing();
  running = false;
  if (ESP.getPsramSize() == 0) tab_screens::libraryStates().close(KEEP_WITHOUT_PSRAM);
}

}  // namespace library_scan
