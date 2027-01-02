#include "AiAnswerActivity.h"

#if CROSSINK_AI && CROSSINK_ASK_AI  // Ask AI in the reader (CROSSINK_ASK_AI, built on no reader since 2026-12-16)

#include <I18n.h>
#include <ai_reader.h>

#include <algorithm>
#include <cstdio>

#include "AiSettingsActivity.h"
#include "BluetoothInput.h"
#include "ai/ai_answer_cache.h"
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

// A held Confirm runs the action ("Ask again", "Ask Claude") or else changes who answers (a short press saves the
// answer to the notes).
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

bool inRect(const Rect& r, const int x, const int y, const int slop) {
  return r.width > 0 && x >= r.x - slop && x < r.x + r.width + slop && y >= r.y - slop && y < r.y + r.height + slop;
}
}  // namespace

AiAnswerActivity::AiAnswerActivity(GfxRenderer& renderer, MappedInputManager& input, std::string title,
                                   std::string question, AiAnswerNote note, AiTaskContext context)
    : Activity("AiAnswer", renderer, input),
      title(std::move(title)),
      question(std::move(question)),
      note(std::move(note)),
      context(std::move(context)) {}

void AiAnswerActivity::onEnter() {
  Activity::onEnter();
  aiPrepare();
  // Wi-Fi does not start beside the Bluetooth radio on the X4 Pro (ESP_ERR_NO_MEM): paused as Desk does.
  bt::pauseForWifi();
  startJob();
}

bool AiAnswerActivity::preventAutoSleep() {
  // A paused voice leaves the job unfinished for as long as its sound does not fit in the queue.
  if (voicePaused() && (!job || job->Get().textDone)) return false;
  return (job && !doneSeen) || speakingNow();
}

bool AiAnswerActivity::speakingNow() const {
#if CROSSINK_TTS
  if (localVoice.speaking()) return true;
#endif
  return job && job->Get().speaking;
}

bool AiAnswerActivity::voicePaused() const {
#if CROSSINK_TTS
  if (localVoice.paused()) return true;
#endif
  return job && job->Get().voicePaused;
}

// The voice paused because the sound output was changed or lost: a button goes on, in the place of the action.
void AiAnswerActivity::offerResume() {
  const bool paused = voicePaused();
  if (paused == (action == Action::ResumeVoice)) return;
  if (paused) {
    actionBefore = action;
    labelBefore = actionLabel;
    action = Action::ResumeVoice;
    actionLabel = tr(STR_AI_RESUME_VOICE);
  } else {
    action = actionBefore;
    actionLabel = labelBefore;
  }
  requestUpdate();
}

void AiAnswerActivity::stopSpeaking() {
#if CROSSINK_TTS
  localVoice.stop();
  localVoice = AiLocalVoice();
#endif
}

// Who reads the answer aloud (PLAN 106a): the reader's own voices (no API call) or the AI service's text to speech,
// by Settings > System > AI > Answer voice; the reader's when its voices are on the card and the choice is Automatic.
void AiAnswerActivity::chooseSpeak(const AiVendor vendor) {
  speak = Speak::None;
  voiceNote.clear();
  if (!AiConfig::Get().ReadAloud() || !AiCanSpeak()) return;
  const bool service = AiSpeakerFor(vendor) != AiVendor::kCount;
#if CROSSINK_TTS
  const AiConfig::AnswerVoice pref = AiConfig::Get().GetAnswerVoice();
  if (pref != AiConfig::AnswerVoice::kService) {
    if (AiLocalVoice::voicesPresent()) {
      speak = Speak::Reader;
    } else if (pref == AiConfig::AnswerVoice::kReader) {
      voiceNote = AiLocalVoice::missingText();
      if (service) voiceNote += std::string(" ") + AiText("The AI service's voice reads it instead.",
                                                          "Giọng của dịch vụ AI đọc thay.");
    }
  }
  if (speak == Speak::None && service) speak = Speak::Service;
  // A spoken answer takes the speaker: the book's read aloud ends first (they never play together).
  if (speak != Speak::None) READ_ALOUD.stop();
#else
  if (service) speak = Speak::Service;
#endif
}

// The answer kept on the card for this question and AI, shown without a network call (PLAN 106c).
bool AiAnswerActivity::showCached() {
  AiCachedAnswer cached;
  if (cacheKey.empty() || !aicache::load(cacheKey, &cached)) return false;
  fromCache = true;
  doneSeen = true;
  answer = cached.text;
  footer = std::string(tr(STR_AI_SAVED_ANSWER)) + " \xC2\xB7 " + cached.vendor +
           (cached.model.empty() ? std::string() : " \xC2\xB7 " + cached.model);
  action = Action::AskAgain;
  actionLabel = tr(STR_AI_ASK_AGAIN);
  chooseSpeak(askedVendor);
#if CROSSINK_TTS
  if (speak == Speak::Reader) localVoice.feed(answer, true);
#endif
  // The service's voice would cost a request per sentence: a kept answer is read only by the reader's voices.
  if (speak == Speak::Service) speak = Speak::None;
  {
    RenderLock lock;
    setText(voiceNote.empty() ? answer : answer + "\n\n" + voiceNote);
  }
  requestUpdate();
  return true;
}

// Asks the question (again, after "Change AI" or an action) with the AI chosen now, or `vendorOverride` for this
// answer only ("Ask Claude" after Gemini's quota ran out). The question is kept for that.
void AiAnswerActivity::startJob(const bool bypassCache, const AiVendor vendorOverride) {
  if (job) job->Cancel();
  job.reset();
  stopSpeaking();
  doneSeen = false;
  answer.clear();
  saved = false;
  seenVersion = -1;
  shownTextLen = 0;
  shownComplete = false;
  page = 0;
  starts.assign(1, 0);
  action = Action::None;
  actionLabel.clear();
  fromCache = false;
  AiConfig& cfg = AiConfig::Get();
  const AiVendor vendor = vendorOverride != AiVendor::kCount ? vendorOverride : cfg.TextProvider();
  askedVendor = vendor;
  askedModel = vendor == AiVendor::kXiaozhi ? std::string() : cfg.Model(vendor);
  picked = aiPickSummary(false);
  footer = std::string(tr(STR_AI_ANSWERED_BY)) + " " +
           (vendorOverride != AiVendor::kCount
                ? std::string(AiVendorName(vendor)) + (askedModel.empty() ? "" : " \xC2\xB7 " + askedModel)
                : picked);
  cacheKey = AiCacheKey(vendor, askedModel, AiSystemPrompt(), question);
  if (!bypassCache && showCached()) return;

  chooseSpeak(vendor);
  std::string why = AiWifiBegin(&wifiStarted);
  if (why.empty()) {
    const std::vector<AiMessage> messages = {{true, question}};
    job = AiTextJob::Start(vendor, AiSystemPrompt(), messages, speak == Speak::Service, &why,
                           context.task >= 0 ? &context : nullptr);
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

// After a used-up quota, a rate limit or an overload: the next AI that can answer, offered as "Ask <it>" (PLAN 106b).
void AiAnswerActivity::offerOtherVendor(const AiVendor failed) {
  static constexpr AiVendor kOrder[] = {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude, AiVendor::kCustom,
                                        AiVendor::kXiaozhi};
  for (const AiVendor v : kOrder) {
    if (v == failed) continue;
    if (v == AiVendor::kXiaozhi && (context.task < 0 || !AiXiaozhiTaskSupported(context.task))) continue;
    if (!AiCanAnswerText(v)) continue;
    otherVendor = v;
    action = Action::AskOther;
    char label[64];
    std::snprintf(label, sizeof(label), tr(STR_AI_ASK_OTHER), AiVendorName(v));
    actionLabel = label;
    return;
  }
}

void AiAnswerActivity::runAction() {
  switch (action) {
    case Action::AskAgain:
      startJob(true);
      break;
    case Action::AskOther:
      startJob(false, otherVendor);
      break;
    case Action::ResumeVoice:
#if CROSSINK_TTS
      if (localVoice.paused()) localVoice.resume();
#endif
#if CROSSINK_AI_SPEAK
      if (job) job->ResumeVoice();
#endif
      break;
    case Action::None:
      break;
  }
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
  stopSpeaking();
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
  const int footerH = renderer.getLineHeight(SMALL_FONT_ID) + metrics.verticalSpacing + 2 * kSavePadY;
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
#if CROSSINK_TTS
  localVoice.tick();
#endif
  offerResume();
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }
  // A held Confirm: the action ("Ask again", "Ask Claude") when there is one, else change who answers. Confirm or
  // "Save" (a tap): the answer into the book's notes; without a book Confirm runs the action or changes the AI.
  // "Answered by Gemini · ... ›" (a tap): change who answers, then ask again.
  const bool canSave = !note.title.empty();
  if (mappedInput.isPressed(MappedInputManager::Button::Confirm) && mappedInput.getHeldTime() >= kChangeAiHoldMs &&
      !confirmHoldHandled) {
    confirmHoldHandled = true;
    if (action != Action::None) {
      runAction();
    } else {
      openPicker();
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (confirmHoldHandled) {
      confirmHoldHandled = false;
    } else if (canSave) {
      saveNote();
      return;
    } else if (action != Action::None) {
      runAction();
      return;
    } else {
      openPicker();
      return;
    }
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    if (canSave && inRect(saveRect, tx, ty, 8)) {
      saveNote();
      return;
    }
    if (action != Action::None && inRect(actionRect, tx, ty, 8)) {
      runAction();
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
#if CROSSINK_TTS
    // The reader's voice gets each finished sentence at once (it keeps its own queue).
    if (speak == Speak::Reader) localVoice.feed(snap.text, complete && snap.error.empty());
    const bool localSpeaking = localVoice.speaking();
#else
    const bool localSpeaking = false;
#endif
    // While it streams, only whole sentences: redraw when another one is finished.
    const size_t shownLen = complete ? snap.text.size() : lastSentenceEnd(snap.text);
    const bool grew = shownLen != shownTextLen || complete != shownComplete || !snap.error.empty();
    // While the answer is read aloud: a panel refresh runs its feeders at the top priority on both cores, the audio
    // and network tasks stall (~0.7 s on the Plus) and the voice breaks. So then redraw at most every 3 s, and only
    // with at least 1 s queued for the speaker (as the voice assistant does); the final page waits for that too,
    // up to 8 s.
    const bool speaking = snap.speaking || localSpeaking;
#if CROSSINK_TTS
    const bool speakerAhead =
        !speaking || (localSpeaking ? !localVoice.bufferBelow(1000) : plusaudio::playPending() >= 16000);
#else
    const bool speakerAhead = !speaking || plusaudio::playPending() >= 16000;
#endif
    const uint32_t everyMs = speaking ? 3000 : kStreamRedrawMs;
    const bool drawNow = speaking ? (now - lastDrawMs >= everyMs && (speakerAhead || now - lastDrawMs >= 8000))
                                  : (done || now - lastDrawMs >= everyMs);
    if (snap.version != seenVersion && grew && drawNow) {
      seenVersion = snap.version;
      shownTextLen = shownLen;
      shownComplete = complete;
      lastDrawMs = now;
      if (done) {
        doneSeen = true;
        if (snap.error.empty()) {
          answer = snap.text;
          // Kept on the card: the same question of the same AI is answered from there next time (PLAN 106c).
          if (!answer.empty()) aicache::save(cacheKey, AiCachedAnswer{AiVendorName(askedVendor), askedModel, answer});
        } else if (AiErrorSwitchable(snap.errorKind)) {
          offerOtherVendor(askedVendor);
        }
      }
      {
        RenderLock lock;
        std::string shown;
        if (shownLen > 0) {
          shown = snap.text.substr(0, shownLen);
          if (!snap.error.empty()) shown += "\n\n" + snap.error;
        } else if (!snap.error.empty()) {
          shown = snap.error;
        } else {
          shown = snap.phase == AiTextJob::Phase::Connecting ? tr(STR_AI_CONNECTING) : tr(STR_AI_WAITING);
        }
        if (complete) {
          if (!voiceNote.empty()) shown += "\n\n" + voiceNote;
#if CROSSINK_TTS
          if (!localVoice.error().empty()) shown += "\n\n" + localVoice.error();
#endif
        }
        setText(std::move(shown));
      }
      if (done) {
        // Wi-Fi is not needed any more: off now, so the reader does not keep it up while the answer is read.
        if (wifiStarted) AiWifiDown();
        wifiStarted = false;
      }
      requestUpdate();
    }
  }

  // Reading aloud: the volume keys (Up/Down on the Metalio Plus) change the volume, shown in the footer.
  if (plusaudio::available() && speakingNow()) {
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
  if (plusaudio::available() && speakingNow()) {
    foot += std::string(tr(STR_VOLUME)) + " " + std::to_string(SETTINGS.plusSpeakerVolume) + "%  ";
  }
  foot += footer;
  const bool canSave = !note.title.empty();
  const int smallH = renderer.getLineHeight(SMALL_FONT_ID);
  const int footY = body.y + body.height + UITheme::getInstance().getMetrics().verticalSpacing + kSavePadY;
  // Buttons at the right end of the row: "Save" (inverted once saved), then the action before it; "Answered by ... ›"
  // in what is left.
  int footW = body.width;
  int right = body.x + body.width;
  saveRect = Rect{};
  actionRect = Rect{};
  const char* saveLabel = saved ? tr(STR_AI_SAVED) : tr(STR_AI_SAVE_NOTE);
  const auto button = [&](const char* label, const bool inverted) {
    const int labelW = renderer.getTextWidth(SMALL_FONT_ID, label);
    const Rect r{right - labelW - 2 * kSavePadX, footY - kSavePadY, labelW + 2 * kSavePadX, smallH + 2 * kSavePadY};
    if (inverted) {
      renderer.fillRect(r.x, r.y, r.width, r.height, true);
    } else {
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 2, 6, true);
    }
    renderer.drawText(SMALL_FONT_ID, r.x + kSavePadX, footY, label, !inverted);
    right = r.x - 12;
    footW -= r.width + 12;
    return r;
  };
  if (canSave) saveRect = button(saveLabel, saved);
  if (action != Action::None && !actionLabel.empty()) actionRect = button(actionLabel.c_str(), false);
  if (canSave || action != Action::None) footW -= 4;
  const char* arrow = "\xE2\x80\xBA";
  const int arrowW = renderer.getTextWidth(SMALL_FONT_ID, arrow);
  renderer.drawText(SMALL_FONT_ID, body.x, footY,
                    renderer.truncatedText(SMALL_FONT_ID, foot.c_str(), footW - arrowW - 12).c_str());
  renderer.drawText(SMALL_FONT_ID, body.x + footW - arrowW, footY, arrow);
  footerRect = Rect{body.x, footY, footW, smallH};
  const char* confirmLabel = canSave ? saveLabel : action != Action::None ? actionLabel.c_str() : tr(STR_AI_CHANGE);
  const auto hints = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), confirmLabel, tr(STR_PREV_PAGE),
                                           tr(STR_NEXT_PAGE));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_AI && CROSSINK_ASK_AI
