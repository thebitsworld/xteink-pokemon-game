#pragma once

#include <I18n.h>

#include <array>
#include <cstddef>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

// xteink-pokemon: what the XTC reader menu shows for a CBZ comic.
struct XtcReaderComicOptions {
  bool isComic = false;
  bool zoomed = false;
  bool xtcZoomable = false;  // xteink-pokemon: an XTC page, zoomable 2x2 (COMIC_ZOOM) though not a comic
  uint8_t contrast = 0;  // 0 normal, 1 bold, 2 bolder
  bool rightToLeft = false;
  bool panels = false;         // panel view (PLAN 145)
  uint32_t preparedPages = 0;  // pages decoded and kept on the card (PLAN 144)
  uint32_t pageCount = 0;
  bool preparingAll = false;
};

class XtcReaderMenuActivity final : public Activity {
 public:
  enum class MenuAction {
    SELECT_CHAPTER,
    READING_STATS,
    TOGGLE_BOOK_STATS_TRACKING,
    TOGGLE_COMPLETED,
    DELETE_STATS,
    DELETE_CACHE,
    SEND_NEARBY_BOOK,
    DISABLE_TOUCHSCREEN,
    GO_TO_PERCENT,
    COMIC_ZOOM,  // xteink-pokemon: a CBZ page zoomed in / back to the whole page
    COMIC_CONTRAST,       // next contrast step
    COMIC_RIGHT_TO_LEFT,  // manga reading order on / off
    COMIC_PREPARE,        // prepare every page now (on / off)
    COMIC_PANELS,         // panel view on / off
  };

  using ComicOptions = XtcReaderComicOptions;

  XtcReaderMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string title, bool hasChapters,
                        bool isBookCompleted, bool globalStatsEnabled, bool bookStatsEnabled,
                        ComicOptions comic = {});

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }
  bool allowGlobalHomeGesture() const override { return false; }

 private:
  using UiHost = UiAppHost<14, 2>;
  using UiApp = UiHost::App;
  static constexpr size_t kMaxMenuItems = 14;

  struct MenuItem {
    MenuAction action;
    StrId labelId;
  };

  static std::vector<MenuItem> buildMenuItems(bool hasChapters, bool isBookCompleted, bool hasTouch,
                                              bool globalStatsEnabled, bool bookStatsEnabled,
                                              const ComicOptions& comic);
  void finishCancelled();

  ButtonNavigator buttonNavigator;
  std::string title;
  std::vector<MenuItem> items;
  bool bookStatsEnabled = true;
  ComicOptions comic;
  std::array<freeink::ui::ListItem, kMaxMenuItems> listItems{};
  char comicPrepareValue[48] = {};
  int selectedIndex = 0;
  UiHost ui;
  int visibleRows = 1;
  int topIndex = 0;
  int listHeaderHeight = 0;

  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiApp::ScreenType& screen);
  void refreshListItems();
  void selectCurrent();
};
