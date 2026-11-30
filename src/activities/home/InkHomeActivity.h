#pragma once

#include <HalDisplay.h>

#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "activities/Activity.h"

// The new UI's root screen (design approved 2026-11-30): the "Today" tab, with the tab strip (buttons) or tab bar
// (touch) leading to the other four tabs. Built with CROSSINK_INK_UI instead of HomeActivity.
class InkHomeActivity final : public Activity {
 public:
  InkHomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, HalDisplay::RefreshMode firstRefresh);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isHomeActivity() const override { return true; }

 private:
  // Focus/touch targets. Recent book i (books_[i + 1]) is RECENT + i.
  enum Target : int { CONTINUE = 0, COMPANION = 1, TRAINERS = 2, RECENT = 10 };
  static constexpr int RECENT_SHOWN = 3;

  struct Book {
    RecentBook book;
    float percent = -1.0f;
  };
  struct CoverSize {
    int w = 0;
    int h = 0;
  };

  std::vector<Book> books_;  // [0] = continue reading, then up to RECENT_SHOWN recents
  bool pokemonShown_ = false;
  uint16_t speciesId_ = 0;
  std::string petName_;
  int petLevel_ = 0;
  uint32_t petEarned_ = 0;
  uint32_t petRequired_ = 0;
  int trainersWaiting_ = 0;
  bool hasToday_ = false;
  uint32_t todaySeconds_ = 0;
  bool hasWeek_ = false;
  uint32_t weekSeconds_[7] = {};  // [6] = today
  uint8_t weekDay_[7] = {};       // Monday = 0
  uint16_t streak_ = 0;

  std::vector<int> targets_;  // focus order
  int focus_ = 0;             // index into targets_
  HalDisplay::RefreshMode firstRefresh_;
  bool longPressHandled_ = false;
  bool backSeen_ = false;
  bool thumbsPending_ = true;
  int pendingTab_ = -1;
  CoverSize continueCover_;
  CoverSize recentCover_;

  void loadData();
  void buildTargets();
  void moveFocus(int delta);
  void activate(int target);
  void openTab(int tab);
  void generateMissingThumbs();
  bool drawCover(const RecentBook& book, int x, int y, int w, int h) const;
  void drawCoverPlaceholder(const RecentBook& book, int x, int y, int w, int h) const;
  bool isFocused(int target) const;
  void drawWeek(int x, int y, int w, int h) const;
};
