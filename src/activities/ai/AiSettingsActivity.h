#pragma once

#if CROSSINK_AI

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>
#include <ai_proto.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Settings > System > AI (xteink-pokemon, after inkdesk-metalio's ai_settings_view): who answers typed questions, its
// model and thinking level, the keys (their last four characters; remove one), adding keys from a phone
// (AiKeyPageActivity) and updating each vendor's model list over Wi-Fi.
class AiSettingsActivity final : public Activity {
 public:
  // Full: Settings > System > AI. PickText / PickVoice: "Change AI" from the Ask AI menu, the answer screen or the
  // assistant screen - only who answers (typed questions or the voice assistant), its model and thinking level.
  enum class Mode : uint8_t { Full, PickText, PickVoice };
  AiSettingsActivity(GfxRenderer& renderer, MappedInputManager& input, Mode mode = Mode::Full);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  using UiApp = freeink::ui::FreeInkApp<24, 4>;
  enum class RowKind : uint8_t {
    Vendor,
    Model,
    Effort,
    ReadAloud,
    AnswerVoice,
    VoiceVendor,
    VoiceModel,
    Language,
    AddKeys,
    CustomService,
    Key,
    Refresh
  };
  struct Row {
    RowKind kind;
    uint8_t vendor;  // Key rows: the AiVendor
  };

  Mode mode = Mode::Full;
  ButtonNavigator buttonNavigator;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  int selectedIndex = 0;
  int visibleRows = 1;
  int topIndex = 0;
  std::vector<Row> rows;
  std::vector<std::string> labels;
  std::vector<std::string> subtitles;

  // Updating the model list: Wi-Fi, then AiRefreshModels on a task of its own.
  struct Refresh;
  std::shared_ptr<Refresh> refresh;
  bool refreshWifiStarted = false;
  std::string refreshStatus;

  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiApp::ScreenType& screen);
  void rebuildRows();
  void activate(const Row& row);
  void pickVendor();
  void pickModel(AiVendor vendor);
  void pickVoiceVendor();
  void pickVoiceModel();
  void pickLanguage();
  void pickCustomService();
  void askRemoveKey(uint8_t vendor);
  void startRefresh();
  void endRefresh();
};

#endif  // CROSSINK_AI
