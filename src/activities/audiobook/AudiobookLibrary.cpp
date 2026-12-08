#include "AudiobookLibrary.h"

#if CROSSINK_AUDIOBOOK

#include <Bitmap.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Id3Tags.h>
#include <JpegToBmpConverter.h>
#include <Logging.h>
#include <PngToBmpConverter.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <new>

#include "audio/AudiobookFileSource.h"

namespace audiobook {
namespace {
constexpr size_t MAX_BOOKS = 200;
constexpr size_t MAX_CHAPTERS = 2000;
constexpr size_t MAX_PROGRESS_BYTES = 64 * 1024;
constexpr size_t MAX_META_BYTES = 1024;
constexpr uint32_t MAX_PICTURE_BYTES = 4 * 1024 * 1024;
constexpr size_t COPY_CHUNK = 4096;
constexpr const char* CACHE_ROOT = "/.crosspoint/audiobooks";

bool isDirectory(const char* path) {
  HalFile dir = Storage.open(path);
  const bool ok = dir && dir.isDirectory();
  if (dir) dir.close();
  return ok;
}

// The book's cache folder: FNV-1a of its path.
std::string cacheDir(const std::string& folderPath) {
  uint32_t hash = 2166136261u;
  for (const char c : folderPath) {
    hash ^= static_cast<uint8_t>(c);
    hash *= 16777619u;
  }
  char name[16];
  std::snprintf(name, sizeof(name), "%08lx", static_cast<unsigned long>(hash));
  return std::string(CACHE_ROOT) + "/" + name;
}

bool ensureCacheDir(const std::string& dir) {
  Storage.ensureDirectoryExists("/.crosspoint");
  Storage.ensureDirectoryExists(CACHE_ROOT);
  return Storage.ensureDirectoryExists(dir.c_str());
}

// Copies `length` bytes at `offset` of `from` into the file `to`.
bool copyRange(const std::string& from, const uint64_t offset, const uint32_t length, const std::string& to) {
  FileSource source;
  if (!source.open(from)) return false;
  HalFile out;
  if (!Storage.openFileForWrite("ABK", to, out)) return false;
  std::unique_ptr<uint8_t[]> buffer(new (std::nothrow) uint8_t[COPY_CHUNK]);
  bool ok = buffer != nullptr;
  for (uint32_t done = 0; ok && done < length;) {
    const size_t n = std::min<uint32_t>(COPY_CHUNK, length - done);
    ok = readExact(source, offset + done, buffer.get(), n) && out.write(buffer.get(), n) == n;
    done += n;
  }
  out.close();
  if (!ok) Storage.remove(to.c_str());
  return ok;
}

bool convertCover(const std::string& imagePath, const bool png, const std::string& thumbPath, const int width,
                  const int height) {
  HalFile image;
  if (!Storage.openFileForRead("ABK", imagePath, image)) return false;
  HalFile thumb;
  if (!Storage.openFileForWrite("ABK", thumbPath, thumb)) {
    image.close();
    return false;
  }
  const bool ok = png ? PngToBmpConverter::pngFileTo1BitBmpStreamWithSize(image, thumb, width, height)
                      : JpegToBmpConverter::jpegFileTo1BitBmpStreamWithSize(image, thumb, width, height);
  image.close();
  thumb.close();
  if (!ok) Storage.remove(thumbPath.c_str());
  return ok;
}

bool isPngName(const std::string& name) { return FsHelpers::hasPngExtension(name); }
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
    const auto files = chapterFiles(entry.path);
    entry.chapters = static_cast<uint16_t>(files.size());
    if (entry.chapters == 0) continue;
    entry.firstFile = files.front();
    books.push_back(std::move(entry));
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

bool cachedMeta(const std::string& folderPath, BookMeta& out) {
  const std::string path = cacheDir(folderPath) + "/meta.txt";
  std::string text;
  if (!Storage.exists(path.c_str()) || !Storage.readFileToString("ABK", path, MAX_META_BYTES, text)) return false;
  const size_t nl = text.find('\n');
  if (nl == std::string::npos) return false;
  out.title = text.substr(0, nl);
  const size_t nl2 = text.find('\n', nl + 1);
  out.author = text.substr(nl + 1, nl2 == std::string::npos ? std::string::npos : nl2 - nl - 1);
  return !out.title.empty();
}

BookMeta readMeta(const std::string& folderPath, const std::string& folder, const std::string& firstChapterPath) {
  BookMeta meta;
  FileSource source;
  Id3Info tags;
  if (source.open(firstChapterPath)) readId3(source, tags);
  meta.title = tags.album.empty() ? folder : tags.album;
  meta.author = tags.artist;
  for (auto* s : {&meta.title, &meta.author}) {
    for (auto& c : *s) {
      if (c == '\n' || c == '\r') c = ' ';
    }
  }
  const std::string dir = cacheDir(folderPath);
  if (ensureCacheDir(dir)) {
    Storage.writeFile((dir + "/meta.txt").c_str(), String((meta.title + "\n" + meta.author + "\n").c_str()));
  }
  return meta;
}

std::string chapterTitleFromFile(const std::string& path, const std::string& fileName) {
  FileSource source;
  Id3Info tags;
  if (source.open(path) && readId3(source, tags) && !tags.title.empty()) return tags.title;
  return chapterTitle(fileName);
}

bool coverThumb(const std::string& folderPath, const std::string& firstChapterPath, const int width, const int height,
                const bool make, std::string& thumbPath) {
  const std::string dir = cacheDir(folderPath);
  char name[40];
  std::snprintf(name, sizeof(name), "/cover_%dx%d.bmp", width, height);
  thumbPath = dir + name;
  if (Storage.exists(thumbPath.c_str())) return true;
  const std::string none = dir + "/nocover";
  if (!make || Storage.exists(none.c_str())) return false;
  if (!ensureCacheDir(dir)) return false;

  // The embedded picture first, copied out (the converters read a whole file), then a picture file in the folder.
  bool made = false;
  bool found = false;
  {
    FileSource source;
    Id3Info tags;
    if (source.open(firstChapterPath) && readId3(source, tags) && tags.picture.length > 0 &&
        tags.picture.length <= MAX_PICTURE_BYTES) {
      source.close();
      found = true;
      const std::string extracted = dir + (tags.picture.png ? "/cover.png" : "/cover.jpg");
      if (copyRange(firstChapterPath, tags.picture.offset, tags.picture.length, extracted)) {
        made = convertCover(extracted, tags.picture.png, thumbPath, width, height);
        Storage.remove(extracted.c_str());
      }
    }
  }
  if (!made) {
    for (const char* file : {"cover.jpg", "folder.jpg", "cover.jpeg", "cover.png", "folder.png"}) {
      const std::string path = folderPath + "/" + file;
      if (!Storage.exists(path.c_str())) continue;
      found = true;
      made = convertCover(path, isPngName(path), thumbPath, width, height);
      if (made) break;
    }
  }
  if (!made) {
    // Remembered either way: no picture, or one that does not decode (not tried again).
    Storage.writeFile(none.c_str(), String("1"));
    LOG_INF("ABK", "No cover for %s%s", folderPath.c_str(), found ? " (decode failed)" : "");
  }
  return made;
}

bool drawCoverThumb(const GfxRenderer& renderer, const std::string& thumbPath, const int x, const int y,
                    const int width, const int height) {
  HalFile file;
  if (thumbPath.empty() || !Storage.openFileForRead("ABK", thumbPath, file)) return false;
  Bitmap bitmap(file);
  bool drawn = false;
  if (bitmap.parseHeaders() == BmpReaderError::Ok) drawn = renderer.drawBitmap(bitmap, x, y, width, height);
  file.close();
  if (drawn) renderer.drawRect(x, y, width, height, 1, true);
  return drawn;
}

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
