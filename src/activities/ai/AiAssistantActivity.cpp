#include "AiAssistantActivity.h"

#if CROSSINK_AI_VOICE

#include <I18n.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>

#include "BluetoothInput.h"
#include "ai/ai_config.h"
#include "ai/ai_net.h"
#include "ai/ai_setup.h"
#include "CrossPointSettings.h"
#include "clippings/ClippingsManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "platform/PlusAudio.h"
#include "util/QrUtils.h"

namespace {
constexpr uint32_t kJoinTimeoutMs = 20000;

const char* stateText(const AiVoice::State s) {
  switch (s) {
    case AiVoice::State::kIdle: return AiText("Closed", "Đã đóng");
    case AiVoice::State::kConnecting: return tr(STR_AI_CONNECTING);
    case AiVoice::State::kActivation: return AiText("xiaozhi needs activating", "Cần kích hoạt xiaozhi");
    case AiVoice::State::kReady: return AiText("Hold to talk", "Giữ để nói");
    case AiVoice::State::kListening: return AiText("Listening...", "Đang nghe...");
    case AiVoice::State::kThinking: return AiText("Thinking...", "Đang nghĩ...");
    case AiVoice::State::kSpeaking: return AiText("Speaking...", "Đang nói...");
    case AiVoice::State::kError: return AiText("Error", "Lỗi");
  }
  return "";
}

bool noJobRunning() { return false; }
}  // namespace

AiAssistantActivity::AiAssistantActivity(GfxRenderer& renderer, MappedInputManager& input, AiBookContext book)
    : Activity("AiAssistant", renderer, input), book(std::move(book)) {}

void AiAssistantActivity::onEnter() {
  Activity::onEnter();
  aiPrepare();
  vendor = AiConfig::Get().Provider();
  enteredMs = millis();
  bt::pauseForWifi();
  startError = AiWifiBegin(&wifiStarted);
  requestUpdate();
}

void AiAssistantActivity::onExit() {
  if (voice) voice->Stop();
  voice.reset();
  if (wifiStarted) AiWifiDown();
  wifiStarted = false;
  bt::resumeAfterWifi(&noJobRunning);
  AiConfig::Get().Flush();
  Activity::onExit();
}

void AiAssistantActivity::stepVolume(const int steps) {
  plusaudio::stepVolume(steps);
  requestUpdate();
}

void AiAssistantActivity::setTalk(const bool down) {
  if (talking == down) return;
  talking = down;
  if (voice) voice->Talk(down);
  requestUpdate();
}

// The device tools (AiDeviceTools in lib/AiCore). Those this reader cannot do yet say so, and the assistant tells the
// owner.
std::string AiAssistantActivity::runTool(const AiVoice::ToolCall& call, bool* error) {
  *error = false;
  const std::string name = call.tool ? call.tool->name : "";
  if (name == "get_current_page") {
    if (book.title.empty()) {
      *error = true;
      return "No book is open: the assistant was opened from the Apps tab.";
    }
    char head[160];
    std::snprintf(head, sizeof(head), "Book: %s. Chapter: %s. Page %d of the chapter.\n\n", book.title.c_str(),
                  book.chapter.c_str(), book.page);
    return head + book.pageText;
  }
  if (name == "get_selection") {
    if (book.selection.empty()) {
      *error = true;
      return "Nothing is selected.";
    }
    return book.selection;
  }
  if (name == "add_note") {
    const auto it = call.args.find("text");
    if (book.title.empty() || it == call.args.end() || it->second.empty()) {
      *error = true;
      return "No book is open, or the note is empty.";
    }
    // Saved with the book's clippings (My Clippings), the selection first when there is one.
    const std::string text = book.selection.empty() ? it->second : book.selection + "\n\nNote: " + it->second;
    if (!ClippingsManager::saveClipping(book.title, book.author, book.chapter, book.page, text)) {
      *error = true;
      return "The note could not be saved.";
    }
    return "Saved with the book's clippings.";
  }
  *error = true;
  return "This tool is not available on this reader yet.";
}

void AiAssistantActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }

  // Wi-Fi first, then the session.
  if (!voice && startError.empty()) {
    if (WiFi.status() == WL_CONNECTED) {
      voice = std::make_unique<AiVoice>();
      std::string why;
      if (!voice->Start(vendor, &why)) {
        voice.reset();
        startError = why;
      }
      sessionStarted = true;
      requestUpdate();
    } else if (millis() - enteredMs > kJoinTimeoutMs) {
      startError = AiText("Wi-Fi did not connect", "Không kết nối được Wi-Fi");
      requestUpdate();
    }
  }

  if (voice) {
    const AiVoice::View v = voice->Get();
    if (v.version != view.version) {
      view = v;
      requestUpdate();
    }
    AiVoice::ToolCall call;
    while (voice->PopTool(&call)) {
      bool error = false;
      const std::string result = runTool(call, &error);
      voice->ToolDone(call, result, error);
    }
  }

  // Volume: the reader's volume keys (Up/Down) or the - / + of the volume row.
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) stepVolume(1);
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) stepVolume(-1);
  {
    int tx = 0, ty = 0;
    if (mappedInput.wasScreenTapped(tx, ty)) {
      const auto inside = [tx, ty](const Rect& r) {
        return tx >= r.x && tx < r.x + r.width && ty >= r.y && ty < r.y + r.height;
      };
      if (inside(volumeDown)) stepVolume(-1);
      if (inside(volumeUp)) stepVolume(1);
    }
  }

  // Push to talk: the on-screen button (touch) or Confirm held.
  const bool live = voice && view.state != AiVoice::State::kConnecting && view.state != AiVoice::State::kActivation &&
                    view.state != AiVoice::State::kError && view.state != AiVoice::State::kIdle;
  if (!live) {
    if (talking) setTalk(false);
    return;
  }
  int x = 0, y = 0;
  if (mappedInput.isScreenTouchHeld(x, y)) {
    if (!touchTalk && x >= talkButton.x && x < talkButton.x + talkButton.width && y >= talkButton.y &&
        y < talkButton.y + talkButton.height) {
      touchTalk = true;
      setTalk(true);
    }
  } else if (touchTalk) {
    touchTalk = false;
    setTalk(false);
  }
  if (!touchTalk) {
    const bool held = mappedInput.isPressed(MappedInputManager::Button::Confirm);
    if (held != talking) setTalk(held);
  }
}

void AiAssistantActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, !mappedInput.hasTouch(), false);
  header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  std::string title = std::string(AiText("Assistant", "Trợ lý")) + " - " + AiVendorName(vendor);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, title.c_str(), false);
  } else {
    GUI.drawHeader(renderer, header, title.c_str());
  }
  const int side = metrics.contentSidePadding;
  const int width = safe.width - 2 * side;
  int y = header.y + header.height + metrics.verticalSpacing;
  const int lh = renderer.getLineHeight(UI_10_FONT_ID);

  // The state line (or why it could not start).
  std::string status = !startError.empty() ? startError
                       : !voice           ? std::string(tr(STR_AI_CONNECTING))
                       : view.state == AiVoice::State::kError ? view.error
                                                             : std::string(stateText(view.state));
  for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, status.c_str(), width, 3)) {
    renderer.drawText(UI_10_FONT_ID, safe.x + side, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += lh;
  }
  y += metrics.verticalSpacing;

  const int buttonH = std::max(lh * 3, 90);
  talkButton = Rect{safe.x + side, safe.y + safe.height - metrics.buttonHintsHeight - buttonH - metrics.verticalSpacing,
                    width, buttonH};
  // The volume row: "-   Volume 70%   +", above the talk button.
  const int volH = std::max(lh * 2, 60);
  const int volY = talkButton.y - metrics.verticalSpacing - volH;
  volumeDown = Rect{safe.x + side, volY, volH * 2, volH};
  volumeUp = Rect{safe.x + side + width - volH * 2, volY, volH * 2, volH};
  renderer.drawRect(volumeDown.x, volumeDown.y, volumeDown.width, volumeDown.height, true);
  renderer.drawRect(volumeUp.x, volumeUp.y, volumeUp.width, volumeUp.height, true);
  const int midY = volY + (volH - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  renderer.drawText(UI_12_FONT_ID, volumeDown.x + (volumeDown.width - renderer.getTextWidth(UI_12_FONT_ID, "-")) / 2,
                    midY, "-", true, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, volumeUp.x + (volumeUp.width - renderer.getTextWidth(UI_12_FONT_ID, "+")) / 2, midY,
                    "+", true, EpdFontFamily::BOLD);
  char volumeText[40];
  std::snprintf(volumeText, sizeof(volumeText), "%s %d%%", tr(STR_VOLUME), static_cast<int>(SETTINGS.plusSpeakerVolume));
  renderer.drawCenteredText(UI_10_FONT_ID, volY + (volH - lh) / 2, volumeText);
  const int bottom = volY - metrics.verticalSpacing;

  if (voice && view.state == AiVoice::State::kActivation) {
    // The code, large, and where to type it; a QR code to the site.
    renderer.drawCenteredText(UI_12_FONT_ID, y + lh, view.code.c_str(), true, EpdFontFamily::BOLD);
    y += 2 * lh + metrics.verticalSpacing;
    const std::string note = view.code_note.empty()
                                 ? std::string(AiText("Enter this code at xiaozhi.me to link the reader.",
                                                      "Nhập mã này ở xiaozhi.me để liên kết máy."))
                                 : view.code_note;
    for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, note.c_str(), width, 3)) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
      y += lh;
    }
    const int qr = std::min(width, bottom - y - metrics.verticalSpacing);
    if (qr > 60) QrUtils::drawQrCode(renderer, Rect(safe.x + (safe.width - qr) / 2, y + metrics.verticalSpacing, qr, qr),
                                     "https://xiaozhi.me");
  } else {
    // The conversation, latest at the bottom: as many lines as fit, counted from the end.
    std::vector<std::pair<bool, std::string>> shown;  // (bold = the owner's words, text)
    const int maxLines = std::max(1, (bottom - y) / lh);
    for (auto it = view.lines.rbegin(); it != view.lines.rend() && static_cast<int>(shown.size()) < maxLines; ++it) {
      const std::string prefix = it->user ? "> " : "";
      auto wrapped = renderer.wrappedText(UI_10_FONT_ID, (prefix + it->text).c_str(), width, 40);
      for (auto w = wrapped.rbegin(); w != wrapped.rend() && static_cast<int>(shown.size()) < maxLines; ++w) {
        shown.emplace_back(it->user, *w);
      }
      if (static_cast<int>(shown.size()) < maxLines) shown.emplace_back(false, "");
    }
    for (auto it = shown.rbegin(); it != shown.rend(); ++it) {
      renderer.drawText(UI_10_FONT_ID, safe.x + side, y, it->second.c_str(), true,
                        it->first ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
      y += lh;
    }
  }

  // The push-to-talk button: filled while talking.
  if (talking) {
    renderer.fillRect(talkButton.x, talkButton.y, talkButton.width, talkButton.height, true);
  } else {
    renderer.drawRect(talkButton.x, talkButton.y, talkButton.width, talkButton.height, true);
  }
  const char* label = talking ? AiText("Listening - let go to send", "Đang nghe - thả ra để gửi")
                              : AiText("Hold to talk", "Giữ để nói");
  renderer.drawCenteredText(UI_12_FONT_ID, talkButton.y + (talkButton.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2,
                            label, !talking, EpdFontFamily::BOLD);

  const auto hints = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), AiText("Hold: talk", "Giữ: nói"),
                                           tr(STR_VOLUME), tr(STR_VOLUME));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_AI_VOICE
