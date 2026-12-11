#include "NotesExport.h"

#include <Arduino.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <Logging.h>
#include <ReaderNotes.h>
#include <Utf8.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <unordered_set>
#include <vector>

#include "BookmarkStore.h"
#include "ClippingStore.h"
#include "CrossPointSettings.h"

namespace notesexport {
namespace {

// Kindle clippings carry no place in the EPUB: they are kept at the book's start under this chapter name (with the
// Kindle page or location after it), and the Markdown shows no page for them.
constexpr const char kKindleChapter[] = "Kindle";
constexpr size_t kMaxLineBytes = 8192;
constexpr size_t kMaxGroups = 128;

bool busy = false;  // the hooks do nothing while an export or import runs (or re-enters)

std::string markdownPathFor(const std::string& title) {
  return std::string(NOTES_DIR) + "/" + readernotes::markdownFileName(title);
}

std::string fileStem(const std::string& path) {
  std::string name = path.substr(path.find_last_of('/') + 1);
  const size_t dot = name.find_last_of('.');
  if (dot != std::string::npos && dot > 0) name.resize(dot);
  return name;
}

bool put(FsFile& file, const std::string& text) {
  return text.empty() || file.write(text.data(), text.size()) == text.size();
}

bool isKindleChapter(const char* chapter) { return strncmp(chapter, kKindleChapter, sizeof(kKindleChapter) - 1) == 0; }

void onClippingsChanged(const ClippingStore& store) {
  if (busy || store.loadedBookPath().empty()) return;
  writeForBook(store.loadedBookPath(), "epub", store.loadedTitle(), store.loadedAuthor());
}

void onBookmarksChanged(const BookmarkStore& store) {
  if (busy || store.loadedBookPath().empty()) return;
  writeForBook(store.loadedBookPath(), store.loadedBookType(), store.loadedTitle(), store.loadedAuthor());
}

// The shared stores call these after a change (they cannot include this file: their host tests build without it).
struct RegisterHooks {
  RegisterHooks() {
    ClippingStore::changeHook = &onClippingsChanged;
    BookmarkStore::changeHook = &onBookmarksChanged;
  }
} registerHooks;

struct BusyScope {
  bool previous;
  BusyScope() : previous(busy) { busy = true; }
  ~BusyScope() { busy = previous; }
};

// Lines of a file, each with the offset where it starts; lines longer than kMaxLineBytes are cut.
class LineReader {
 public:
  explicit LineReader(FsFile& file) : file(file) {}
  bool seek(uint32_t offset) {
    head = fill = 0;
    filePos = offset;
    return file.seek(offset);
  }
  // Where the next line starts.
  uint32_t position() const { return filePos - static_cast<uint32_t>(fill - head); }
  bool next(std::string& line, uint32_t& start) {
    line.clear();
    start = position();
    bool any = false;
    for (;;) {
      if (head == fill) {
        const int n = file.read(buffer, sizeof(buffer));
        if (n <= 0) return any;
        head = 0;
        fill = static_cast<size_t>(n);
        filePos += static_cast<uint32_t>(n);
      }
      any = true;
      const char* begin = buffer + head;
      const void* nl = memchr(begin, '\n', fill - head);
      const size_t take = nl ? static_cast<size_t>(static_cast<const char*>(nl) - begin) : fill - head;
      if (line.size() < kMaxLineBytes) line.append(begin, std::min(take, kMaxLineBytes - line.size()));
      head += take;
      if (nl) {
        ++head;
        return true;
      }
    }
  }

 private:
  FsFile& file;
  char buffer[512];
  size_t head = 0;
  size_t fill = 0;
  uint32_t filePos = 0;
};

struct Group {
  std::string title;
  std::string author;
  uint32_t first = UINT32_MAX;
  uint32_t last = 0;
  std::string path;     // the EPUB on the card, empty when none matched
  std::string libTitle;  // its title and author as the reader knows them
  std::string libAuthor;
};

Group* groupFor(std::vector<Group>& groups, const readernotes::KindleEntry& entry) {
  for (auto& g : groups)
    if (g.title == entry.title && g.author == entry.author) return &g;
  if (groups.size() >= kMaxGroups) return nullptr;
  groups.push_back({entry.title, entry.author});
  return &groups.back();
}

void matchGroup(Group& g, const std::string& title, const std::string& author, const std::string& path) {
  if (!g.path.empty() || !FsHelpers::isEpubReaderBook(path)) return;
  if (!readernotes::kindleBookMatches(g.title, g.author, title, author)) return;
  g.path = path;
  g.libTitle = title.empty() ? fileStem(path) : title;
  g.libAuthor = author;
}

void matchBooks(std::vector<Group>& groups) {
  library::LibraryIndexFile index;
  if (index.open(library::libraryIndexPath())) {
    library::ClixRecord record;
    std::string title, author, path;
    for (uint16_t i = 0; i < index.bookCount(); ++i) {
      if (!index.readRecord(i, record) || !index.readDisplayText(record, title, author)) continue;
      for (auto& g : groups) {
        if (!g.path.empty() || !readernotes::kindleBookMatches(g.title, g.author, title, author)) continue;
        if (!index.readPath(record, path)) break;
        matchGroup(g, title, author, path);
      }
      if ((i & 63) == 63) delay(1);
    }
  } else {
    LOG_INF("NOTES", "No Library index: matching only books with saved clippings or bookmarks");
  }
  // Books with saved clippings or bookmarks (their titles come from the EPUB's own metadata).
  std::vector<ClippedBookEntry> clipped;
  ClippingStore::getAllClippedBooks(clipped);
  for (const auto& b : clipped)
    for (auto& g : groups) matchGroup(g, b.bookTitle, b.bookAuthor, b.bookPath);
  std::vector<BookmarkedBookEntry> marked;
  BookmarkStore::getAllBookmarkedBooks(marked);
  for (const auto& b : marked)
    for (auto& g : groups) matchGroup(g, b.bookTitle, b.bookAuthor, b.bookPath);
}

// The passages of one book (the records of `g`), into its clippings.
void importGroup(FsFile& file, const Group& g, ImportResult& result) {
  ClippingStore store;
  if (!store.loadForBook(g.path, g.libTitle, g.libAuthor, "epub")) {
    LOG_ERR("NOTES", "Cannot load clippings of %s", g.path.c_str());
    return;
  }
  std::unordered_set<uint32_t> saved;
  std::string text;
  for (size_t i = 0; i < store.clippingCount(); ++i)
    if (store.readClippingText(i, text)) saved.insert(readernotes::passageKey(text));

  const int offsetSeconds = utcOffsetMinutes() * 60;
  bool full = false;
  const auto add = [&](readernotes::KindleEntry& e) {
    if (e.kind == readernotes::KindleKind::Bookmark || e.text.empty()) return;
    // Cut as the store will, so the key matches the copy kept there.
    e.text.resize(utf8SafeTruncateBuffer(e.text.data(), static_cast<int>(std::min(e.text.size(), CLIPPING_TEXT_MAX))));
    const uint32_t key = readernotes::passageKey(e.text);
    if (saved.count(key)) {
      ++result.duplicates;
      return;
    }
    if (full) {
      ++result.full;
      return;
    }
    char chapter[CLIPPING_CHAPTER_TITLE_MAX];
    if (e.page > 0) {
      snprintf(chapter, sizeof(chapter), "%s - %s %d", kKindleChapter, tr(STR_NOTEFILES_PAGE_ABBR), e.page);
    } else if (e.locStart > 0) {
      snprintf(chapter, sizeof(chapter), "%s - loc. %d", kKindleChapter, e.locStart);
    } else {
      snprintf(chapter, sizeof(chapter), "%s", kKindleChapter);
    }
    uint32_t when = 0;
    if (e.localTime > 0) {
      const int64_t utc = static_cast<int64_t>(e.localTime) - offsetSeconds;
      if (utc >= 946684800LL && utc <= static_cast<int64_t>(UINT32_MAX)) when = static_cast<uint32_t>(utc);
    }
    const auto r = store.addNote(0, 0, 1, chapter, e.text, when);
    if (r == ClippingStore::AddResult::Added) {
      saved.insert(key);
      ++result.added;
    } else if (r == ClippingStore::AddResult::LimitReached) {
      full = true;
      ++result.full;
    }
  };

  LineReader reader(file);
  if (!reader.seek(g.first)) return;
  readernotes::KindleParser parser;
  parser.setMaxTextBytes(CLIPPING_TEXT_MAX + 64);
  readernotes::KindleNoteMerger merger;
  readernotes::KindleEntry entry, out;
  std::string line;
  uint32_t lineStart = 0, recordStart = g.first;
  unsigned lines = 0;
  bool more = true;
  while (more && recordStart <= g.last) {
    more = reader.next(line, lineStart);
    const bool done = more ? parser.feedLine(line, entry) : parser.finish(entry);
    if (done) {
      if (entry.title == g.title && entry.author == g.author) {
        entry.offset = recordStart;
        if (merger.push(std::move(entry), out)) add(out);
      }
      recordStart = reader.position();
    }
    if ((++lines & 127) == 0) delay(1);
  }
  if (merger.flush(out)) add(out);
}

}  // namespace

int utcOffsetMinutes() { return (static_cast<int>(std::min<uint8_t>(SETTINGS.clockUtcOffsetQ, 104)) - 48) * 15; }

bool writeForBook(const std::string& bookPath, const std::string& bookType, const std::string& title,
                  const std::string& author) {
  if (bookPath.empty()) return false;
  BusyScope scope;

  ClippingStore clipStore;
  const ClippingStore* clips = nullptr;
  if (bookType == "epub") {
    if (CLIPPINGS.isLoaded() && CLIPPINGS.loadedBookPath() == bookPath) {
      clips = &CLIPPINGS;
    } else if (ClippingStore::hasStoredStateForFilePath(bookPath, "epub") &&
               clipStore.loadForBook(bookPath, title, author, "epub")) {
      clips = &clipStore;
    }
  }
  BookmarkStore markStore;
  const BookmarkStore* marks = nullptr;
  if (BOOKMARKS.isWritable() && BOOKMARKS.loadedBookPath() == bookPath) {
    marks = &BOOKMARKS;
  } else if (BookmarkStore::hasStoredStateForFilePath(bookPath, bookType) &&
             markStore.loadForBook(bookPath, title, author, bookType)) {
    marks = &markStore;
  }

  const std::string bookTitle = !title.empty() ? title : fileStem(bookPath);
  const std::string mdPath = markdownPathFor(bookTitle);
  const size_t clipCount = clips ? clips->clippingCount() : 0;
  const size_t markCount = marks ? marks->getBookmarks().size() : 0;
  if (clipCount == 0 && markCount == 0) {
    if (Storage.exists(mdPath.c_str())) Storage.remove(mdPath.c_str());
    return true;
  }

  Storage.mkdir(NOTES_DIR);
  const std::string tmpPath = mdPath + ".tmp";
  FsFile file;
  if (!Storage.openFileForWrite("NOTES", tmpPath, file)) {
    LOG_ERR("NOTES", "Cannot write %s", tmpPath.c_str());
    return false;
  }
  bool ok = put(file, readernotes::markdownHeader(bookTitle, author));

  if (clipCount > 0) {
    // In book order (spine item, page), then by when they were saved.
    std::vector<uint16_t> order(clipCount);
    for (size_t i = 0; i < clipCount; ++i) order[i] = static_cast<uint16_t>(i);
    const auto& all = clips->getClippings();
    std::stable_sort(order.begin(), order.end(), [&all](const uint16_t a, const uint16_t b) {
      const Clipping& x = all[a];
      const Clipping& y = all[b];
      if (x.spineIndex != y.spineIndex) return x.spineIndex < y.spineIndex;
      if (x.startPage != y.startPage) return x.startPage < y.startPage;
      return x.timestamp < y.timestamp;
    });
    ok = ok && put(file, readernotes::markdownSection(tr(STR_CLIPPINGS)));
    const int offset = utcOffsetMinutes();
    std::string text;
    for (const uint16_t i : order) {
      if (!ok) break;
      const Clipping& c = all[i];
      if (!clips->readClippingText(i, text)) continue;
      readernotes::Highlight h;
      h.chapter = c.chapterTitle;
      h.page = isKindleChapter(c.chapterTitle) ? 0 : c.startPage + 1;
      h.unixTime = clippingUnixTimestamp(c.timestamp);
      h.utcOffsetMinutes = offset;
      h.text = text;
      ok = put(file, readernotes::markdownHighlight(h, tr(STR_NOTEFILES_NOTE), tr(STR_NOTEFILES_PAGE_ABBR)));
    }
  }

  if (markCount > 0 && ok) {
    ok = put(file, readernotes::markdownSection(tr(STR_BOOKMARKS)));
    for (const Bookmark& b : marks->getBookmarks()) {
      if (!ok) break;
      readernotes::Bookmark m;
      m.chapter = b.chapterTitle;
      m.percent = b.progress >= 0.0f ? static_cast<int>(std::lround(b.progress * 100.0)) : -1;
      m.snippet = b.snippet;
      ok = put(file, readernotes::markdownBookmark(m));
    }
  }

  const bool closed = file.close();
  if (!ok || !closed) {
    LOG_ERR("NOTES", "Writing %s failed", tmpPath.c_str());
    Storage.remove(tmpPath.c_str());
    return false;
  }
  if (Storage.exists(mdPath.c_str()) && !Storage.remove(mdPath.c_str())) {
    Storage.remove(tmpPath.c_str());
    return false;
  }
  return Storage.rename(tmpPath.c_str(), mdPath.c_str());
}

ExportResult exportAll() {
  BusyScope scope;
  ExportResult result;
  struct Book {
    std::string path, type, title, author;
  };
  std::vector<Book> books;
  {
    std::vector<ClippedBookEntry> clipped;
    ClippingStore::getAllClippedBooks(clipped);
    for (auto& b : clipped) books.push_back({b.bookPath, b.bookType, b.bookTitle, b.bookAuthor});
  }
  {
    std::vector<BookmarkedBookEntry> marked;
    BookmarkStore::getAllBookmarkedBooks(marked);
    for (auto& b : marked) {
      const bool known = std::any_of(books.begin(), books.end(),
                                     [&b](const Book& x) { return x.path == b.bookPath && x.type == b.bookType; });
      if (!known) books.push_back({b.bookPath, b.bookType, b.bookTitle, b.bookAuthor});
    }
  }
  for (const auto& b : books) {
    if (writeForBook(b.path, b.type, b.title, b.author)) {
      ++result.books;
    } else {
      ++result.failed;
    }
    delay(1);
  }
  return result;
}

std::string findKindleClippingsFile() {
  for (const char* path : {"/My Clippings.txt", "/documents/My Clippings.txt"})
    if (Storage.exists(path)) return path;
  return {};
}

ImportResult importKindle(const std::string& clippingsPath) {
  BusyScope scope;
  ImportResult result;
  // The shared store must not keep an index that the import rewrites under it.
  if (CLIPPINGS.isLoaded()) CLIPPINGS.unload();

  FsFile file;
  if (!Storage.openFileForRead("NOTES", clippingsPath, file)) return result;
  result.opened = true;

  // Pass 1: which books, and where their records lie in the file.
  std::vector<Group> groups;
  bool tooManyBooks = false;
  {
    LineReader reader(file);
    readernotes::KindleParser parser;
    parser.setMaxTextBytes(64);  // only titles matter here
    readernotes::KindleEntry entry;
    std::string line;
    uint32_t lineStart = 0, recordStart = 0;
    unsigned lines = 0;
    bool more = true;
    while (more) {
      more = reader.next(line, lineStart);
      const bool done = more ? parser.feedLine(line, entry) : parser.finish(entry);
      if (done) {
        if (Group* g = groupFor(groups, entry)) {
          g->first = std::min(g->first, recordStart);
          g->last = std::max(g->last, recordStart);
        } else {
          tooManyBooks = true;
        }
        recordStart = reader.position();
      }
      if ((++lines & 127) == 0) delay(1);
    }
  }
  if (tooManyBooks) LOG_ERR("NOTES", "More than %u books in %s: the rest are left out", static_cast<unsigned>(kMaxGroups), clippingsPath.c_str());

  matchBooks(groups);
  for (const auto& g : groups) {
    if (g.path.empty()) {
      ++result.unmatchedBooks;
      continue;
    }
    importGroup(file, g, result);
    writeForBook(g.path, "epub", g.libTitle, g.libAuthor);
  }
  file.close();
  LOG_INF("NOTES", "Kindle import from %s: %d added, %d duplicates, %d books not found, %d over the limit",
          clippingsPath.c_str(), result.added, result.duplicates, result.unmatchedBooks, result.full);
  return result;
}

}  // namespace notesexport
