#pragma once

#include <functional>
#include <string>

#include "PendingOverlayResume.h"

class Activity;
class GfxRenderer;
class MappedInputManager;

// A book's menu over a list or a cover (Library, Today): shows it and runs what is picked. Bookmarks, renaming and
// the other rarer actions stay in the full Library screen.
namespace book_menu {
// `changed` runs when the menu or the action it led to is over: true when the book, its stats or the recent list may
// have changed, false after a cancel. `from`: the screen Sync Book returns to.
void open(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& path,
          const std::string& title, bool inRecents, PendingOverlayOrigin from, std::function<void(bool)> changed);
}  // namespace book_menu
