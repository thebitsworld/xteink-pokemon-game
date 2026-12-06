#pragma once
#include <I18n.h>

#include <string>

#include "activities/Activity.h"

class QrDisplayActivity final : public Activity {
 public:
  // title: the header (default "Display QR"); readerScreen false outside a book (xteink-pokemon, About's issue link).
  explicit QrDisplayActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const std::string& textPayload,
                             const char* title = nullptr, bool readerScreen = true)
      : Activity("QrDisplay", renderer, mappedInput),
        textPayload(textPayload),
        title(title),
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
  bool readerScreen = true;
};
