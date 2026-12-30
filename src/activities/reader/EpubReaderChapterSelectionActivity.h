#pragma once
#include <Epub.h>
#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include <array>
#include <atomic>
#include <memory>
#include <string>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"
#include "util/TocFolding.h"

class EpubReaderChapterSelectionActivity final : public Activity {
  friend struct TocFoldingSmokeTest;
  using UiApp = freeink::ui::FreeInkApp<20, 4>;
  static constexpr size_t CHAPTER_WINDOW_SIZE = 20;

  std::shared_ptr<Epub> epub;
  std::string epubPath;
  ButtonNavigator buttonNavigator;
  bool ignoreInitialUpRelease = false;
  bool ignoreInitialDownRelease = false;
  // Select held since before the list opened: that hold folds nothing.
  bool ignoreInitialConfirmHold = false;
  bool confirmHoldHandled = false;
  int currentTocIndex = 0;
  int selectorIndex = 0;  // an entry of the contents, not a row
  // Entries under others can be folded (PLAN 254). Changed under the RenderLock only.
  TocFolding folding;
  bool foldingChanged = false;
  int foldTouchX = 0;  // a tap from here to the right edge of a row with entries under it folds
  int tapX = -1;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  int visibleRows = 1;
  int topIndex = 0;  // a row
  bool initialViewportPending = true;
  std::array<std::string, CHAPTER_WINDOW_SIZE> labelWindow{};
  std::array<freeink::ui::ListItem, CHAPTER_WINDOW_SIZE> itemWindow{};

  static void chapterScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildChapterScreen(UiApp::ScreenType& screen);
  void selectChapter();
  void loadFolding();
  bool loadSavedLevels();
  bool readLevels();
  void saveFolding();
  void toggleFold(int tocIndex, bool followSelection);
  // Holding Select: folds or unfolds the entry, or folds what it is under.
  void foldSelected();

 public:
  EpubReaderChapterSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                     const std::shared_ptr<Epub>& epub, const std::string& epubPath,
                                     int currentTocIndex);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }
};
