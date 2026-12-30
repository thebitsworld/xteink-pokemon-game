#pragma once

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

// What a download leaves behind to go on at the next attempt, also after a restart (PLAN 257): the bytes so far, and a
// note beside them naming the version they belong to. Without a note that fits, nothing is continued.
namespace HttpPartial {

// Partial files of staged downloads (OPDS books, plugin catalogs, the language bundle), named by destination.
inline constexpr char FOLDER[] = "/.crosspoint/xfer/http-resume";
inline constexpr char NOTE_SUFFIX[] = ".note";
// Partial files of other downloads kept beside the one that starts.
inline constexpr size_t KEEP_OTHERS = 2;
// Bytes asked for again: the end of a file may not have reached the card when the power went.
inline constexpr size_t REWIND_BYTES = 4096;
inline constexpr size_t MAX_NOTE_BYTES = 1024;

struct Note {
  uint64_t urlHash = 0;  // never the address itself: it can carry a password or a token
  size_t total = 0;      // the whole file
  uint32_t order = 0;    // higher is newer: a reader may not know the date
  std::string validator;  // strong ETag, or Last-Modified
  std::string name;       // the file name a server gave, if that is in use
};

inline uint64_t hash(const std::string& text) {
  uint64_t value = 14695981039346656037ULL;
  for (const char c : text) value = (value ^ static_cast<uint8_t>(c)) * 1099511628211ULL;
  return value;
}

inline std::string partPath(const std::string& destination) {
  char name[24];
  const uint64_t id = hash(destination);
  snprintf(name, sizeof(name), "/%08lx%08lx", static_cast<unsigned long>(id >> 32),
           static_cast<unsigned long>(id & 0xFFFFFFFFUL));
  return std::string(FOLDER) + name;
}

inline std::string notePath(const std::string& part) { return part + NOTE_SUFFIX; }

inline bool isPlain(const std::string& text) {
  return std::none_of(text.begin(), text.end(), [](const char c) { return static_cast<uint8_t>(c) < 32; });
}

inline std::string format(const Note& note) {
  char head[64];
  snprintf(head, sizeof(head), "1\n%08lx%08lx\n%lu\n%lu\n", static_cast<unsigned long>(note.urlHash >> 32),
           static_cast<unsigned long>(note.urlHash & 0xFFFFFFFFUL), static_cast<unsigned long>(note.total),
           static_cast<unsigned long>(note.order));
  return std::string(head) + note.validator + "\n" + note.name + "\nend\n";
}

// Turns down everything format() did not write whole.
inline bool parse(const std::string& text, Note& note) {
  std::string lines[7];
  size_t start = 0;
  for (auto& line : lines) {
    const size_t end = text.find('\n', start);
    if (end == std::string::npos) return false;
    line = text.substr(start, end - start);
    start = end + 1;
  }
  note.urlHash = strtoull(lines[1].c_str(), nullptr, 16);
  note.total = strtoul(lines[2].c_str(), nullptr, 10);
  note.order = strtoul(lines[3].c_str(), nullptr, 10);
  note.validator = lines[4];
  note.name = lines[5];
  return note.total > 0 && !note.validator.empty() && note.name.find('/') == std::string::npos && format(note) == text;
}

inline bool read(const std::string& part, Note& note) {
  std::string text;
  const std::string path = notePath(part);
  return Storage.exists(path.c_str()) && Storage.readFileToString("HTTP", path, MAX_NOTE_BYTES, text) &&
         parse(text, note);
}

inline void removeIfPresent(const std::string& path) {
  if (Storage.exists(path.c_str()) && !Storage.remove(path.c_str())) LOG_ERR("HTTP", "Could not remove a partial file");
}

// The note goes last: one without its bytes says nothing, bytes without their note are never continued.
inline void discard(const std::string& part) {
  removeIfPresent(part);
  removeIfPresent(notePath(part));
}

// Where a download with this note goes on; 0 when there is too little to keep or the bytes cannot be this file's.
inline size_t resumeOffset(const std::string& part, const Note& note) {
  HalFile file;
  if (!Storage.exists(part.c_str()) || !Storage.openFileForRead("HTTP", part.c_str(), file)) return 0;
  const size_t size = file.fileSize();
  if (!file.close() || size > note.total || size <= REWIND_BYTES) return 0;
  return size - REWIND_BYTES;
}

// Call before the first byte is written. Older bytes still at `part` would become this version's: refused.
inline bool write(const std::string& part, const Note& note) {
  if (note.total == 0 || note.validator.empty() || !isPlain(note.validator) || !isPlain(note.name) ||
      Storage.exists(part.c_str())) {
    return false;
  }
  const std::string text = format(note);
  const std::string path = notePath(part);
  HalFile file;
  if (text.size() > MAX_NOTE_BYTES || !Storage.openFileForWrite("HTTP", path.c_str(), file)) return false;
  const bool saved = file.write(reinterpret_cast<const uint8_t*>(text.data()), text.size()) == text.size() && file.sync();
  if (file.close() && saved) return true;
  removeIfPresent(path);
  return false;
}

inline std::vector<std::string> list(const char* folder) {
  std::vector<std::string> names;
  HalFile directory = Storage.open(folder);
  if (!directory || !directory.isDirectory()) return names;
  while (true) {
    HalFile entry = directory.openNextFile();
    if (!entry) break;
    char name[128];
    if (entry.getName(name, sizeof(name))) names.emplace_back(name);
    entry.close();
  }
  directory.close();
  return names;
}

// Removes what other downloads left in FOLDER, but for the `keep` newest. Returns the order for a new note.
inline uint32_t clean(const std::string& currentPart, const size_t keep = KEEP_OTHERS) {
  struct Part {
    std::string path;
    uint32_t order;
  };
  std::vector<Part> parts;
  uint32_t newest = 0;
  for (const auto& name : list(FOLDER)) {
    const std::string path = std::string(FOLDER) + "/" + name;
    const size_t suffix = path.rfind(NOTE_SUFFIX);
    const bool isNote = suffix != std::string::npos && suffix + sizeof(NOTE_SUFFIX) - 1 == path.size();
    const std::string part = isNote ? path.substr(0, suffix) : path;
    if (part == currentPart) continue;
    Note note;
    if (!Storage.exists(part.c_str()) || !read(part, note)) {
      discard(part);
    } else if (isNote) {
      newest = std::max(newest, note.order);
      parts.push_back({part, note.order});
    }
  }
  std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.order > b.order; });
  for (size_t i = keep; i < parts.size(); ++i) discard(parts[i].path);
  return newest + 1;
}

// For downloads staged in folders of their own (a font family, a dictionary): only the latest one's is kept.
inline void removeOtherFolders(const std::string& root, const std::string& keep, const char* alsoKeepPrefix = nullptr) {
  for (const auto& name : list(root.c_str())) {
    if (name == keep || (alsoKeepPrefix && name.rfind(alsoKeepPrefix, 0) == 0)) continue;
    const std::string path = root + "/" + name;
    HalFile entry = Storage.open(path.c_str());
    const bool folder = entry && entry.isDirectory();
    if (entry) entry.close();
    if (folder && !Storage.removeDir(path.c_str())) LOG_ERR("HTTP", "Could not remove a stale download folder");
  }
}

}  // namespace HttpPartial
