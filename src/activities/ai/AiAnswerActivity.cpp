#include "AiAnswerActivity.h"

#if CROSSINK_AI

#include <I18n.h>

#include <algorithm>

#include "BluetoothInput.h"
#include "ai/ai_config.h"
#include "ai/ai_net.h"
#include "ai/ai_setup.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "CrossPointSettings.h"
#include "fontIds.h"
#include "platform/PlusAudio.h"

namespace {
// While the answer streams the page is redrawn at most this often (an e-ink refresh per token would flicker).
constexpr uint32_t kStreamRedrawMs = 1500;
}  // namespace

AiAnswerActivity::AiAnswerActivity(GfxRenderer& renderer, MappedInputManager& input, std::string title,
                                   std::string question)
    : Activity("AiAnswer", renderer, input), title(std::move(title)), question(std::move(question)) {}

void AiAnswerActivity::onEnter() {
  Activity::onEnter();
  aiPrepare();
  starts.assign(1, 0);
  const AiVendor vendor = AiConfig::Get().TextProvider();
  footer = std::string(tr(STR_AI_ANSWERED_BY)) + " " + AiVendorName(vendor) + " - " + AiConfig::Get().Model(vendor);

  std::string why;
  // Wi-Fi does not start beside the Bluetooth radio on the X4 Pro (ESP_ERR_NO_MEM): paused as Desk does.
  bt::pauseForWifi();
  why = AiWifiBegin(&wifiStarted);
  if (why.empty()) {
    const std::vector<AiMessage> messages = {{true, question}};
    job = AiTextJob::Start(vendor, AiSystemPrompt(), messages, AiConfig::Get().ReadAloud(), &why);
  }
  question.clear();
  question.shrink_to_fit();
  if (!job) {
    doneSeen = true;
    setText(why);
  } else {
    setText(tr(STR_AI_CONNECTING));
  }
  requestUpdate();
}

void AiAnswerActivity::onExit() {
  if (job) job->Cancel();
  job.reset();
  if (wifiStarted) AiWifiDown();
  wifiStarted = false;
  bt::resumeAfterWifi(&AiTextJob::AnyRunning);
  AiConfig::Get().Flush();
  Activity::onExit();
}

void AiAnswerActivity::setText(std::string value) {
  text = std::move(value);
  // Pages already turned past stay where they start; the page shown is laid out again with what came in.
  if (starts.size() > page + 1) starts.resize(page + 1);
  layout();
}

void AiAnswerActivity::layout() {
  auto& theme = UITheme::getInstance();
  const auto& metrics = theme.getMetrics();
  const Rect safe = theme.getScreenSafeArea(renderer, !mappedInput.hasTouch(), false);
  header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const int footerH = renderer.getLineHeight(SMALL_FONT_ID) + metrics.verticalSpacing;
  const int bottom = safe.y + safe.height - metrics.buttonHintsHeight - footerH;
  body = Rect{safe.x + metrics.contentSidePadding, header.y + header.height + metrics.verticalSpacing,
              std::max(1, safe.width - 2 * metrics.contentSidePadding),
              std::max(1, bottom - header.y - header.height - 2 * metrics.verticalSpacing)};
  lineHeight = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  const int count = std::max(1, body.height / lineHeight);
  lines.clear();
  size_t cursor = std::min(starts[page], text.size());
  std::string line;
  line.reserve(256);
  // Word wrap as DetailsActivity does: by UTF-8 character, broken at the last space that fits.
  while (cursor < text.size() && static_cast<int>(lines.size()) < count) {
    const size_t begin = cursor;
    size_t lastSpace = std::string::npos;
    line.clear();
    while (cursor < text.size() && text[cursor] != '\n') {
      size_t end = cursor + 1;
      while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
      line.append(text, cursor, end - cursor);
      if ((line.size() > 256 || renderer.getTextWidth(UI_10_FONT_ID, line.c_str()) > body.width) && cursor > begin) {
        if (lastSpace != std::string::npos) {
          cursor = lastSpace + 1;
          line.assign(text, begin, lastSpace - begin);
        } else {
          line.resize(cursor - begin);
        }
        break;
      }
      if (text[cursor] == ' ') lastSpace = cursor;
      cursor = end;
    }
    if (cursor < text.size() && text[cursor] == '\n') ++cursor;
    lines.push_back(line);
  }
  nextOffset = cursor;
}

void AiAnswerActivity::turn(const int direction) {
  {
    RenderLock lock;
    if (direction < 0) {
      if (page == 0) return;
      --page;
    } else {
      if (nextOffset >= text.size()) return;
      if (starts.size() == page + 1) starts.push_back(nextOffset);
      ++page;
    }
    layout();
  }
  requestUpdate();
}

void AiAnswerActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }

  if (job && !doneSeen) {
    const AiTextJob::Snapshot snap = job->Get();
    const uint32_t now = millis();
    const bool done = snap.phase == AiTextJob::Phase::Done;
    if (snap.version != seenVersion && (done || now - lastDrawMs >= kStreamRedrawMs)) {
      seenVersion = snap.version;
      lastDrawMs = now;
      {
        RenderLock lock;
        if (!snap.text.empty()) {
          std::string shown = snap.text;
          if (!snap.error.empty()) shown += "\n\n" + snap.error;
          setText(std::move(shown));
        } else if (!snap.error.empty()) {
          setText(snap.error);
        } else {
          setText(snap.phase == AiTextJob::Phase::Connecting ? tr(STR_AI_CONNECTING) : tr(STR_AI_WAITING));
        }
      }
      if (done) {
        doneSeen = true;
        // Wi-Fi is not needed any more: off now, so the reader does not keep it up while the answer is read.
        if (wifiStarted) AiWifiDown();
        wifiStarted = false;
      }
      requestUpdate();
    }
  }

  // Reading aloud: the volume keys (Up/Down on the Metalio Plus) change the volume, shown in the footer.
  if (job && plusaudio::available() && job->Get().speaking) {
    int steps = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Up)) steps = 1;
    if (mappedInput.wasPressed(MappedInputManager::Button::Down)) steps = -1;
    if (steps != 0) {
      plusaudio::stepVolume(steps);
      requestUpdate();
      return;
    }
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Left) {
    turn(1);
  } else if (swipe == MappedInputManager::SwipeDir::Down || swipe == MappedInputManager::SwipeDir::Right) {
    turn(-1);
  }
  navigator.onNextRelease([this] { turn(1); });
  navigator.onPreviousRelease([this] { turn(-1); });
}

void AiAnswerActivity::render(RenderLock&&) {
  renderer.clearScreen();
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, title.c_str(), false);
  } else {
    GUI.drawHeader(renderer, header, title.c_str());
  }
  for (size_t i = 0; i < lines.size(); ++i) {
    renderer.drawText(UI_10_FONT_ID, body.x, body.y + static_cast<int>(i) * lineHeight, lines[i].c_str());
  }
  std::string foot = footer;
  if (job && plusaudio::available() && job->Get().speaking) {
    foot += std::string("  ") + tr(STR_VOLUME) + " " + std::to_string(SETTINGS.plusSpeakerVolume) + "%";
  }
  if (page > 0 || nextOffset < text.size()) foot += "  (" + std::to_string(page + 1) + ")";
  renderer.drawText(SMALL_FONT_ID, body.x, body.y + body.height + UITheme::getInstance().getMetrics().verticalSpacing,
                    foot.c_str());
  const auto hints =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", tr(STR_PREV_PAGE), tr(STR_NEXT_PAGE));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_AI
