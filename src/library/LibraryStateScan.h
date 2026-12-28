#pragma once
// xteink-pokemon (PLAN 220): fills tab_screens::libraryStates() from the card for the Library tab and the search
// screen, in short steps on the main loop. One listing of /.crosspoint tells which books were never opened; only the
// others' stats are read. After the first pass only the books that changed are looked up.
#include <HalStorage.h>
#include <LibraryIndexFile.h>

#include <memory>

#include "util/LibraryBookStates.h"

namespace library_scan {

class LibraryStateScan {
 public:
  // The screen's open index. True when every book's state is known already.
  bool begin(library::LibraryIndexFile& index, uint32_t indexGeneration);
  // Works for about `budgetMs`. True once every book's state is known.
  bool step(library::LibraryIndexFile& index, uint32_t budgetMs);
  // The table can no longer be trusted (another screen's change, a file came or went): begin() again.
  bool stale() const;
  // Books still to look up, for the "checking" note.
  static int left() { return static_cast<int>(tab_screens::libraryStates().pending().all()); }
  // The screen closes. Readers without PSRAM keep only a small table.
  void end();

 private:
  static constexpr uint32_t LIST_FOLDERS_FROM = 8;  // for fewer books than this a look at each is cheaper

  bool listFolders(uint32_t startedAt, uint32_t budgetMs);
  void look(library::LibraryIndexFile& index, uint16_t ordinal);
  void stopListing();

  uint32_t generation = 0;
  bool running = false;
  bool listing = false;
  HalFile root;
  std::unique_ptr<tab_screens::CacheFolderSet> folders;
  uint32_t row = 0;
  std::string name, path;
  // For the log
  uint32_t books = 0, lookups = 0, listed = 0, busyMs = 0;
};

}  // namespace library_scan
