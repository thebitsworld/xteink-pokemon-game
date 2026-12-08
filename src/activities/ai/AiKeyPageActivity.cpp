#include "AiKeyPageActivity.h"

#if CROSSINK_AI

#include <I18n.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>

#include <cstdio>

#include "BluetoothInput.h"
#include "ai/ai_config.h"
#include "ai/ai_net.h"
#include "ai/ai_setup.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/QrUtils.h"

namespace {
constexpr uint32_t kJoinTimeoutMs = 20000;

// The vendors whose keys the page takes, with the form field names (AiVendorId).
constexpr AiVendor kKeyed[] = {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude, AiVendor::kCustom};

std::string htmlEscape(const std::string& s) {
  std::string out;
  for (const char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      case '>': out += "&gt;"; break;
      case '"': out += "&quot;"; break;
      default: out += c;
    }
  }
  return out;
}

bool noJobRunning() { return false; }
}  // namespace

AiKeyPageActivity::AiKeyPageActivity(GfxRenderer& renderer, MappedInputManager& input)
    : Activity("AiKeyPage", renderer, input) {}

AiKeyPageActivity::~AiKeyPageActivity() = default;

void AiKeyPageActivity::onEnter() {
  Activity::onEnter();
  aiPrepare();
  std::snprintf(code, sizeof(code), "%06lu", static_cast<unsigned long>(esp_random() % 1000000UL));
  bt::pauseForWifi();
  error = AiWifiBegin(&wifiStarted);
  state = error.empty() ? State::Joining : State::Failed;
  startedMs = millis();
  requestUpdate();
}

void AiKeyPageActivity::onExit() {
  if (server) server->stop();
  server.reset();
  if (wifiStarted) AiWifiDown();
  wifiStarted = false;
  bt::resumeAfterWifi(&noJobRunning);
  Activity::onExit();
}

void AiKeyPageActivity::startServer() {
  server.reset(new (std::nothrow) WebServer(80));
  if (!server) {
    state = State::Failed;
    error = AiText("Not enough memory", "Không đủ bộ nhớ");
    return;
  }
  server->on("/ai", HTTP_GET, [this] { handlePage(); });
  server->on("/ai", HTTP_POST, [this] { handleSave(); });
  server->onNotFound([this] {
    server->sendHeader("Location", "/ai");
    server->send(302, "text/plain", "");
  });
  server->begin();
  url = "http://" + std::string(WiFi.localIP().toString().c_str()) + "/ai?c=" + code;
  state = State::Serving;
}

std::string AiKeyPageActivity::pageHtml(const char* message) const {
  const AiConfig& cfg = AiConfig::Get();
  std::string html =
      "<!doctype html><html><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'>"
      "<title>AI keys</title><style>body{font-family:sans-serif;max-width:32em;margin:1em auto;padding:0 1em}"
      "label{display:block;margin-top:1em;font-weight:bold}input{width:100%;padding:.5em;font-size:1em;"
      "box-sizing:border-box}button{margin-top:1.5em;padding:.7em 2em;font-size:1em}.m{padding:.6em;"
      "background:#eee}</style></head><body><h2>";
  html += AiText("AI keys for the reader", "Key AI cho máy đọc");
  html += "</h2>";
  if (message && *message) html += std::string("<p class=m>") + htmlEscape(message) + "</p>";
  html += "<p>";
  html += AiText("Paste an API key into the box of its service. Empty boxes keep the key the reader has. The key is "
                 "stored on the reader and sent only to that service.",
                 "Dán API key vào ô của dịch vụ đó. Ô để trống thì giữ key máy đang có. Key chỉ lưu trên máy đọc và "
                 "chỉ gửi tới dịch vụ đó.");
  html += "</p><form method=post action='/ai'><label>";
  html += AiText("Pairing code (on the reader's screen)", "Mã ghép (trên màn hình máy đọc)");
  html += "</label><input name=code inputmode=numeric autocomplete=off value='";
  html += htmlEscape(server ? server->arg("c").c_str() : "");
  html += "'>";
  for (const AiVendor v : kKeyed) {
    if (v == AiVendor::kCustom) {
      // PLAN 106d: an OpenAI-compatible service - its address (a preset or any), its model, then its key below.
      html += "<h3>";
      html += AiText("OpenAI-compatible service (Groq, OpenRouter, Cerebras...)",
                     "Dịch vụ kiểu OpenAI (Groq, OpenRouter, Cerebras...)");
      html += "</h3><label>";
      html += AiText("Address (base URL)", "Địa chỉ (base URL)");
      html += "</label><input name=curl list=presets autocomplete=off spellcheck=false placeholder='https://.../v1' "
              "value='";
      html += htmlEscape(cfg.CustomUrl());
      html += "'><datalist id=presets>";
      for (const AiCustomPreset& p : AiCustomPresets()) {
        html += std::string("<option value='") + p.base_url + "'>" + p.name + "</option>";
      }
      html += "</datalist><p>";
      for (const AiCustomPreset& p : AiCustomPresets()) {
        html += std::string(p.name) + ": " + p.base_url + " (" + AiText("key at ", "lấy key ở ") + p.key_url + ")<br>";
      }
      html += "</p><label>";
      html += AiText("Model (empty: the service's default)", "Mô hình (để trống: mặc định của dịch vụ)");
      html += "</label><input name=cmodel autocomplete=off spellcheck=false value='";
      const std::string model = cfg.Model(AiVendor::kCustom);
      html += htmlEscape(model);
      html += "'>";
    }
    html += std::string("<label>") + (v == AiVendor::kCustom ? AiText("Key of that service", "Key của dịch vụ đó")
                                                              : AiVendorName(v));
    const std::string tail = cfg.KeyTail(v);
    if (!tail.empty()) html += " (" + htmlEscape(tail) + ")";
    html += std::string("</label><input name=") + AiVendorId(v) + " autocomplete=off spellcheck=false>";
  }
  html += "<button type=submit>";
  html += AiText("Save", "Lưu");
  html += "</button></form></body></html>";
  return html;
}

void AiKeyPageActivity::handlePage() { server->send(200, "text/html; charset=utf-8", pageHtml(nullptr).c_str()); }

void AiKeyPageActivity::handleSave() {
  if (server->arg("code") != code) {
    server->send(403, "text/html; charset=utf-8",
                 pageHtml(AiText("Wrong pairing code: use the one on the reader's screen.",
                                 "Sai mã ghép: dùng mã trên màn hình máy đọc."))
                     .c_str());
    return;
  }
  int stored = 0, rejected = 0;
  // The custom service's address and model first (its key below needs them to be usable).
  const String customUrl = server->arg("curl");
  if (customUrl.length() > 0 && customUrl.c_str() != AiConfig::Get().CustomUrl()) {
    if (AiConfig::Get().SetCustomUrl(customUrl.c_str())) {
      ++stored;
    } else {
      ++rejected;
    }
  }
  const String customModel = server->arg("cmodel");
  if (customModel.length() > 0 && customModel.c_str() != AiConfig::Get().Model(AiVendor::kCustom)) {
    AiConfig::Get().SetModel(AiVendor::kCustom, customModel.c_str());
    ++stored;
  }
  for (const AiVendor v : kKeyed) {
    const String value = server->arg(AiVendorId(v));
    if (value.length() == 0) continue;
    if (AiConfig::Get().SetKey(v, value.c_str())) {
      ++stored;
    } else {
      ++rejected;
    }
  }
  saved += stored;
  char message[160];
  std::snprintf(message, sizeof(message), "%s: %d%s", AiText("Keys saved", "Đã lưu key"), stored,
                rejected ? AiText(" (some did not look like keys)", " (có ô không giống key)") : "");
  server->send(200, "text/html; charset=utf-8", pageHtml(message).c_str());
  requestUpdate();
}

void AiKeyPageActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
    finish();
    return;
  }
  if (state == State::Joining) {
    if (WiFi.status() == WL_CONNECTED) {
      startServer();
      requestUpdate();
    } else if (millis() - startedMs > kJoinTimeoutMs) {
      state = State::Failed;
      error = AiText("Wi-Fi did not connect", "Không kết nối được Wi-Fi");
      requestUpdate();
    }
  } else if (state == State::Serving && server) {
    server->handleClient();
  }
}

void AiKeyPageActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, tr(STR_AI_ADD_KEYS), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_AI_ADD_KEYS), nullptr);
  }
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) + metrics.verticalSpacing;
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);
  if (state == State::Joining) {
    renderer.drawCenteredText(UI_10_FONT_ID, y + lh, tr(STR_AI_CONNECTING));
  } else if (state == State::Failed) {
    renderer.drawCenteredText(UI_10_FONT_ID, y + lh, error.c_str());
  } else {
    const auto hint = renderer.wrappedText(UI_10_FONT_ID, tr(STR_AI_KEY_PAGE_HINT), safe.width - 40, 3);
    for (const auto& line : hint) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
      y += lh;
    }
    y += metrics.verticalSpacing;
    renderer.drawCenteredText(UI_10_FONT_ID, y, url.c_str());
    y += lh;
    char line[64];
    std::snprintf(line, sizeof(line), "%s: %s", tr(STR_AI_PAIRING_CODE), code);
    renderer.drawCenteredText(UI_12_FONT_ID, y, line, true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID) + metrics.verticalSpacing;
    if (saved > 0) {
      std::snprintf(line, sizeof(line), "%s (%d)", tr(STR_AI_KEYS_SAVED), saved);
      renderer.drawCenteredText(UI_10_FONT_ID, y, line, true, EpdFontFamily::BOLD);
      y += lh + metrics.verticalSpacing;
    }
    const int bottom = safe.y + safe.height - metrics.buttonHintsHeight - metrics.verticalSpacing;
    const int side = std::min(safe.width - 40, bottom - y);
    if (side > 60) QrUtils::drawQrCode(renderer, Rect(safe.x + (safe.width - side) / 2, y, side, side), url);
  }
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_AI
