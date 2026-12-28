#pragma once

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include <atomic>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "activities/ScreenTransitionRefresh.h"
#include "network/ContentInstaller.h"
#include "util/ButtonNavigator.h"

// xteink-pokemon (PLAN 124): Settings > Reader > Download dictionaries and Settings > Apps & features > Download
// voices. Opened after a network boot (NetworkBootTarget::DOWNLOAD_CONTENT): joins Wi-Fi, shows the published list,
// installs a pack or removes one it installed.
class ContentDownloadActivity final : public Activity {
 public:
  ContentDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, content::Kind kind);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state == LOADING || state == DOWNLOADING; }
  bool skipLoopDelay() override { return true; }

 private:
  enum State { WIFI, LOADING, LIST, DOWNLOADING, DONE, FAILED };
  struct Row {
    content::Status status = content::Status::Missing;
    std::string label;
    std::string subtitle;
  };

  const content::Kind kind;
  State state = WIFI;
  ScreenTransitionRefresh screenTransitionRefresh;
  ButtonNavigator buttonNavigator;
  std::vector<content::Pack> packs;
  std::vector<Row> rows;
  content::Result result = content::Result::Ok;
  int selected = 0;
  int percent = 0;
  bool listLoaded = false;
  bool cancelRequested = false;
  bool installedAny = false;

  using UiApp = freeink::ui::FreeInkApp<20, 4>;
  freeink::ui::GfxRendererTarget uiTarget;  // must precede `app`: the app holds a reference to it
  UiApp app;
  std::atomic<bool> uiReady{false};
  int visibleRows = 1;
  int topIndex = 0;

  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiApp::ScreenType& screen);
  const char* title() const;
  bool pollCancel();
  void setState(State next);
  void loadList();
  void refreshRow(size_t index);
  void activateSelected();
  void downloadSelected();
  void backFromMessage();
};
