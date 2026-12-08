#pragma once

#include <HalDisplay.h>

#include <string>
#include <vector>

#if CROSSINK_DESK
#include <DeskWeather.h>
#endif

#include "RecentBooksStore.h"
#include "activities/Activity.h"

// The new UI's root screen: the "Today" tab, with the tab strip (buttons) or tab bar (touch) leading to the other four
// tabs. Layout (2026-12-01, owner's choice): the book in progress, the reading (minutes today, the streak, the last
// seven days), then the Pokémon companion with Desk's last weather beside it, each a card that opens its part (the
// reader, Reading Stats, the Pokémon game, Desk); the space left over spread evenly. The status line shows the date.
class InkHomeActivity final : public Activity {
 public:
  InkHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, HalDisplay::RefreshMode firstRefresh);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }

 private:
  // Focus/touch targets.
  enum Target : int { CONTINUE = 0, STATS = 1, COMPANION = 2, WEATHER = 3 };

  struct Book {
    RecentBook book;
    float percent = -1.0f;
  };
  struct CoverSize {
    int w = 0;
    int h = 0;
  };

  std::vector<Book> books_;  // the book in progress (at most one)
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
#if CROSSINK_DESK
  bool hasWeather_ = false;
  desk::WeatherReport weather_;
  char weatherTime_[8] = {};  // local time of the forecast
#endif

  std::vector<int> targets_;  // focus order
  int focus_ = 0;             // index into targets_
  HalDisplay::RefreshMode firstRefresh_;
  bool longPressHandled_ = false;
  bool backSeen_ = false;
  bool thumbsPending_ = true;
  int pendingTab_ = -1;
  CoverSize continueCover_;

  void loadData();
  void buildTargets();
  void moveFocus(int delta);
  void activate(int target);
  void openTab(int tab);
  void generateMissingThumbs();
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
  bool weatherShown() const {
#if CROSSINK_DESK
    return hasWeather_;
#else
    return false;
#endif
  }
  void drawWeek(int x, int y, int w, int h) const;
};
