#include "ContentInstaller.h"

#include <BoardConfig.h>
#include <FilePublication.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>

#include "HttpDownloader.h"
#include "HttpPartial.h"
#include "LanguageBundle.h"
#include "util/DictionaryRegistry.h"

namespace content {
namespace {

constexpr char TAG[] = "CONTENT";
constexpr char STAGING[] = "/.crosspoint/content";
constexpr char VOICES[] = "/voices";
constexpr int ATTEMPTS = 3;
constexpr uint32_t RETRY_DELAY_MS = 500;
constexpr uint64_t SPARE_BYTES = 1024 * 1024;  // left free beside the pack: folders and FAT clusters

// A test build can point at another release; the release tag changes with the list's format.
#ifndef CROSSINK_CONTENT_BASE_URL
#define CROSSINK_CONTENT_BASE_URL "https://github.com/thebitsworld/xteink-pokemon-fonts/releases/download/content-1/"
#endif

std::string baseUrl() {
#ifdef SIMULATOR
  if (const char* url = getenv("CROSSINK_CONTENT_URL")) return url;
#endif
  return CROSSINK_CONTENT_BASE_URL;
}

// The card's dictionary folder, whichever of the two names it has.
std::string dictionaryRoot() {
  char resolved[32];
  for (const char* candidate : {"/.dictionaries", "/dictionaries"}) {
    if (FsHelpers::resolveRootDirectoryIgnoreCase(candidate, resolved, sizeof(resolved))) return resolved;
  }
  return "/dictionaries";
}

std::string finalFolder(const Kind kind, const Pack& pack) {
  return kind == Kind::Dictionary ? dictionaryRoot() + "/" + pack.id : VOICES;
}

std::string stagingFolder(const Pack& pack) { return std::string(STAGING) + "/" + pack.id; }
std::string parkedFolder(const Pack& pack) { return std::string(STAGING) + "/old-" + pack.id; }
std::string parkedNote() { return std::string(STAGING) + "/replacing.txt"; }

// 0 when there is no such file.
size_t sizeOf(const std::string& path) {
  HalFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead(TAG, path, file)) return 0;
  const size_t size = file.fileSize();
  file.close();
  return size;
}

bool hasSize(const std::string& path, const uint32_t bytes) { return sizeOf(path) == bytes; }

bool isGood(const std::string& path, const File& file) {
  return hasSize(path, file.bytes) && language_bundle::fileMatchesSha256(path, file.sha256);
}

struct Check {
  const File* file;
  bool failed;
};

bool checkFile(const std::string& path, void* context) {
  auto* check = static_cast<Check*>(context);
  check->failed = !isGood(path, *check->file);
  return !check->failed;
}

bool enoughSpace([[maybe_unused]] const uint64_t needed) {
#ifndef SIMULATOR
  const uint64_t total = Storage.totalBytes();
  if (total == 0) return true;  // a card that does not say: the write fails instead
  const uint64_t used = Storage.usedBytes();
  return total > used && total - used >= needed + SPARE_BYTES;
#else
  // The host storage has no size; CROSSINK_CONTENT_FREE_BYTES stands in for a full card.
  const char* free = getenv("CROSSINK_CONTENT_FREE_BYTES");
  return !free || strtoull(free, nullptr, 10) >= needed + SPARE_BYTES;
#endif
}

Result downloadFile(const Pack& pack, const File& file, const uint64_t before, const Callbacks& callbacks) {
  const std::string path = stagingFolder(pack) + "/" + file.name;
  const std::string url = baseUrl() + file.asset;
  Check check{&file, false};
  HttpDownloader::DownloadOptions options;
  options.preservePartial = true;
  options.resumePartial = true;
  options.keepPartial = true;  // a cancelled one too
  options.expectedBytes = file.bytes;
  options.maxBytes = file.bytes;
  options.maxAttempts = 5;
  options.validateWithContext = &checkFile;
  options.validationContext = &check;
  options.shouldCancel = callbacks.cancelled;
  if (url.starts_with("https://")) {
    // As language packs and fonts: this transport checks no certificate, the list's SHA-256 decides instead.
    options.transport = HttpDownloader::Transport::WOLFSSL;
    options.reserveFullRecord = true;
  }
  const uint64_t total = pack.totalBytes();
  for (int attempt = 1; attempt <= ATTEMPTS; ++attempt) {
    if (attempt > 1) delay(RETRY_DELAY_MS);
    if (callbacks.cancelled && callbacks.cancelled()) return Result::Cancelled;
    // A partial file as long as the whole one has nothing left to ask the server for.
    if (hasSize(path, file.bytes)) {
      if (isGood(path, file)) return Result::Ok;
      HttpPartial::discard(path);
    }
    check.failed = false;
    const auto result = HttpDownloader::downloadToFile(
        url, path,
        [&](const size_t downloaded, size_t) {
          if (callbacks.progress) callbacks.progress(before + downloaded, total);
        },
        nullptr, "", "", options);
    switch (result) {
      case HttpDownloader::OK:
        return Result::Ok;
      case HttpDownloader::ABORTED:
        return Result::Cancelled;
      case HttpDownloader::INSUFFICIENT_SPACE:
        return Result::NoSpace;
      case HttpDownloader::FILE_ERROR:
        return Result::Card;
      default:
        LOG_ERR(TAG, "%s: attempt %d failed (%d)", file.asset.c_str(), attempt, static_cast<int>(result));
        break;
    }
  }
  return check.failed ? Result::Checksum : Result::Network;
}

bool writeMarker(const std::string& folder, const Pack& pack) {
  return Storage.writeFile((folder + "/" + MARKER).c_str(), signature(pack).c_str());
}

// The staged folder becomes the dictionary; the one it replaces is set aside until then.
Result activateDictionary(const Pack& pack) {
  const std::string staged = stagingFolder(pack);
  const std::string target = finalFolder(Kind::Dictionary, pack);
  const std::string parked = parkedFolder(pack);
  // A download stopped after its last byte leaves its note.
  for (const auto& file : pack.files) HttpPartial::removeIfPresent(HttpPartial::notePath(staged + "/" + file.name));
  if (!Storage.ensureDirectoryExists(dictionaryRoot().c_str()) || !writeMarker(staged, pack)) return Result::Card;
  const bool replacing = Storage.exists(target.c_str());
  if (replacing) {
    if (Storage.exists(parked.c_str()) && !Storage.removeDir(parked.c_str())) return Result::Card;
    if (!Storage.writeFile(parkedNote().c_str(), (parked + "\n" + target).c_str()) ||
        !Storage.rename(target.c_str(), parked.c_str())) {
      return Result::Card;
    }
  }
  if (!Storage.rename(staged.c_str(), target.c_str())) {
    recover();
    return Result::Card;
  }
  if (replacing) recover();
  return Result::Ok;
}

Result activateVoice(const Pack& pack) {
  if (!Storage.ensureDirectoryExists(VOICES)) return Result::Card;
  for (const auto& file : pack.files) {
    const std::string staged = stagingFolder(pack) + "/" + file.name;
    if (!Storage.exists(staged.c_str())) continue;  // was already on the card
    if (!FilePublication::publish(staged.c_str(), (std::string(VOICES) + "/" + file.name).c_str())) {
      return Result::Card;
    }
  }
  Storage.removeDir(stagingFolder(pack).c_str());
  return Result::Ok;
}

}  // namespace

void recover() {
  std::string note;
  if (!Storage.exists(parkedNote().c_str())) return;
  if (Storage.readFileToString(TAG, parkedNote(), 256, note)) {
    const size_t line = note.find('\n');
    const std::string parked = note.substr(0, line);
    const std::string target = line == std::string::npos ? "" : note.substr(line + 1);
    if (parked.starts_with(std::string(STAGING) + "/old-") && target.starts_with("/") &&
        Storage.exists(parked.c_str())) {
      const bool done = Storage.exists(target.c_str()) ? Storage.removeDir(parked.c_str())
                                                       : Storage.rename(parked.c_str(), target.c_str());
      if (!done) {
        LOG_ERR(TAG, "Could not finish replacing %s", target.c_str());
        return;
      }
    }
  }
  Storage.remove(parkedNote().c_str());
}

Result fetchList(const Kind kind, std::vector<Pack>& packs, const Callbacks& callbacks) {
  packs.clear();
  const std::string url = baseUrl() + (kind == Kind::Dictionary ? "dictionaries.json" : "voices.json");
  HttpDownloader::DownloadOptions options;
  options.shouldCancel = callbacks.cancelled;
  options.maxBytes = MAX_MANIFEST_BYTES;
#if FREEINK_MCU_C3
  // As LanguageBundleDownloadActivity: too little heap here for the client that checks certificates.
  if (url.starts_with("https://")) options.transport = HttpDownloader::Transport::WOLFSSL;
#endif
  for (int attempt = 1; attempt <= ATTEMPTS; ++attempt) {
    if (attempt > 1) delay(RETRY_DELAY_MS);
    std::string json;
    HttpRequestDiagnostics diagnostics;
    const auto result = HttpDownloader::streamUrl(
        url,
        [&json](const uint8_t* data, const size_t length) {
          if (length > MAX_MANIFEST_BYTES - json.size()) return false;
          json.append(reinterpret_cast<const char*>(data), length);
          return true;
        },
        nullptr, "", "", options, &diagnostics);
    if (result == HttpDownloader::ABORTED) return Result::Cancelled;
    if (diagnostics.status == 404) return Result::NothingPublished;
    if (result != HttpDownloader::OK) {
      LOG_ERR(TAG, "List: attempt %d failed (%d, status %d)", attempt, static_cast<int>(result), diagnostics.status);
      continue;
    }
    if (!parseManifest(json, kind, packs)) {
      LOG_ERR(TAG, "List not understood (%u bytes)", static_cast<unsigned>(json.size()));
      return Result::Network;
    }
    LOG_INF(TAG, "List: %u packs", static_cast<unsigned>(packs.size()));
    return packs.empty() ? Result::NothingPublished : Result::Ok;
  }
  return Result::Network;
}

Status status(const Kind kind, const Pack& pack) {
  const std::string folder = finalFolder(kind, pack);
  if (kind == Kind::Voice) {
    // Voices carry their version in the file name, so the size is enough to tell (and quick).
    bool any = false;
    bool all = true;
    for (const auto& file : pack.files) {
      if (std::string_view(file.name).ends_with(".txt")) continue;
      const std::string path = folder + "/" + file.name;
      const bool same = hasSize(path, file.bytes);
      all = all && same;
      any = any || (!same && file.name.ends_with(".vtts") && Storage.exists(path.c_str()));
    }
    return all ? Status::Installed : any ? Status::Update : Status::Missing;
  }
  if (!Storage.exists(folder.c_str())) return Status::Missing;
  const std::string marker = folder + "/" + MARKER;
  if (!Storage.exists(marker.c_str())) return Status::FolderTaken;
  std::string saved;
  if (!Storage.readFileToString(TAG, marker, 2048, saved) || saved != signature(pack)) return Status::Update;
  for (const auto& file : pack.files) {
    if (!hasSize(folder + "/" + file.name, file.bytes)) return Status::Update;
  }
  return Status::Installed;
}

Result install(const Kind kind, const Pack& pack, const Callbacks& callbacks) {
  if (status(kind, pack) == Status::FolderTaken) return Result::FolderTaken;
  recover();
  const std::string staging = stagingFolder(pack);
  if (!Storage.ensureDirectoryExists("/.crosspoint") || !Storage.ensureDirectoryExists(STAGING) ||
      !Storage.ensureDirectoryExists(staging.c_str())) {
    return Result::Card;
  }
  HttpPartial::removeOtherFolders(STAGING, pack.id, "old-");  // what an interrupted download of another one left
  // A voice's word list may already be there from another voice.
  std::vector<const File*> wanted;
  uint64_t needed = 0;
  uint64_t done = 0;
  for (const auto& file : pack.files) {
    if (callbacks.cancelled && callbacks.cancelled()) return Result::Cancelled;
    if (isGood(staging + "/" + file.name, file) ||
        (kind == Kind::Voice && isGood(std::string(VOICES) + "/" + file.name, file))) {
      done += file.bytes;
      continue;
    }
    wanted.push_back(&file);
    // What an earlier download left of it is on the card already; more than the whole file cannot be a part of it.
    const std::string staged = staging + "/" + file.name;
    size_t had = sizeOf(staged);
    if (had > file.bytes) {
      HttpPartial::discard(staged);
      had = 0;
    }
    needed += file.bytes - had;
  }
  bool enough = needed == 0 || enoughSpace(needed);
  if (!enough) {
    HttpPartial::clean("", 0);  // unfinished books and the like, which nobody sees
    enough = enoughSpace(needed);
  }
  if (!enough) {
    LOG_ERR(TAG, "%s: no room for %llu bytes", pack.id.c_str(), static_cast<unsigned long long>(needed));
    return Result::NoSpace;
  }
  for (const File* file : wanted) {
    const Result result = downloadFile(pack, *file, done, callbacks);
    if (result != Result::Ok) {
      LOG_ERR(TAG, "%s: %s not installed (%d)", pack.id.c_str(), file->name.c_str(), static_cast<int>(result));
      return result;
    }
    done += file->bytes;
  }
  const Result result = kind == Kind::Dictionary ? activateDictionary(pack) : activateVoice(pack);
  if (kind == Kind::Dictionary) dictionaryRegistry.markDirty();
  LOG_INF(TAG, "%s: installed (%d)", pack.id.c_str(), static_cast<int>(result));
  return result;
}

bool remove(const Kind kind, const Pack& pack) {
  const std::string folder = finalFolder(kind, pack);
  if (kind == Kind::Dictionary) {
    if (!Storage.exists((folder + "/" + MARKER).c_str())) return false;  // the user's own folder
    dictionaryRegistry.markDirty();
    return Storage.removeDir(folder.c_str());
  }
  bool ok = true;
  for (const auto& file : pack.files) {
    const std::string path = folder + "/" + file.name;
    if (file.name.ends_with(".vtts") && Storage.exists(path.c_str())) ok = Storage.remove(path.c_str()) && ok;
  }
  return ok;
}

}  // namespace content
