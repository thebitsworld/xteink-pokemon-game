#include "AiAssistantActivity.h"

#if CROSSINK_AI_VOICE

#include <I18n.h>
#include <WiFi.h>
#include <esp_rom_sys.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "AiAssistantTools.h"
#include "AiSettingsActivity.h"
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
#if CROSSINK_TTS
#include "audio/ReadAloudService.h"
#endif
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookPower.h"
#endif
#if CROSSINK_VOICE_RECORDER
#include "activities/recorder/RecorderPower.h"
#endif
#include "util/QrUtils.h"
#if CROSSINK_REMINDERS
#include "activities/desk/ReminderService.h"
#endif

namespace {
constexpr uint32_t kJoinTimeoutMs = 20000;

const char* stateText(const AiVoice::State s) {
  switch (s) {
    case AiVoice::State::kIdle:
      return AiText("Closed after a quiet while - tap the button below to talk again",
                    "Đã đóng vì lâu không nói - chạm nút bên dưới để nói tiếp");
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
#if CROSSINK_TTS
  // The assistant takes the speaker and the microphone: the book's read aloud ends first.
  READ_ALOUD.stop();
#endif
#if CROSSINK_AUDIOBOOK
  audiobook::releaseSpeaker();  // an audiobook playing in the background pauses (its place saved)
#endif
#if CROSSINK_VOICE_RECORDER
  voicerec::releaseSpeaker();  // the AI key also works over a recording being played
#endif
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

void AiAssistantActivity::restartSession() {
  if (voice) voice->Stop();
  voice.reset();
  startError.clear();
  view = AiVoice::View{};
  enteredMs = millis();
  requestUpdate();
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

// The device tools (AiDeviceTools in lib/AiCore), on the app's task (loop() pops the calls the session's task
// queued), so they may read the SD card and queue a book to open. A tool this build lacks says so.
std::string AiAssistantActivity::runTool(const AiVoice::ToolCall& call, bool* error) {
  *error = false;
  const std::string name = call.tool ? call.tool->name : "";
  if (name == "get_current_page") {
    const auto part = call.args.find("part");
    const bool next = part != call.args.end() && part->second == "next";
    bool fresh = false;
    if (book.title.empty() && !lastBookTried) {  // opened from Apps: the last book read
      lastBookTried = true;
      std::string why;
      if (!aitools::loadLastBook(&book, &why)) {
        *error = true;
        return why;
      }
      fresh = true;
    }
    if (book.title.empty()) {
      *error = true;
      return "No book has been read yet.";
    }
    // The same reminder with every part, for every vendor: xiaozhi takes no system prompt from the device, so tool
    // descriptions and results are the only place it reads how to read aloud.
    static const char* const kReadRule =
        "(If the user asked you to read aloud: read this text word for word and in full, in its own language, "
        "without summarising or commenting, then call get_current_page with part \"next\" and keep reading.)\n\n";
    if (book.fromLastBook) {
      if (next && !fresh && !aitools::nextPart(&book)) return "That was the end of the book.";
      return std::string(kReadRule) + "Last book read (not open now): " + book.title +
             (book.author.empty() ? "" : " by " + book.author) + ". Chapter: " + book.chapter +
             (next ? ". The text that follows:\n\n" : ". Text from where the reader stopped:\n\n") + book.pageText;
    }
    // The book open on the reader: the page, then with "next" the EPUB's own text from right after the page's last
    // words (readOn, loaded once; `book` keeps the page, selection and notes' place). Only the page on the first
    // call: on the Plus xiaozhi read the page, skipped the text given with it and asked "next" for more.
    if (next) {
      if (!readOnLoaded) {
        std::string why;
        if (!aitools::loadAfterPage(book.pageText, &readOn, &why)) {
          *error = true;
          return why.empty() ? std::string("The text after this page could not be read.") : why;
        }
        readOnLoaded = true;  // readOn.pageText is the part right after the page
      } else if (!aitools::nextPart(&readOn)) {
        return "That was the end of the book.";
      }
      return std::string(kReadRule) + "Book: " + book.title + ". Chapter: " + readOn.chapter +
             ". The text that follows:\n\n" + readOn.pageText;
    }
    char head[160];
    std::snprintf(head, sizeof(head), "Book: %s. Chapter: %s. Page %d of the chapter.\n\n", book.title.c_str(),
                  book.chapter.c_str(), book.page);
    return kReadRule + (head + book.pageText);
  }
  if (name == "get_weather") return aitools::weather(error);
  if (name == "get_time") return aitools::localTime(error);
  if (name == "list_books") {
    const auto arg = [&call](const char* key) {
      const auto it = call.args.find(key);
      return it == call.args.end() ? std::string() : it->second;
    };
    const std::string limit = arg("limit");
    return aitools::listBooks(arg("filter"), arg("query"), limit.empty() ? 0 : std::atoi(limit.c_str()), &listed);
  }
  if (name == "open_book") {
    // By its number in the last list_books answer, else by title.
    const auto number = call.args.find("number");
    const auto title = call.args.find("title");
    std::string path, shown;
    if (number != call.args.end() && !number->second.empty()) {
      const int n = std::atoi(number->second.c_str());
      if (n < 1 || n > static_cast<int>(listed.size())) {
        *error = true;
        return listed.empty() ? "Call list_books first: open_book's number is a book's number in that list."
                              : "There is no book " + number->second + " in the last list.";
      }
      path = listed[n - 1].path;
      shown = listed[n - 1].title;
    } else if (title == call.args.end() || title->second.empty()) {
      *error = true;
      return "Give the book's title or its number in the last list_books answer.";
    } else if (!aitools::findBook(title->second, &path, &shown)) {
      *error = true;
      return "No book in the library has that title (list_books shows them).";
    }
    openBookPath = path;
    openBookAskedMs = millis();
    return "Opening \"" + shown + "\" when this answer has been spoken.";
  }
  if (name == "lookup_word") {
    const auto it = call.args.find("word");
    return aitools::lookupWord(it == call.args.end() ? std::string() : it->second, error);
  }
#if CROSSINK_DESK
  if (name == "pomodoro") {
    const auto action = call.args.find("action");
    const auto minutes = call.args.find("minutes");
    return aitools::pomodoro(action == call.args.end() ? std::string("status") : action->second,
                             minutes == call.args.end() ? std::string() : minutes->second, error);
  }
#endif
  if (name == "get_selection") {
    if (book.selection.empty()) {
      *error = true;
      return "Nothing is selected.";
    }
    return book.selection;
  }
  if (name == "add_note") {
    const auto it = call.args.find("text");
    if (it == call.args.end() || it->second.empty()) {
      *error = true;
      return "The note is empty.";
    }
    // No book open (opened from Apps; a last book loaded for get_current_page is not open either): the voice notes
    // file on the card (PLAN 41).
    if (book.title.empty() || book.fromLastBook) {
      if (!aitools::saveVoiceNote(it->second, book.fromLastBook ? book.title : std::string())) {
        *error = true;
        return "The note could not be saved.";
      }
      return std::string("No book is open, so it was saved in the voice notes file on the SD card (") +
             aitools::kVoiceNotesPath + "), with today's date and time. Tell the user so.";
    }
    // Saved with the book's clippings (My Clippings, Bookmarks & Clippings, /notes), the selection first when there
    // is one.
    const std::string text =
        book.selection.empty() ? "Note: " + it->second : book.selection + "\n\nNote: " + it->second;
    if (!ClippingsManager::saveNote(book.path, book.title, book.author, book.chapter, std::max(0, book.spine),
                                    book.page, 0, text)) {
      *error = true;
      return "The note could not be saved.";
    }
    return "Saved with the book's clippings.";
  }
#if CROSSINK_REMINDERS
  if (name == "set_alarm" || name == "add_reminder" || name == "list_reminders" || name == "cancel_reminder") {
    return reminders::runTool(name, call.args, error);
  }
#endif
  *error = true;
  return "This tool is not available on this reader yet.";
}

void AiAssistantActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      TouchHeaderBackButton::wasTapped(mappedInput, header)) {
    finish();
    return;
  }

  // The "Gemini · model ›" line under the header: change who talks; a new session starts with the new choice.
  if (!talking) {
    int px = 0, py = 0;
    if (mappedInput.wasScreenTapped(px, py) && py >= pickRect.y - 8 && py < pickRect.y + pickRect.height + 8 &&
        px >= pickRect.x && px < pickRect.x + pickRect.width) {
      const std::string before = aiPickSummary(true);
      startActivityForResult(
          std::make_unique<AiSettingsActivity>(renderer, mappedInput, AiSettingsActivity::Mode::PickVoice),
          [this, before](const ActivityResult&) {
            if (aiPickSummary(true) != before) {
              if (voice) voice->Stop();
              voice.reset();
              vendor = AiConfig::Get().Provider();
              startError.clear();
              view = AiVoice::View{};
              enteredMs = millis();
            }
            requestUpdate();
          });
      return;
    }
  }

  // "Interpret (Việt ⇄ English)": a new session in the other mode.
  if (!talking) {
    int px = 0, py = 0;
    if (mappedInput.wasScreenTapped(px, py) && py >= interpretRect.y - 8 &&
        py < interpretRect.y + interpretRect.height + 8 && px >= interpretRect.x &&
        px < interpretRect.x + interpretRect.width) {
      interpret = !interpret;
      restartSession();
      return;
    }
  }

  // Wi-Fi first, then the session.
  if (!voice && startError.empty()) {
    if (WiFi.status() == WL_CONNECTED) {
      voice = std::make_unique<AiVoice>();
      voice->SetIdleClose(180);  // 3 min without a turn (a press on the talk button opens it again)
      voice->SetInterpret(interpret);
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
    // A new state redraws at once. While the assistant talks or listens nothing else does: a panel refresh runs
    // its feeders at the top priority on both cores, the audio task starves and the voice breaks (owner's report
    // with Gemini Live, which sends its transcript a word at a time). The whole answer shows when the turn ends.
    const bool stateChanged = v.state != view.state || v.error != view.error || v.code != view.code;
    // Transcript pieces: every 1.5 s, every 3 s while the assistant talks (each redraw stops the network for ~0.7 s
    // on the Plus; the voice keeps 1.5 s in hand), none while the owner talks.
    const uint32_t transcriptEveryMs = v.state == AiVoice::State::kSpeaking ? 3000 : 1500;
    // While it talks, only with at least 1 s queued for the speaker: on a slow link (a long answer read aloud came at
    // ~65% of its pace) a redraw would empty it.
    const bool speakerAhead = v.state != AiVoice::State::kSpeaking || plusaudio::playPending() >= 16000;
    const bool transcriptOk =
        v.state != AiVoice::State::kListening && speakerAhead && millis() - lastDrawMs >= transcriptEveryMs;
    if (v.version != view.version && (stateChanged || transcriptOk)) {
#if CROSSINK_SERIAL_INPUT
      esp_rom_printf("[VDIAG %lu] assistant redraw: state %d -> %d%s\n", (unsigned long)millis(),
                     static_cast<int>(view.state), static_cast<int>(v.state), stateChanged ? "" : " (transcript)");
#endif
      view = v;
      lastDrawMs = millis();
      requestUpdate();
    }
    AiVoice::ToolCall call;
    while (voice->PopTool(&call)) {
      bool error = false;
      const std::string result = runTool(call, &error);
#if CROSSINK_SERIAL_INPUT
      {
        std::string args;
        for (const auto& [k, v] : call.args) args += k + "=" + v + " ";
        esp_rom_printf("[VDIAG %lu] tool %s %s-> %u bytes%s\n", (unsigned long)millis(),
                       call.tool ? call.tool->name : "?", args.c_str(), (unsigned)result.size(), error ? " (error)" : "");
      }
#endif
      voice->ToolDone(call, result, error);
    }
  }
  // open_book: once the answer has been spoken (the session is back to "hold to talk"), or 20 s at the latest.
  if (!openBookPath.empty() && millis() - openBookAskedMs > 1500 &&
      ((view.state != AiVoice::State::kThinking && view.state != AiVoice::State::kSpeaking) ||
       millis() - openBookAskedMs > 20000)) {
    const std::string path = std::move(openBookPath);
    openBookPath.clear();
    onSelectBook(path);
    return;
  }

  // Volume: the reader's volume keys (Up/Down); the slider is in the quick panel.
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) stepVolume(1);
  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) stepVolume(-1);

  // Push to talk: the on-screen button (touch) or Confirm held.
  const bool live = voice && view.state != AiVoice::State::kConnecting && view.state != AiVoice::State::kActivation &&
                    view.state != AiVoice::State::kError && view.state != AiVoice::State::kIdle;
  if (!live) {
    if (talking) setTalk(false);
    // Closed (quiet for a while) or failed: a press on the talk button (or Confirm) opens a new session.
    const bool ended = voice && (view.state == AiVoice::State::kIdle || view.state == AiVoice::State::kError);
    int px = 0, py = 0;
    const bool pressed = mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
                         (mappedInput.wasScreenTapped(px, py) && px >= talkButton.x &&
                          px < talkButton.x + talkButton.width && py >= talkButton.y &&
                          py < talkButton.y + talkButton.height);
    if (ended && pressed && WiFi.status() == WL_CONNECTED) {
      voice->Stop();
      voice = std::make_unique<AiVoice>();
      voice->SetIdleClose(180);
      voice->SetInterpret(interpret);
      std::string why;
      if (!voice->Start(vendor, &why)) {
        voice.reset();
        startError = why;
      }
      view = AiVoice::View{};
      view.state = AiVoice::State::kConnecting;  // not the "closed" line while the new session connects
      lastDrawMs = 0;
      requestUpdate();
    }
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

  // Who talks, tappable: "Gemini · gemini-live-... ›" opens "Change AI".
  {
    // An outlined chip: the summary cut to fit, then "›".
    const int sh = renderer.getLineHeight(SMALL_FONT_ID);
    const int pad = std::max(6, sh / 3);
    const char* arrow = "\xE2\x80\xBA";
    const int arrowW = renderer.getTextWidth(SMALL_FONT_ID, arrow);
    const std::string pick = renderer.truncatedText(SMALL_FONT_ID, aiPickSummary(true).c_str(),
                                                    width - 3 * pad - arrowW);
    pickRect = Rect{safe.x + side, y, width, sh + 2 * pad};
    renderer.drawRoundedRect(pickRect.x, pickRect.y, pickRect.width, pickRect.height, 1, pad, true);
    renderer.drawText(SMALL_FONT_ID, pickRect.x + pad, pickRect.y + pad, pick.c_str());
    renderer.drawText(SMALL_FONT_ID, pickRect.x + pickRect.width - pad - arrowW, pickRect.y + pad, arrow);
    y += pickRect.height + metrics.verticalSpacing;
    // Live interpreting (PLAN 42): filled while on.
    const std::string label = std::string(AiText("Interpret (Việt – English)", "Phiên dịch (Việt – English)")) +
                              ": " + (interpret ? tr(STR_STATE_ON) : tr(STR_STATE_OFF));
    interpretRect = Rect{safe.x + side, y, width, sh + 2 * pad};
    if (interpret) {
      renderer.fillRect(interpretRect.x, interpretRect.y, interpretRect.width, interpretRect.height, true);
    } else {
      renderer.drawRoundedRect(interpretRect.x, interpretRect.y, interpretRect.width, interpretRect.height, 1, pad, true);
    }
    const std::string fit = renderer.truncatedText(SMALL_FONT_ID, label.c_str(), width - 2 * pad);
    renderer.drawText(SMALL_FONT_ID, interpretRect.x + pad, interpretRect.y + pad, fit.c_str(), !interpret);
    y += interpretRect.height + metrics.verticalSpacing;
  }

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
  // The volume (changed with the volume keys) on a line above the talk button.
  char volumeText[40];
  std::snprintf(volumeText, sizeof(volumeText), "%s %d%%", tr(STR_VOLUME), static_cast<int>(SETTINGS.plusSpeakerVolume));
  const int volY = talkButton.y - metrics.verticalSpacing - lh;
  renderer.drawCenteredText(UI_10_FONT_ID, volY, volumeText);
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
  } else if (interpret) {
    // The last words heard and their translation, large.
    const AiVoice::Line* heard = nullptr;
    const AiVoice::Line* said = nullptr;
    for (auto it = view.lines.rbegin(); it != view.lines.rend() && (!heard || !said); ++it) {
      if (it->user && !heard) heard = &*it;
      if (!it->user && !said && !heard) said = &*it;  // the translation after the last words heard
    }
    const int lh12 = renderer.getLineHeight(UI_12_FONT_ID);
    const int half = (bottom - y) / 2;
    const auto block = [&](const char* title, const AiVoice::Line* line, const int top, const int height) {
      int ly = top;
      renderer.drawText(SMALL_FONT_ID, safe.x + side, ly, title, true, EpdFontFamily::BOLD);
      ly += renderer.getLineHeight(SMALL_FONT_ID) + 4;
      const int maxLines = std::max(1, (top + height - ly) / lh12);
      if (!line) return;
      for (const auto& w : renderer.wrappedText(UI_12_FONT_ID, line->text.c_str(), width, maxLines)) {
        renderer.drawText(UI_12_FONT_ID, safe.x + side, ly, w.c_str());
        ly += lh12;
      }
    };
    block(AiText("Heard", "Nghe được"), heard, y, half);
    renderer.drawLine(safe.x + side, y + half - metrics.verticalSpacing / 2, safe.x + side + width,
                      y + half - metrics.verticalSpacing / 2, true);
    block(AiText("Translation", "Bản dịch"), said, y + half, bottom - y - half);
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
