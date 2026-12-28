#pragma once

#include <functional>
#include <string>
#include <vector>

#include "util/ContentPacks.h"

// xteink-pokemon (PLAN 124): fetches the list and installs or removes its packs. Files are downloaded into
// /.crosspoint/content/<pack>, checked against the list's SHA-256 there, and only moved into place once the whole pack
// is good; a failed download leaves what is on the card as it was and goes on from the finished files next time.
namespace content {

enum class Status : uint8_t { Missing, Installed, Update, FolderTaken };
enum class Result : uint8_t { Ok, NothingPublished, Network, Checksum, NoSpace, Card, FolderTaken, Cancelled };

struct Callbacks {
  std::function<void(uint64_t done, uint64_t total)> progress;
  std::function<bool()> cancelled;
};

// At most ~60 s without an answer (3 attempts).
Result fetchList(Kind kind, std::vector<Pack>& packs, const Callbacks& callbacks);
Status status(Kind kind, const Pack& pack);
Result install(Kind kind, const Pack& pack, const Callbacks& callbacks);
// A dictionary's folder, or a voice's own files (the word list other voices share stays).
bool remove(Kind kind, const Pack& pack);
// Puts a dictionary back that a power cut left set aside while it was being replaced.
void recover();

}  // namespace content
