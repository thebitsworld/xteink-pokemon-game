#pragma once

#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// What this reader knows about a book's bookmarks on the sync server, kept beside the book's cache
// (src/sync/BookmarkSync.*). The rules, without files or network, so they can be tested on a computer:
// - a bookmark goes to the server as "deleted" only when it was deleted on this reader (removed()); one that is merely
//   missing from the bookmark file is fetched again;
// - a bookmark another reader deleted leaves this one only if this reader had sent or received it before.
namespace BookmarkSyncState {
enum class State : uint8_t {
  New = 0,              // on this reader, still to be sent
  Synced = 1,           // on this reader and on the server
  Deleted = 2,          // deleted here, the server still to be told
  Incoming = 3,         // from the server, to be added when the book opens
  IncomingDeleted = 4,  // deleted on the server, to be removed when the book opens
};

struct Entry {
  State state = State::New;
  uint16_t spine = 0;
  float progress = 0;    // within the chapter, as Bookmark::progress
  float percentage = 0;  // within the book
  char id[17]{};
  std::string xpath;
  std::string summary;
};
using Entries = std::vector<Entry>;

struct Place {
  uint16_t spine = 0;
  float progress = 0;
};

constexpr size_t MAX_ENTRIES = 128;  // bookmarks of one book that are kept in step: the list is in RAM on the X3 too
constexpr size_t MAX_XPATH = 512;    // the server's limit

inline bool at(const Entry& entry, const Place& place) {
  return entry.spine == place.spine && entry.progress == place.progress;
}
// The entry stands for a bookmark in this reader's bookmark file.
inline bool onReader(const Entry& entry) {
  return entry.state == State::New || entry.state == State::Synced || entry.state == State::IncomingDeleted;
}
inline bool validId(const char* id) {
  if (!id || strlen(id) != 16) return false;
  for (const char* c = id; *c; ++c)
    if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'f'))) return false;
  return true;
}

// Another account, server or document id: what was deleted for the old one means nothing here, and everything on this
// reader is sent again.
inline void scopeChanged(Entries& entries) {
  std::erase_if(entries, [](const Entry& e) { return e.state == State::Deleted || e.state == State::Incoming; });
  for (auto& entry : entries) entry.state = State::New;
}

// The reader deleted the bookmark at `place`. True when something changed.
inline bool removed(Entries& entries, const Place& place) {
  for (size_t i = 0; i < entries.size(); ++i) {
    if (!onReader(entries[i]) || !at(entries[i], place)) continue;
    bool shared = false;  // two bookmarks at the same text are one on the server
    for (size_t j = 0; j < entries.size(); ++j)
      shared = shared || (j != i && onReader(entries[j]) && strcmp(entries[j].id, entries[i].id) == 0);
    if (entries[i].state != State::Synced || shared) {
      entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
    } else {
      entries[i].state = State::Deleted;
      entries[i].summary.clear();
    }
    return true;
  }
  return false;
}

// Drops entries whose bookmark is gone without having been deleted here (a lost or restored file).
inline bool dropLost(Entries& entries, const std::vector<Place>& local) {
  return std::erase_if(entries, [&](const Entry& entry) {
           if (!onReader(entry)) return false;
           for (const auto& place : local)
             if (at(entry, place)) return false;
           return true;
         }) > 0;
}

inline bool known(const Entries& entries, const Place& place) {
  for (const auto& entry : entries)
    if (onReader(entry) && at(entry, place)) return true;
  return false;
}

// A bookmark of this reader that has just been given its place in the text.
inline void add(Entries& entries, Entry entry) {
  // Put back after a deletion, or already on its way in: the bookmark on the reader stands for it.
  std::erase_if(entries, [&](const Entry& e) {
    return (e.state == State::Deleted || e.state == State::Incoming) && strcmp(e.id, entry.id) == 0;
  });
  entry.state = State::New;
  entries.push_back(std::move(entry));
}

// The server accepted the entry with this id.
inline void sent(Entries& entries, const char* id) {
  std::erase_if(entries, [&](const Entry& e) { return e.state == State::Deleted && strcmp(e.id, id) == 0; });
  for (auto& entry : entries)
    if (entry.state == State::New && strcmp(entry.id, id) == 0) entry.state = State::Synced;
}

// One bookmark of the server's list, read after this reader's changes were sent. True when something changed.
inline bool received(Entries& entries, const Entry& item, const bool deleted) {
  bool found = false;
  bool changed = false;
  for (size_t i = 0; i < entries.size();) {
    auto& entry = entries[i];
    if (strcmp(entry.id, item.id) != 0) {
      ++i;
      continue;
    }
    found = true;
    if (deleted) {
      if (entry.state == State::Incoming || entry.state == State::Deleted) {
        entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(i));
        changed = true;
        continue;
      }
      if (entry.state == State::Synced) {
        entry.state = State::IncomingDeleted;
        changed = true;
      }
    } else if (entry.state == State::IncomingDeleted) {
      entry.state = State::Synced;
      changed = true;
    }
    ++i;
  }
  if (found || deleted) return changed;
  if (entries.size() >= MAX_ENTRIES) return false;
  entries.push_back(item);
  entries.back().state = State::Incoming;
  return true;
}

inline bool toSend(const Entry& entry) { return entry.state == State::New || entry.state == State::Deleted; }
inline bool toApply(const Entry& entry) {
  return entry.state == State::Incoming || entry.state == State::IncomingDeleted;
}
}  // namespace BookmarkSyncState
