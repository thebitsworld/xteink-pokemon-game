#pragma once

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include <atomic>

#include "activities/Activity.h"
#include "platform/PlusHeadset.h"
#include "platform/PlusUsbAudio.h"
#include "util/ButtonNavigator.h"

// Metalio Plus: Settings > System > Device > Sound output (src/platform/PlusHeadset, PlusUsbAudio). Where the sound
// goes, back to the speaker, USB-C earbuds (CROSSINK_USB_AUDIO builds and the Plus simulator), a search for Bluetooth
// headphones listing what it finds (tap one to connect), and forgetting the saved pair. The list follows both states
// as they change; leaving the screen without a Bluetooth connection puts the chip back on the speaker, unless retry
// rounds run (shown as "retrying (n/5)"; "Use the speaker" cancels them).
class PlusHeadsetActivity final : public Activity {
  using UiApp = freeink::ui::FreeInkApp<28, 4>;

 public:
  PlusHeadsetActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class RowKind : uint8_t { Output, Speaker, UsbC, TestTone, Search, Device, Forget };
  static constexpr int kMaxRows = 6 + plus_headset::kMaxDevices;

  ButtonNavigator buttonNavigator;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  freeink::ui::ListItem rows[kMaxRows]{};
  RowKind kinds[kMaxRows]{};
  int rowCount = 0;
  int selectedIndex = 0;
  uint32_t seenGeneration = 0;
  uint32_t seenUsbGeneration = 0;

  plus_headset::Device found[plus_headset::kMaxDevices]{};
  int foundCount = 0;
  plus_headset::Device savedDevice{};
  bool hasSaved = false;
  bool searched = false;
  bool toneShown = false;  // the tone row's subtitle says it plays

  char outputValue[40] = {};
  char outputSubtitle[96] = {};
  char retryText[64] = {};
  char forgetLabel[64] = {};
  char usbValue[48] = {};
  char usbSubtitle[112] = {};
  char deviceLabels[plus_headset::kMaxDevices][40] = {};

  void rebuildRows();
  void describeUsb(bool& active);
  void activate(int row);
  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
};
