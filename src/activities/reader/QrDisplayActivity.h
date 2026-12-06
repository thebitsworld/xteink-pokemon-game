#pragma once
#include <I18n.h>

#include <string>
#include <utility>

#include "activities/Activity.h"

class QrDisplayActivity final : public Activity {
 public:
  // title: the header (default "Display QR"); caption: a few lines under the code (xteink-pokemon, About's issue link).
  explicit QrDisplayActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& textPayload,
                             const char* title = nullptr, std::string caption = {}, bool readerScreen = true)
      : Activity("QrDisplay", renderer, mappedInput),
        textPayload(textPayload),
        title(title),
        caption(std::move(caption)),
        readerScreen(readerScreen) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return readerScreen; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }

 private:
  std::string textPayload;
  const char* title = nullptr;
  std::string caption;
  bool readerScreen = true;
};
