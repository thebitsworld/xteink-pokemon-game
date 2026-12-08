#pragma once

#if CROSSINK_AUDIOBOOK

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "activities/audiobook/AudiobookLibrary.h"
#include "components/TouchActionButtons.h"  // Rect

// Apps > Audiobooks (xteink-pokemon, Metalio Plus): the books on the card in pages of rows - cover, title, author and
// where it was left ("Chapter 3/12 · 45%"). A row opens the player (AudiobookPlayerActivity) on that book. Opened
// with `openCurrent`, it goes straight on to the player of the book already open (the Apps tile while a book plays).
// Titles and covers come from the cache at once; what is missing is read and made one book per pass, after the
// first draw, so a card with many books lists at once.
class AudiobookListActivity final : public Activity {
 public:
  AudiobookListActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool openCurrent);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  struct Row {
    audiobook::BookEntry entry;
    audiobook::BookMeta meta;
    bool metaRead = false;
    std::string cover;  // "" = none (yet)
    bool coverTried = false;
    std::string progress;
  };

  bool openCurrent;
  std::vector<Row> rows;
  int selected = 0;
  int page = 0;
  int perPage = 1;
  unsigned long lastDrawMs = 0;
  bool pendingRedraw = false;
  Rect header;
  std::vector<Rect> rowRects;  // this page's rows, as drawn

  void reload();
  void refreshProgress();
  void openBook(int index);
  int pageCount() const;
  // One missing title or cover on this page; true when something was done.
  bool fillOne();
};

#endif  // CROSSINK_AUDIOBOOK
