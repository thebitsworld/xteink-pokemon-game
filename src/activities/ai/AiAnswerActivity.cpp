#include "AiAnswerActivity.h"

#if CROSSINK_AI

#include <I18n.h>

#include <algorithm>

#include "AiSettingsActivity.h"
#include "BluetoothInput.h"
#include "ai/ai_config.h"
#include "ai/ai_net.h"
#include "ai/ai_setup.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "CrossPointSettings.h"
#include "activities/home/BookActions.h"  // drawToast
#include "clippings/ClippingsManager.h"
#include "fontIds.h"
#include "platform/PlusAudio.h"
#if CROSSINK_TTS
#include "audio/ReadAloudService.h"
#endif

namespace {
// While the answer streams the page is redrawn at most this often (an e-ink refresh per token would flicker).
constexpr uint32_t kStreamRedrawMs = 1000;

// A held Confirm changes who answers (a short press saves the answer to the notes).
constexpr unsigned long kChangeAiHoldMs = 700;
// A saved answer may be long (a recap): more than a highlight's 2000 bytes.
constexpr size_t kNoteMaxBytes = 8000;
// The "Save" button's padding around its label and the room it adds to the footer row.
constexpr int kSavePadX = 12;
constexpr int kSavePadY = 4;

// The answer so far up to its last finished sentence (an end mark followed by a space, or a line break), so the
// page grows by sentences rather than by a few words at a time. Empty when no sentence is finished yet.
size_t lastSentenceEnd(const std::string& text) {
  for (size_t i = text.size(); i-- > 0;) {
    const char c = text[i];
    if (c == '\n') return i + 1;
    if ((c == '.' || c == '!' || c == '?' || c == ':' || c == ';') && i + 1 < text.size() &&
        (text[i + 1] == ' ' || text[i + 1] == '\n')) {
      return i + 1;
    }
  }
  return 0;
}
}  // namespace

AiAnswerActivity::AiAnswerActivity(GfxRenderer& renderer, MappedInputManager& input, std::string title,
                                   std::string question, AiAnswerNote note)
    : Activity("AiAnswer", renderer, input),
      title(std::move(title)),
      question(std::move(question)),
      note(std::move(note)) {}

void AiAnswerActivity::onEnter() {
  Activity::onEnter();
  aiPrepare();
  // Wi-Fi does not start beside the Bluetooth radio on the X4 Pro (ESP_ERR_NO_MEM): paused as Desk does.
  bt::pauseForWifi();
  startJob();
}

// Asks the question (again, after "Change AI") with the AI chosen now. The question is kept for that.
void AiAnswerActivity::startJob() {
  if (job) job->Cancel();
  job.reset();
#if CROSSINK_TTS
  // A spoken answer takes the speaker: the book's read aloud ends first (they never play together).
  if (AiConfig::Get().ReadAloud()) READ_ALOUD.stop();
#endif
  doneSeen = false;
  answer.clear();
  saved = false;
  seenVersion = -1;
  shownTextLen = 0;
  shownComplete = false;
  page = 0;
  starts.assign(1, 0);
  const AiVendor vendor = AiConfig::Get().TextProvider();
  picked = aiPickSummary(false);
  footer = std::string(tr(STR_AI_ANSWERED_BY)) + " " + picked;

  std::string why = AiWifiBegin(&wifiStarted);
  if (why.empty()) {
    const std::vector<AiMessage> messages = {{true, question}};
    job = AiTextJob::Start(vendor, AiSystemPrompt(), messages, AiConfig::Get().ReadAloud(), &why);
  }
  {
    RenderLock lock;
    if (!job) {
      doneSeen = true;
      setText(why);
    } else {
      setText(tr(STR_AI_CONNECTING));
    }
  }
  requestUpdate();
}

void AiAnswerActivity::openPicker() {
  startActivityForResult(
      std::make_unique<AiSettingsActivity>(renderer, mappedInput, AiSettingsActivity::Mode::PickText),
      [this](const ActivityResult&) {
        confirmHoldHandled = false;
        if (aiPickSummary(false) != picked) {
          startJob();
        } else {
          requestUpdate();
        }
      });
}

// The answer, headed by what was asked, into the book's clippings; a toast says how it went.
void AiAnswerActivity::saveNote() {
  const char* message = nullptr;
  if (saved) {
    message = tr(STR_AI_NOTE_SAVED);
  } else if (answer.empty()) {
    message = tr(STR_AI_NOTHING_TO_SAVE);
  } else {
    // "what was asked\n\nNote: the answer": the Markdown in /notes shows the answer as the note.
    std::string body = note.heading.empty() ? "Note: " + answer : note.heading + "\n\nNote: " + answer;
    saved = ClippingsManager::saveNote(note.path, note.title, note.author, note.chapter, note.spine, note.page,
                                       note.pageCount, body, kNoteMaxBytes);
    message = saved ? tr(STR_AI_NOTE_SAVED) : tr(STR_AI_NOTE_FAILED);
  }
  {
    RenderLock lock;
    BookActions::drawToast(renderer, message);
  }
  delay(1000);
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
  const int footerH = renderer.getLineHeight(SMALL_FONT_ID) + metrics.verticalSpacing +
                      (note.title.empty() ? 0 : 2 * kSavePadY);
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
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }
  // "Answered by Gemini · ... ›" (a tap) or a held Confirm: change who answers, then ask again. "Save" (a tap) or
  // Confirm: the answer into the book's notes. Without a book (no note) Confirm changes the AI, as before.
  const bool canSave = !note.title.empty();
  if (canSave && mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= kChangeAiHoldMs && !confirmHoldHandled) {
    confirmHoldHandled = true;
    openPicker();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (confirmHoldHandled) {
      confirmHoldHandled = false;
    } else if (canSave) {
      saveNote();
      return;
    } else {
      openPicker();
      return;
    }
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    if (canSave && ty >= saveRect.y - 8 && ty < saveRect.y + saveRect.height + 8 && tx >= saveRect.x - 8 &&
        tx < saveRect.x + saveRect.width + 8) {
      saveNote();
      return;
    }
    if (ty >= footerRect.y - 8 && ty < footerRect.y + footerRect.height + 8 && tx >= footerRect.x &&
        tx < footerRect.x + footerRect.width) {
      openPicker();
      return;
    }
  }

  if (job && !doneSeen) {
    const AiTextJob::Snapshot snap = job->Get();
    const uint32_t now = millis();
    const bool done = snap.phase == AiTextJob::Phase::Done;
    const bool complete = done || snap.textDone;
    // While it streams, only whole sentences: redraw when another one is finished.
    const size_t shownLen = complete ? snap.text.size() : lastSentenceEnd(snap.text);
    const bool grew = shownLen != shownTextLen || complete != shownComplete || !snap.error.empty();
    // While the answer is read aloud: a panel refresh runs its feeders at the top priority on both cores, the audio
    // and network tasks stall (~0.7 s on the Plus) and the voice breaks. So then redraw at most every 3 s, and only
    // with at least 1 s queued for the speaker (as the voice assistant does); the final page waits for that too,
    // up to 8 s.
    const bool speaking = snap.speaking;
    const bool speakerAhead = !speaking || plusaudio::playPending() >= 16000;
    const uint32_t everyMs = speaking ? 3000 : kStreamRedrawMs;
    const bool drawNow = speaking ? (now - lastDrawMs >= everyMs && (speakerAhead || now - lastDrawMs >= 8000))
                                  : (done || now - lastDrawMs >= everyMs);
    if (snap.version != seenVersion && grew && drawNow) {
      seenVersion = snap.version;
      shownTextLen = shownLen;
      shownComplete = complete;
      lastDrawMs = now;
      {
        RenderLock lock;
        if (shownLen > 0) {
          std::string shown = snap.text.substr(0, shownLen);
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
        if (snap.error.empty()) answer = snap.text;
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
  // The page and the volume first, then who answered (cut to fit) and "›": a tap changes the AI.
  std::string foot;
  if (page > 0 || nextOffset < text.size()) foot += "(" + std::to_string(page + 1) + ")  ";
  if (job && plusaudio::available() && job->Get().speaking) {
    foot += std::string(tr(STR_VOLUME)) + " " + std::to_string(SETTINGS.plusSpeakerVolume) + "%  ";
  }
  foot += footer;
  const bool canSave = !note.title.empty();
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int footY =
      body.y + body.height + UITheme::getInstance().getMetrics().verticalSpacing + (canSave ? kSavePadY : 0);
  // "Save" at the right end of the row (inverted once saved), "Answered by ... ›" in what is left.
  int footW = body.width;
  saveRect = Rect{};
  const char* saveLabel = saved ? tr(STR_AI_SAVED) : tr(STR_AI_SAVE_NOTE);
  if (canSave) {
    const int labelW = renderer.getTextWidth(SMALL_FONT_ID, saveLabel);
    saveRect = Rect{body.x + body.width - labelW - 2 * kSavePadX, footY - kSavePadY, labelW + 2 * kSavePadX,
                    smallH + 2 * kSavePadY};
    if (saved) {
      renderer.fillRect(saveRect.x, saveRect.y, saveRect.width, saveRect.height, true);
    } else {
      renderer.drawRoundedRect(saveRect.x, saveRect.y, saveRect.width, saveRect.height, 2, 6, true);
    }
    renderer.drawText(SMALL_FONT_ID, saveRect.x + kSavePadX, footY, saveLabel, !saved);
    footW -= saveRect.width + 16;
  }
  const char* arrow = "\xE2\x80\xBA";
  const int arrowW = renderer.getTextWidth(SMALL_FONT_ID, arrow);
  renderer.drawText(SMALL_FONT_ID, body.x, footY,
                    renderer.truncatedText(SMALL_FONT_ID, foot.c_str(), footW - arrowW - 12).c_str());
  renderer.drawText(SMALL_FONT_ID, body.x + footW - arrowW, footY, arrow);
  footerRect = Rect{body.x, footY, footW, smallH};
  const auto hints = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)),
                                           canSave ? saveLabel : tr(STR_AI_CHANGE), tr(STR_PREV_PAGE),
                                           tr(STR_NEXT_PAGE));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_AI
