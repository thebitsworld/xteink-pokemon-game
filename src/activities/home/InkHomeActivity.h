#pragma once

#include <HalDisplay.h>

#include <string>
#include <vector>

#if CROSSINK_DESK
#include <DeskWeather.h>
#endif

#include "RecentBooksStore.h"
#if defined(CROSSINK_ENABLE_VANQUYEN)
#include "vanquyen/VanQuyenService.h"
#endif
#include "activities/Activity.h"
#include "components/InkTheme.h"

// The new UI's root screen: the "Today" tab, with the tab strip (buttons) or tab bar (touch) leading to the other four
// tabs. Layout (2026-12-01, owner's choice): the book in progress, the reading (minutes today, the streak, the last
// seven days), then the Pokémon companion and the Vạn Quyển card side by side, each a card that opens its part (the
// reader, Reading Stats, the Pokémon game, Vạn Quyển); the space left over spread evenly. The status line shows the
// date. Desk's last weather takes the place of a game whose card is off (owner's choice, 2026-12-08); with both off
// it is alone on the last row.
//
// Carousel (SETTINGS.homeStyle 1, PLAN 53, approved 2026-12-13): the recent books' covers, the selected one large in
// the middle with its neighbours smaller on each side, dots, then its title, author and progress. Side keys or a
// horizontal swipe pick the book; Confirm or a tap on the middle cover opens it. Covers are made one per pass when
// memory allows, else the title stands in.
class InkHomeActivity final : public Activity {
 public:
  InkHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, HalDisplay::RefreshMode firstRefresh);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  void logRenderTimes(uint32_t renderAt);
  bool isHomeActivity() const override { return true; }

 private:
  // Focus/touch targets.
  enum Target : int { CONTINUE = 0, STATS = 1, COMPANION = 2, WEATHER = 3, VANQUYEN = 4 };

  struct Book {
    RecentBook book;
    float percent = -1.0f;
  };
  struct CoverSize {
    int w = 0;
    int h = 0;
  };

  std::vector<Book> books_;  // the book in progress (at most one; Carousel: up to CAROUSEL_BOOKS recent books)
  bool pokemonShown_ = false;
  uint16_t speciesId_ = 0;
  std::string petName_;
  int petLevel_ = 0;
  uint32_t petEarned_ = 0;
  uint32_t petRequired_ = 0;
  int trainersWaiting_ = 0;
  bool hasToday_ = false;
  uint32_t todaySeconds_ = 0;
  bool hasAverage_ = false;
  uint32_t averageSeconds_ = 0;
  bool hasWeek_ = false;
  uint32_t weekSeconds_[7] = {};  // [6] = today
  uint8_t weekDay_[7] = {};       // Monday = 0
  uint16_t streak_ = 0;
  bool vanQuyenShown_ = false;
#if defined(CROSSINK_ENABLE_VANQUYEN)
  vanquyen::HomeCard vanQuyen_{};
#endif
#if CROSSINK_DESK
  bool hasWeather_ = false;
  desk::WeatherReport weather_;
  char weatherTime_[8] = {};  // local time of the forecast
  char weatherCity_[48] = {};  // Desk's place (desk.json), empty when it locates by IP
#endif

  std::vector<int> targets_;  // focus order
  int focus_ = 0;             // index into targets_
  HalDisplay::RefreshMode firstRefresh_;
  bool longPressHandled_ = false;
  InkSidePager sidePager_;  // inkKeys(): a held key's page steps
  bool backSeen_ = false;
  bool thumbsPending_ = true;
  uint32_t enteredAt_ = 0;  // millis() at onEnter: the first render logs how long Today took to start drawing
  uint32_t coversSeen_ = 0;  // cover_worker::made() at the last repaint (X4 Pro, Plus)
  int pendingTab_ = -1;
  // Button readers: the Vạn Quyển tab is a page of Today (the card and what waits) so Left / Right go on to the next
  // tab; Confirm opens the game, whose keys would otherwise keep the reader there.
  bool vanQuyenPage_ = false;
  CoverSize continueCover_;
  // Carousel
  static constexpr int CAROUSEL_PREV = 10, CAROUSEL_NEXT = 11;
  static constexpr size_t CAROUSEL_BOOKS = 8;
  bool carousel_ = false;
  int carouselIndex_ = 0;
  CoverSize sideCover_;
  std::vector<std::string> thumbsTried_;  // thumbnails that failed this visit (not tried again)
  // PLAN 183: the line under the covers, the note or a quote; laid out on the first render and kept for the visit.
  struct CarouselLine {
    bool ready = false;
    bool quote = false;
    bool small = false;  // one size smaller than usual
    std::vector<std::string> lines;
    std::string author;
  };
  CarouselLine line_;

  void loadData();
  void buildTargets();
  void moveFocus(int delta);
  void activate(int target);
  void openTab(InkTab tab);
  void generateMissingThumbs();
  // A key or touch waiting: stops a cover being made (cover_cache::setCancelCheck), so Home answers at once.
  static bool inputPending(void* context);
  void renderCarousel(int top, int bottom);
  void layoutCarouselLine(int textW);
  int carouselLineHeight() const;
  void drawCarouselLine(int bottom) const;
  void carouselStep(int delta);
  bool generateCarouselThumb();  // one missing thumbnail of the books on screen; false when none is left
  bool drawCover(const RecentBook& book, int x, int y, int w, int h) const;
  void drawCoverPlaceholder(const RecentBook& book, int x, int y, int w, int h) const;
  bool isFocused(int target) const;
  void loadWeather();
  void openStats();
  void drawContinue(int x, int y, int w, int h, int textH) const;
  void drawReading(int x, int y, int w, int h) const;
  // Card contents, drawn inside the card's padding.
  void drawCompanion(int x, int y, int w, int h) const;
  void drawWeather(int x, int y, int w, int h) const;
  void drawVanQuyen(int x, int y, int w, int h) const;
  // How many things wait in Vạn Quyển (beasts hatched, eggs, cơ duyên, the sect...): the number on its tab badge.
  int vanQuyenNewsCount() const;
  // A black disc with "!" whose right edge is at `right`, on the overline row at `y`: an event waits in that game.
  void drawEventBadge(int right, int y) const;
  void openVanQuyen();
  // vanQuyenPage_: its keys (true when they were taken) and its screen.
  bool loopVanQuyenPage();
  void renderVanQuyenPage();
  // The weather fills the place of a game card that is off.
  bool weatherShown() const {
#if CROSSINK_DESK
    return hasWeather_;
#else
    return false;
#endif
  }
  void drawWeek(int x, int y, int w, int h) const;
};
