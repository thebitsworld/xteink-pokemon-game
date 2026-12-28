#include "BookMenu.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <memory>
#include <utility>
#include <variant>

#include "BookActions.h"
#include "FileBrowserActionActivity.h"
#include "RecentBooksStore.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/reader/EpubReaderActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/OptionSelectionActivity.h"
#include "library/LibraryScan.h"
#include "sync/BookSyncFile.h"
#include "sync/SyncPending.h"

namespace book_menu {
namespace {
struct Menu {
  Activity& host;
  GfxRenderer& renderer;
  MappedInputManager& mappedInput;
  std::string path;
  std::string title;
  PendingOverlayOrigin from;
  std::function<void(bool)> changed;
};

void toast(const Menu& m, const char* message) {
  {
    RenderLock lock(m.host);
    BookActions::drawToast(m.renderer, message);
  }
  delay(1000);
}

// Asks first, then runs `onYes` with the book's path.
void confirm(const Menu& m, const std::string& heading, void (*onYes)(const std::string& path)) {
  auto dialog = makeUniqueNoThrow<ConfirmationActivity>(m.renderer, m.mappedInput, heading, m.title);
  if (!dialog) return m.changed(false);
  m.host.startActivityForResult(std::move(dialog), [m, onYes](const ActivityResult& answer) {
    if (!answer.isCancelled) onYes(m.path);
    m.changed(!answer.isCancelled);
  });
}

void deleteBook(const std::string& path) {
  BookActions::clearFileMetadata(path);
  if (!Storage.remove(path.c_str())) {
    LOG_ERR("LIB", "Failed to delete file: %s", path.c_str());
    return;
  }
  SyncPending::removePath(path);
  BookSyncFile::onDeleted(path);
  RECENT_BOOKS.removeByPath(path);
  library_scan::bookRemoved(path);  // its row leaves the index without a scan
}

void pickRenderMode(const Menu& m) {
  const uint8_t current = BookActions::epubRenderModeDisplayIndex(EpubReaderActivity::loadBookRenderMode(m.path));
  auto picker = makeUniqueNoThrow<OptionSelectionActivity>(m.renderer, m.mappedInput, "BookRenderMode",
                                                           StrId::STR_EPUB_RENDER_MODE,
                                                           BookActions::epubRenderModeOptions(), current);
  if (!picker) return m.changed(false);
  m.host.startActivityForResult(std::move(picker), [m](const ActivityResult& result) {
    const auto* picked = std::get_if<OptionSelectionResult>(&result.data);
    if (!result.isCancelled && picked &&
        !EpubReaderActivity::saveBookRenderMode(m.path, BookActions::epubRenderModeForDisplayIndex(picked->index))) {
      LOG_ERR("LIB", "Failed to save render mode for: %s", m.path.c_str());
    }
    m.changed(!result.isCancelled);
  });
}

void run(const Menu& m, const FileBrowserAction action) {
  if (action == FileBrowserAction::ComicConvertStart) {
    BookActions::chooseComicConversionOptions(m.host, m.renderer, m.mappedInput, m.path, m.title,
                                              [m](const char* message) {
                                                if (message) toast(m, message);
                                                m.changed(false);
                                              });
    return;
  }
  const char* comicMessage = nullptr;
  if (BookActions::runComicConversionAction(action, m.path, comicMessage)) {
    toast(m, comicMessage);
    m.changed(false);
    return;
  }
  switch (action) {
    case FileBrowserAction::ToggleCompleted: {
      bool completed = false;
      BookActions::toggleBookCompleted(m.path, m.title, completed);
      break;
    }
    case FileBrowserAction::ToggleBookStatsTracking: {
      bool enabled = false;
      BookActions::toggleBookStatsTracking(m.path, enabled);
      break;
    }
    case FileBrowserAction::ReadingStats: {
      auto stats = BookActions::createReadingStatsActivity(m.renderer, m.mappedInput, m.path, m.title);
      if (!stats) break;
      m.host.startActivityForResult(std::move(stats), [m](const ActivityResult&) { m.changed(true); });
      return;
    }
    case FileBrowserAction::SyncProgress: {
      PendingOverlayResume resume;
      resume.origin = m.from;
      BookActions::syncProgress(m.renderer, m.mappedInput, m.path, std::move(resume));
      return;
    }
    case FileBrowserAction::EpubRenderMode:
      return pickRenderMode(m);
    case FileBrowserAction::DeleteCache:
      return confirm(m, BookActions::confirmationHeading(StrId::STR_DELETE_CACHE),
                     [](const std::string& path) { BookActions::clearBookCache(path); });
    case FileBrowserAction::DeleteStats:
      return confirm(m, BookActions::confirmationHeading(StrId::STR_DELETE_BOOK_STATS),
                     [](const std::string& path) { BookActions::deleteBookStats(path); });
    case FileBrowserAction::ResetReaderSettings:
      return confirm(m, BookActions::confirmationHeading(StrId::STR_RESET_BOOK_READER_SETTINGS),
                     [](const std::string& path) { BookActions::resetBookReaderSettings(path); });
    case FileBrowserAction::RemoveFromRecents:
      return confirm(m, std::string(tr(STR_REMOVE_FROM_RECENTS_ACTION)) + "?",
                     [](const std::string& path) { RECENT_BOOKS.removeByPath(path); });
    case FileBrowserAction::Delete:
      return confirm(m, tr(STR_DELETE_ITEM_CONFIRM), deleteBook);
    case FileBrowserAction::SendNearby:
      activityManager.goToNearbyBookSend(m.path, false);
      return;
    default:
      return m.changed(false);
  }
  m.changed(true);
}
}  // namespace

void open(Activity& host, GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& path,
          const std::string& title, const bool inRecents, const PendingOverlayOrigin from,
          std::function<void(bool)> changed) {
  auto items = BookActions::buildBookActionItems(path, inRecents);
  if (BookActions::canSendNearby(path)) items.push_back({FileBrowserAction::SendNearby, StrId::STR_SEND_NEARBY_BOOK});
  // A button reader opens this by holding Confirm: its release must not pick the first row (Delete).
  auto menu = makeUniqueNoThrow<FileBrowserActionActivity>(renderer, mappedInput, title, std::move(items),
                                                           mappedInput.isPressed(MappedInputManager::Button::Confirm));
  if (!menu) return changed(false);
  const Menu m{host, renderer, mappedInput, path, title, from, std::move(changed)};
  host.startActivityForResult(std::move(menu), [m](const ActivityResult& result) {
    const auto* picked = std::get_if<FileBrowserActionResult>(&result.data);
    if (result.isCancelled || !picked) return m.changed(false);
    run(m, static_cast<FileBrowserAction>(picked->action));
  });
}
}  // namespace book_menu
