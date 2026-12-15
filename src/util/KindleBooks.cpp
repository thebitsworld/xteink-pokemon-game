#include "KindleBooks.h"

#if defined(CROSSINK_MOBI)

#include <Arduino.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <MobiFile.h>

#include <strings.h>

#include <vector>

namespace kindlebooks {
namespace {

// Conversion order: KF8 first (better layout), then the older formats.
constexpr const char* KINDLE_EXTENSIONS[] = {".azw3", ".azw", ".mobi", ".prc"};

Status statusOf(const mobi::Result result) {
  switch (result) {
    case mobi::Result::Ok:
      return Status::Ok;
    case mobi::Result::Drm:
      return Status::Drm;
    case mobi::Result::OutOfMemory:
    case mobi::Result::TooLarge:
      return Status::OutOfMemory;
    case mobi::Result::WriteFailed:
      return Status::WriteFailed;
    default:
      return Status::Unreadable;
  }
}

// /books/a/x.mobi -> /.converted/books/a/x.mobi; " (2)", " (3)"... before the extension if that is taken.
std::string convertedPathFor(const std::string& path) {
  const std::string base = std::string(CONVERTED_ROOT) + (path.empty() || path[0] != '/' ? "/" : "") + path;
  if (!Storage.exists(base.c_str())) return base;
  const size_t slash = base.find_last_of('/');
  const size_t dot = base.find_last_of('.');
  const size_t cut = dot != std::string::npos && dot > slash ? dot : base.size();
  for (int n = 2; n < 100; ++n) {
    std::string candidate = base.substr(0, cut) + " (" + std::to_string(n) + ")" + base.substr(cut);
    if (!Storage.exists(candidate.c_str())) return candidate;
  }
  return std::string();
}

bool moveAway(const std::string& path) {
  const std::string target = convertedPathFor(path);
  if (target.empty()) return false;
  const std::string folder = target.substr(0, target.find_last_of('/'));
  if (!Storage.exists(folder.c_str()) && !Storage.mkdir(folder.c_str(), true)) return false;
  if (!Storage.rename(path.c_str(), target.c_str())) return false;
  LOG_INF("MOBI", "moved %s -> %s", path.c_str(), target.c_str());
  return true;
}

}  // namespace

Status prepare(const std::string& bookPath, std::string& epubPath, uint32_t* elapsedMs, mobifile::Progress progress,
               void* progressContext) {
  const uint32_t start = millis();
  const size_t slash = bookPath.find_last_of('/');
  const size_t dot = bookPath.find_last_of('.');
  if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) return Status::Unreadable;
  const std::string stem = bookPath.substr(0, dot);  // folder + name, without the extension
  const std::string target = stem + ".epub";

  // The opened file first if it is the only one; otherwise the conversion order above. Names compare
  // case-insensitively on FAT, so the opened path stands for its own extension whatever its case.
  std::vector<std::string> sources;
  for (const char* extension : KINDLE_EXTENSIONS) {
    const std::string candidate = stem + extension;
    if (candidate.size() == bookPath.size() && strcasecmp(candidate.c_str(), bookPath.c_str()) == 0) {
      sources.push_back(bookPath);
    } else if (Storage.exists(candidate.c_str())) {
      sources.push_back(candidate);
    }
  }
  if (sources.empty()) sources.push_back(bookPath);

  Status status = Status::Ok;
  if (Storage.exists(target.c_str())) {
    LOG_INF("MOBI", "%s exists: not converted", target.c_str());
  } else {
    status = Status::Unreadable;
    for (const std::string& source : sources) {
      mobi::Info info;
      const mobi::Result result = mobifile::convert(source, target, &info, progress, progressContext);
      status = statusOf(result);
      if (status == Status::Ok) {
        LOG_INF("MOBI", "%s: %s, %u parts, %u images, %u toc, %lu ms", source.c_str(), info.kf8 ? "KF8" : "KF7",
                static_cast<unsigned>(info.parts), static_cast<unsigned>(info.images),
                static_cast<unsigned>(info.tocEntries), static_cast<unsigned long>(millis() - start));
        break;
      }
      // A full card or no memory would fail the next file too.
      if (status == Status::WriteFailed || status == Status::OutOfMemory) break;
    }
  }
  if (elapsedMs != nullptr) *elapsedMs = millis() - start;
  if (status != Status::Ok) return status;  // nothing moves: the book stays where the reader left it

  for (const std::string& source : sources) {
    if (!moveAway(source)) LOG_ERR("MOBI", "could not move %s", source.c_str());
  }
  library::invalidateLibraryIndex("kindle_convert");
  epubPath = target;
  return Status::Ok;
}

}  // namespace kindlebooks

#endif  // CROSSINK_MOBI
