#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// xteink-pokemon: a footnote's text in a sheet over the bottom of the page (the page stays on screen above it).
// Long notes are paged (Next/Previous, a swipe, or a tap on the sheet). Back, or a tap above the sheet, closes it;
// Confirm or the "Open full page" button returns a FootnoteResult so the reader opens the note's full-page view as
// before. The text comes from booksearch::FootnoteTextExtractor (EpubReaderActivity::tryShowFootnoteSheet).
class FootnoteSheetActivity final : public Activity {
 public:
  FootnoteSheetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string label, std::string text,
                        std::string href);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }
  // Drawn over the reader's page: the manager redraws the page first when a full-screen child covered it.
  bool requiresFreshBackdrop() const override { return true; }

 private:
  struct Layout {
    int left = 0, right = 0, top = 0, bottom = 0;  // the sheet
    int bodyTop = 0, bodyBottom = 0;
    int buttonX = 0, buttonY = 0, buttonW = 0, buttonH = 0;  // "Open full page" (touch)
    int lineHeight = 1;
    int linesPerPage = 1;
  };

  Layout computeLayout();
  void wrapText(int width, int fontId);
  void openFull();
  void dismiss();
  void turn(int delta);

  std::string label;
  std::string text;
  std::string href;
  std::vector<std::string> lines;  // wrapped lines; "" marks a paragraph gap
  int wrappedWidth = -1;
  int page = 0;
  int pageCount = 1;
  Layout layout;
  ButtonNavigator buttonNavigator;
  bool ignoreInitialBackRelease = false;
  bool ignoreInitialConfirmRelease = false;
  bool ignoreInitialPowerRelease = false;
};
