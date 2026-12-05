#pragma once

#if CROSSINK_AUDIOBOOK

#include <string>
#include <vector>

#include "activities/UiListActivity.h"
#include "activities/audiobook/AudiobookLibrary.h"

// Apps > Audiobooks (xteink-pokemon, Metalio Plus): the books on the card, each with where it was left
// ("Chapter 3/12 · 45%"); a row opens the player (AudiobookPlayerActivity).
class AudiobookListActivity final : public UiListActivity {
 public:
  AudiobookListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;

 private:
  std::vector<audiobook::BookEntry> books;
  std::vector<std::string> subtitles;
  std::vector<freeink::ui::ListItem> rows;

  void reload();
  int listCount() const override { return static_cast<int>(rows.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void drawChrome() override {}
};

#endif  // CROSSINK_AUDIOBOOK
