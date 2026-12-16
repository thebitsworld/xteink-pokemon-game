#pragma once

#include <I18nKeys.h>

#include <cstdint>
#include <vector>

#include "activities/Activity.h"
#include "components/themes/BaseTheme.h"

// xteink-pokemon (PLAN 178): the getting-started guide. Pushed once over Home on a new install (APP_STATE.welcomeStep
// below WELCOME_DONE), and from Settings > System > Updates > Getting started. Seven steps: language, Wi-Fi, fonts and
// dictionary, sleep screen, features, getting books in, tips. Every step can be skipped; a step that leaves for
// Settings or restarts into a download keeps its place, and the guide comes back over Home where it was.
class WelcomeActivity final : public Activity {
 public:
  static constexpr uint8_t WELCOME_DONE = 255;
  static constexpr int STEP_COUNT = 7;

  // fromSettings: opened again by hand (finishing it changes nothing in the saved state).
  WelcomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromSettings);
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool allowGlobalHomeSwipeGesture() const override { return false; }

 private:
  enum class Kind : uint8_t { Note, Radio, Toggle, Action };
  enum class Act : uint8_t {
    None,
    LanguagePicker,
    LanguageDownloads,
    Wifi,
    DownloadFonts,
    SleepScreen,
    FeaturePokemon,
    FeatureVanQuyen,
    FeatureApps,
    FeatureSlideshow,
    AiSettings,
    FileTransfer,
  };
  struct Item {
    Kind kind = Kind::Note;
    Act act = Act::None;
    StrId label = StrId::_COUNT;
    StrId detail = StrId::_COUNT;  // a line under the label (StrId::_COUNT for none)
    const char* literal = nullptr; // a label not in the string table (a brand name)
    uint8_t value = 0;             // Radio: the raw setting value it stands for
  };

  bool fromSettings;
  int step = 0;  // 0-based
  int focus = 0;
  int scrollY = 0;
  int contentH = 0;  // last render: the step's whole height, and the part on the screen
  int viewH = 0;
  bool followFocus = true;  // the render keeps the focused row on the screen (off while Up / Down scroll the notes)
  std::vector<Item> items;
  std::vector<Rect> itemRects;  // last render, screen coordinates (h 0 when not drawn)
  bool backSeen = false;

  void buildItems();
  bool focusable(const Item& item) const;
  void moveFocus(int delta);
  void goToStep(int next);
  void activate(int index);
  void finishGuide();
  void rememberStep();  // persists the step so the guide comes back to it after a restart or Settings
  void leaveForSettings(bool languageDownloads);
  bool isOn(const Item& item) const;
  const char* labelOf(const Item& item) const;
  StrId stepTitle() const;
  StrId stepBody() const;
};
