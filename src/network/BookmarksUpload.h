#pragma once

#include <string>

#include "StatsUploadClient.h"

// Bookmarks with a CrossPoint Sync server: /api/v1/bookmarks/<document>, revision cursors (sync_version 2), as
// crosspoint-reader PR #4531. src/sync/BookmarkSync prepares what is sent before Wi-Fi and applies what came when the
// book opens; between the two only its small file is used, never the EPUB.
namespace BookmarksUpload {
using Cancel = bool (*)(void*);
// Unsupported: the server has no such list (or an older one); nothing was sent to it. Skipped: nothing prepared.
StatsUploadClient::Result sync(const std::string& path, const std::string& document, Cancel cancel = nullptr,
                               void* context = nullptr);
}  // namespace BookmarksUpload
