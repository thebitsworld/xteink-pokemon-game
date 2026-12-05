#include "AudiobookLibrary.h"

#if CROSSINK_AUDIOBOOK

#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>

namespace audiobook {
namespace {
constexpr size_t MAX_BOOKS = 200;
constexpr size_t MAX_CHAPTERS = 2000;
constexpr size_t MAX_PROGRESS_BYTES = 64 * 1024;

bool isDirectory(const char* path) {
  HalFile dir = Storage.open(path);
  const bool ok = dir && dir.isDirectory();
  if (dir) dir.close();
  return ok;
}
}  // namespace

std::string audiobooksRoot() {
  // FAT ignores case, so on the card the first finds either spelling; the simulator's folder does not.
  if (isDirectory("/audiobooks")) return "/audiobooks";
  if (isDirectory("/Audiobooks")) return "/Audiobooks";
  return {};
}

std::vector<std::string> chapterFiles(const std::string& folderPath) {
  std::vector<std::string> names;
  HalFile dir = Storage.open(folderPath.c_str());
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return names;
  }
  char name[256];
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (!file.isDirectory()) {
      file.getName(name, sizeof(name));
      if (isMp3Name(name) && names.size() < MAX_CHAPTERS) names.emplace_back(name);
    }
    file.close();
  }
  dir.close();
  FsHelpers::sortFileList(names);
  return names;
}

std::vector<BookEntry> scanBooks() {
  std::vector<BookEntry> books;
  const std::string root = audiobooksRoot();
  if (root.empty()) return books;
  std::vector<std::string> folders;
  HalFile dir = Storage.open(root.c_str());
  if (!dir) return books;
  char name[256];
  for (auto file = dir.openNextFile(); file; file = dir.openNextFile()) {
    if (file.isDirectory()) {
      file.getName(name, sizeof(name));
      if (name[0] != '.' && folders.size() < MAX_BOOKS) folders.emplace_back(name);
    }
    file.close();
  }
  dir.close();
  FsHelpers::sortFileList(folders);
  for (const auto& folder : folders) {
    BookEntry entry;
    entry.folder = folder;
    entry.path = root + "/" + folder;
    entry.chapters = static_cast<uint16_t>(chapterFiles(entry.path).size());
    if (entry.chapters > 0) books.push_back(std::move(entry));
  }
  LOG_INF("ABK", "%u audiobook(s) in %s", static_cast<unsigned>(books.size()), root.c_str());
  return books;
}

std::vector<BookProgress> loadAllProgress() {
  std::string text;
  if (!Storage.exists(PROGRESS_FILE) || !Storage.readFileToString("ABK", PROGRESS_FILE, MAX_PROGRESS_BYTES, text)) {
    return {};
  }
  return parseProgress(text);
}

bool saveAllProgress(const std::vector<BookProgress>& books) {
  Storage.ensureDirectoryExists("/.crosspoint");
  const std::string text = formatProgress(books);
  if (!Storage.writeFile(PROGRESS_FILE, String(text.c_str()))) {
    LOG_ERR("ABK", "Cannot save %s", PROGRESS_FILE);
    return false;
  }
  return true;
}

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
