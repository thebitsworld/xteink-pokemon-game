#pragma once

#include <memory>
#include <string>

#include "BookmarkSyncState.h"

class BookmarkStore;
class Epub;
struct Bookmark;

// Bookmarks kept in step with a CrossPoint Sync server (What to Sync > Bookmarks). This half works on the reader only:
// "<cache>/bookmark-sync.bin" beside the book, and the places in the text. The requests are in
// src/network/BookmarksUpload.*. Nothing here runs unless the setting is on, or was on for that book before.
namespace BookmarkSync {
// Account + server + document id, hashed: whose copy the file describes.
bool scopeFor(const std::string& document, char (&scope)[17]);

bool load(const std::string& cachePath, char (&scope)[17], BookmarkSyncState::Entries& entries);
bool save(const std::string& cachePath, const char* scope, const BookmarkSyncState::Entries& entries);

// Before Wi-Fi: compares the book's bookmarks with the file and works out the place in the text of new ones (slow, needs
// the EPUB and heap). False when the bookmarks cannot be read: then nothing may be synced. `pending`: how many are to
// be sent.
bool prepare(const std::shared_ptr<Epub>& epub, const std::string& document, size_t* pending = nullptr);
bool prepare(const std::string& bookPath, const std::string& document, size_t* pending = nullptr);

// When the book opens, before its bookmarks are loaded: adds and removes what the last sync brought.
void applyIncoming(const std::shared_ptr<Epub>& epub);

// BookmarkStore::removeHook: bookmarks the reader deletes.
void onRemoved(const BookmarkStore& store, const Bookmark* bookmarks, size_t count);
}  // namespace BookmarkSync
