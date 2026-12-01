#include <gtest/gtest.h>

#include <algorithm>
#include <functional>
#include <string>

#include "components/OptionPopup.h"

namespace {

std::string noteText(const char* text) { return text ? text : ""; }

class PopupTouchHarness {
 public:
  explicit PopupTouchHarness(MappedInputManager& input) : input(input) {}

  void touchPopup(OptionPopup& popup, const int optionY, const std::function<void()>& requestUpdate) {
    input.injectTouchDown(400, optionY);
    ASSERT_TRUE(popup.handleInput(input, requestUpdate));
    input.injectTouchRelease(400, optionY);
    ASSERT_TRUE(popup.handleInput(input, requestUpdate));
  }

 private:
  MappedInputManager& input;
};

TEST(OptionPopup, ConsecutiveTouchSelectionsDoNotLoseSecondRelease) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  PopupTouchHarness touch(input);
  int firstSelections = 0;
  int secondSelections = 0;

  const char* firstOptions[] = {"First"};
  const char* secondOptions[] = {"Second"};
  popup.show("First popup", firstOptions, 1, 0, [&](const int selectedIndex) {
    EXPECT_EQ(selectedIndex, 0);
    ++firstSelections;
    // Quick Actions immediately reuses the popup for the next choice.
    popup.show("Second popup", secondOptions, 1, 0, [&](const int nextIndex) {
      EXPECT_EQ(nextIndex, 0);
      ++secondSelections;
    });
  });

  popup.render(renderer);
  touch.touchPopup(popup, popup.simulatorOptionRect(0).y + 10, [] {});
  EXPECT_EQ(firstSelections, 1);
  EXPECT_EQ(secondSelections, 0);
  ASSERT_TRUE(popup.isActive());

  popup.render(renderer);
  touch.touchPopup(popup, popup.simulatorOptionRect(0).y + 10, [] {});
  EXPECT_EQ(firstSelections, 1);
  EXPECT_EQ(secondSelections, 1);
  EXPECT_FALSE(popup.isActive());
}

TEST(OptionPopup, MenuAndSortDecorationsDoNotLeakToNextPopup) {
  GfxRenderer renderer;
  OptionPopup popup;
  const char* options[] = {"First", "Second"};

  popup.show("Sort", options, 2, 0, [](const int) {});
  popup.setDividerAfterOption(0);
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorDividerAfterOption(), 0);
  EXPECT_FALSE(popup.simulatorSelectionArrow());

  popup.show("Menu", options, 2, 0, [](const int) {});
  EXPECT_EQ(popup.simulatorDividerAfterOption(), -1);
  popup.setSelectionArrow(true);
  popup.render(renderer);
  EXPECT_TRUE(popup.simulatorSelectionArrow());

  popup.show("Other", options, 2, 0, [](const int) {});
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorDividerAfterOption(), -1);
  EXPECT_FALSE(popup.simulatorSelectionArrow());
}

TEST(OptionPopup, NotesFollowHighlightAndResetOnReuse) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  const char* options[] = {"Directional", "Legacy"};
  popup.show("Navigation", options, 2, 0, [](const int) {});
  popup.setOptionNotes({{"Front:", "Up/Down", "Side:", "Left/Right"}, {"Front:", "Up/Down", "Side:", "Up/Down"}});
  popup.render(renderer);
  EXPECT_EQ(noteText(popup.simulatorNote().boldLabel), "Front:");
  EXPECT_EQ(noteText(popup.simulatorNote().body), "Up/Down");
  EXPECT_EQ(noteText(popup.simulatorNote().secondBoldLabel), "Side:");
  EXPECT_EQ(noteText(popup.simulatorNote().secondBody), "Left/Right");

  ButtonNavigator::injectNextRelease();
  popup.handleInput(input, [] {});
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorSelectedIndex(), 1);
  EXPECT_EQ(noteText(popup.simulatorNote().secondBody), "Up/Down");

  popup.show("Other", options, 2, 0, [](const int) {}, {"Note:", "Existing note"});
  popup.render(renderer);
  EXPECT_EQ(noteText(popup.simulatorNote().boldLabel), "Note:");
  EXPECT_EQ(noteText(popup.simulatorNote().body), "Existing note");
  EXPECT_TRUE(noteText(popup.simulatorNote().secondBoldLabel).empty());
  EXPECT_TRUE(noteText(popup.simulatorNote().secondBody).empty());
}

TEST(OptionPopup, PowerConfirmSelectionSuppressesItsPowerRelease) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  int selections = 0;

  const char* options[] = {"Toggle Frontlight"};
  popup.show("Quick Actions", options, 1, 0, [&](const int selectedIndex) {
    EXPECT_EQ(selectedIndex, 0);
    ++selections;
  });

  input.injectPowerConfirmPress();
  EXPECT_TRUE(popup.handleInput(input, [] {}));

  EXPECT_EQ(selections, 1);
  EXPECT_FALSE(popup.isActive());
  EXPECT_TRUE(input.isPowerReleaseSuppressed());

  input.injectPowerConfirmRelease();
  EXPECT_FALSE(input.wasReleased(MappedInputManager::Button::Power));
  // The global dispatcher and active reader can both observe the same
  // hardware release edge in one loop; neither may run the shortcut.
  EXPECT_FALSE(input.wasReleased(MappedInputManager::Button::Power));

  input.advanceInputFrame();
  input.injectPowerConfirmPress();
  input.injectPowerConfirmRelease();
  EXPECT_TRUE(input.wasReleased(MappedInputManager::Button::Power));
}

TEST(OptionPopup, DisabledTouchOptionDoesNotSelect) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  PopupTouchHarness touch(input);
  int selections = 0;

  const char* options[] = {"Unavailable"};
  popup.show("Sync & Transfer", options, 1, 0, [&](const int) { ++selections; });
  popup.setDisabledOptions({true});

  popup.render(renderer);
  touch.touchPopup(popup, popup.simulatorOptionRect(0).y + 10, [] {});
  EXPECT_EQ(selections, 0);
  EXPECT_TRUE(popup.isActive());
}

TEST(OptionPopup, InertRowIgnoresTouchAndConfirmAndResetsOnReuse) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  PopupTouchHarness touch(input);
  int selections = 0;
  const char* options[] = {"English: Built in"};
  popup.show("Packs", options, 1, 0, [&](int) { ++selections; });
  popup.setInertOptionIndex(0);
  popup.render(renderer);
  touch.touchPopup(popup, popup.simulatorOptionRect(0).y + 10, [] {});
  EXPECT_TRUE(popup.isActive());
  EXPECT_EQ(selections, 0);
  input.injectPowerConfirmPress();
  popup.handleInput(input, [] {});
  EXPECT_TRUE(popup.isActive());
  EXPECT_EQ(selections, 0);
  input.injectPowerConfirmRelease();
  input.advanceInputFrame();
  popup.show("Other", options, 1, 0, [&](int) { ++selections; });
  popup.render(renderer);
  touch.touchPopup(popup, popup.simulatorOptionRect(0).y + 10, [] {});
  EXPECT_EQ(selections, 1);
  EXPECT_FALSE(popup.isActive());
}

TEST(OptionPopup, InertTouchPreservesAnotherRowsHighlightAndConfirmAction) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  int selected = -1;
  const char* options[] = {"English: Built in", "German: Install"};
  popup.show("Packs", options, 2, 1, [&](int value) { selected = value; });
  popup.setInertOptionIndex(0);
  popup.render(renderer);
  EXPECT_FALSE(popup.simulatorOptionDisabled(0));
  const auto row = popup.simulatorOptionRect(0);
  input.injectTouchDown(row.x + row.width / 2, row.y + row.height / 2);
  popup.handleInput(input, [] {});
  input.injectTouchRelease(row.x + row.width / 2, row.y + row.height / 2);
  popup.handleInput(input, [] {});
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorSelectedIndex(), 1);
  EXPECT_EQ(selected, -1);
  input.injectPowerConfirmPress();
  popup.handleInput(input, [] {});
  EXPECT_EQ(selected, 1);
}

TEST(OptionPopup, OutsideTouchDismissesWhenEnabled) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;

  const char* options[] = {"Action"};
  popup.show("Image actions", options, 1, 0, [](const int) {});
  popup.setDismissOnOutsideTouchDown(true);

  input.injectTouchDown(0, 0);
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  EXPECT_FALSE(popup.isActive());

  input.injectTouchRelease(0, 0);
  int touchX = 0;
  int touchY = 0;
  EXPECT_FALSE(input.wasScreenTapped(touchX, touchY));
}

TEST(OptionPopup, ButtonNavigationSkipsDisabledOptions) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  int selectedIndex = -1;

  const char* options[] = {"Sync Progress", "Nearby Position Sync", "Send to Nearby Device"};
  popup.show("Sync & Transfer", options, 3, 2, [&](const int index) { selectedIndex = index; });
  popup.setDisabledOptions({true, true, false});

  ButtonNavigator::injectNextRelease();
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  input.injectPowerConfirmPress();
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  EXPECT_EQ(selectedIndex, 2);
}

TEST(OptionPopup, SwipeMovesByAVisiblePage) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  PopupTouchHarness touch(input);
  int selectedIndex = -1;

  std::vector<std::string> options;
  for (int i = 0; i < 25; ++i) options.push_back(std::to_string(i));
  popup.show("Long popup", options, 0, [&](const int index) { selectedIndex = index; });
  popup.render(renderer);
  const int page = popup.simulatorVisibleOptionCount();
  ASSERT_GT(page, 1);
  ASSERT_LT(page, 25);

  input.injectSwipe(MappedInputManager::SwipeDir::Up);
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorFirstOptionIndex(), page);
  touch.touchPopup(popup, popup.simulatorOptionRect(page).y + 10, [] {});
  EXPECT_EQ(selectedIndex, page);

  popup.show("Long popup", options, 24, [&](const int index) { selectedIndex = index; });
  popup.render(renderer);
  const int lastPage = popup.simulatorFirstOptionIndex();
  input.injectSwipe(MappedInputManager::SwipeDir::Down);
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  popup.render(renderer);
  const int previous = std::max(0, lastPage - page);
  EXPECT_EQ(popup.simulatorFirstOptionIndex(), previous);
  touch.touchPopup(popup, popup.simulatorOptionRect(previous).y + 10, [] {});
  EXPECT_EQ(selectedIndex, previous);
}

TEST(OptionPopup, SwipeDoesNotHighlightTheTouchDownOption) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;

  std::vector<std::string> options;
  for (int i = 0; i < 25; ++i) options.push_back(std::to_string(i));
  popup.show("Long popup", options, 0, [](const int) {});
  popup.render(renderer);
  const int page = popup.simulatorVisibleOptionCount();

  // The second visible row is a tentative touch target. Do not redraw it as
  // selected until the contact completes as a tap rather than a swipe.
  input.injectTouchDown(400, popup.simulatorOptionRect(1).y + 10);
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorSelectedIndex(), 0);

  input.injectSwipe(MappedInputManager::SwipeDir::Up);
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorSelectedIndex(), 0);
  EXPECT_EQ(popup.simulatorFirstOptionIndex(), page);
}

TEST(OptionPopup, SwipeKeepsDisabledDestinationUnselectableWithoutWrapping) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  PopupTouchHarness touch(input);
  int selectedIndex = -1;

  std::vector<std::string> options;
  for (int i = 0; i < 25; ++i) options.push_back(std::to_string(i));
  popup.show("Long popup", options, 0, [&](const int index) { selectedIndex = index; });
  popup.render(renderer);
  const int page = popup.simulatorVisibleOptionCount();
  std::vector<bool> disabled(25, false);
  disabled[page] = true;
  popup.setDisabledOptions(std::move(disabled));

  input.injectSwipe(MappedInputManager::SwipeDir::Up);
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  popup.render(renderer);
  touch.touchPopup(popup, popup.simulatorOptionRect(page).y + 10, [] {});
  EXPECT_EQ(selectedIndex, -1);
  EXPECT_TRUE(popup.isActive());

  touch.touchPopup(popup, popup.simulatorOptionRect(page + 1).y + 10, [] {});
  EXPECT_EQ(selectedIndex, page + 1);
}

TEST(OptionPopup, CalibratedRowsStayVisibleAndReceiveTheirOwnTouches) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  const std::array<int, 4> cases[] = {{9, 3, 3, 3}, {0, 0, 0, 0}, {32, 32, 32, 32}, {21, 7, 32, 13}};
  for (const auto& edges : cases) {
    renderer.insets = edges;
    OptionPopup popup;
    int selected = -1;
    const char* options[] = {"One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight"};
    popup.show("Calibration options", options, 8, 0, [&](int index) { selected = index; });
    popup.render(renderer);
    const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    // The sheet shows as many rows as fit; each one stays inside the calibrated area.
    const int visible = popup.simulatorVisibleOptionCount();
    ASSERT_GT(visible, 0);
    for (int i = 0; i < visible; ++i) {
      const auto row = popup.simulatorOptionRect(i);
      EXPECT_GE(row.x, safe.x);
      EXPECT_GE(row.y, safe.y);
      EXPECT_LE(row.x + row.width, safe.x + safe.width);
      EXPECT_LE(row.y + row.height, safe.y + safe.height);
    }
    const int last = visible - 1;
    const auto row = popup.simulatorOptionRect(last);
    const int x = row.x + row.width / 2;
    const int y = row.y + row.height / 2;
    input.injectTouchDown(x, y);
    popup.handleInput(input, [] {});
    input.injectTouchRelease(x, y);
    popup.handleInput(input, [] {});
    EXPECT_EQ(selected, last);
    input.advanceInputFrame();
  }
}

}  // namespace

TEST(OptionPopup, BorrowedDisabledOptionsAndOwnedReuse) {
  GfxRenderer renderer;
  HalGPIO gpio;
  MappedInputManager input(gpio, renderer);
  OptionPopup popup;
  std::vector<std::string> names{"English", "Duplicate", "Community"};
  std::vector<bool> disabled{false, true, false};
  int selected = -1;
  popup.showBorrowed(STR_SAVE, OptionLabels(names, disabled), 0, [&](int index) { selected = index; });
  ButtonNavigator::injectNextRelease();
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorSelectedIndex(), 2);
  input.injectPowerConfirmPress();
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  EXPECT_EQ(selected, 2);
  popup.clear();
  names.clear();
  disabled.clear();
  const char* owned[] = {"Owned"};
  popup.show("Reuse", owned, 1, 0, [&](int index) { selected = index + 10; });
  popup.render(renderer);
  EXPECT_EQ(popup.simulatorSelectedIndex(), 0);
  input.injectPowerConfirmPress();
  EXPECT_TRUE(popup.handleInput(input, [] {}));
  EXPECT_EQ(selected, 10);
}
