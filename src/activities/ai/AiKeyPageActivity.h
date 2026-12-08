#pragma once

#if CROSSINK_AI

#include <memory>
#include <string>

#include "activities/Activity.h"

class WebServer;

// Settings > System > AI > Add keys from a phone (xteink-pokemon, after inkdesk-metalio's /ai page): joins the last
// Wi-Fi network, serves a small page on port 80 and shows its address as a QR code with a 6-digit pairing code in the
// URL. A key pasted there is saved only when the code matches; it travels in the POST body, is kept in NVS (AiConfig),
// never logged, and the screen shows its last four characters.
class AiKeyPageActivity final : public Activity {
 public:
  AiKeyPageActivity(GfxRenderer& renderer, MappedInputManager& input);
  ~AiKeyPageActivity() override;
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  enum class State : uint8_t { Joining, Serving, Failed };
  State state = State::Joining;
  bool wifiStarted = false;
  uint32_t startedMs = 0;
  std::string error;
  std::string url;
  char code[8] = {};
  int saved = 0;  // keys saved while the page is open
  std::unique_ptr<WebServer> server;

  void startServer();
  void handlePage();
  void handleSave();
  std::string pageHtml(const char* message) const;
};

#endif  // CROSSINK_AI
