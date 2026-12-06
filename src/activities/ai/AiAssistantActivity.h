#pragma once

#if CROSSINK_AI_VOICE

#include <memory>
#include <string>
#include <vector>

#include "AiAssistantTools.h"
#include "activities/Activity.h"
#include "ai/ai_voice.h"
#include "components/TouchActionButtons.h"  // Rect

// What the assistant's device tools can see of the book (xteink-pokemon): filled by the reader when the assistant is
// opened from a book, empty from the Apps tab.
struct AiBookContext {
  std::string title, author, chapter;
  std::string pageText;
  std::string selection;
  int page = 0;  // 1-based page in the chapter
  bool fromLastBook = false;  // pageText is the chapter's text around the last reading position (opened from Apps)
  std::string chapterText;    // fromLastBook: the whole chapter as plain text, and where the text given so far ends
  size_t readTo = 0;
  std::string path;           // fromLastBook: the EPUB and the chapter's spine item
  int spine = -1;
};

// The voice assistant on the Metalio Plus (xteink-pokemon, after inkdesk-metalio's assistant_view): push to talk with
// the on-screen button (touch) or a held Confirm, the conversation in pages (latest at the bottom), xiaozhi's
// activation code with a QR code to xiaozhi.me. The session (AiVoice) owns the microphone, the speaker and the
// WebSocket on its own task; the device tools the assistant asks for run here, on the app's task. Wi-Fi is joined on
// entry (Bluetooth paused meanwhile, as in Desk) and dropped on exit.
class AiAssistantActivity final : public Activity {
 public:
  AiAssistantActivity(GfxRenderer& renderer, MappedInputManager& input, AiBookContext book = {});
  bool isAiAssistant() const override { return true; }  // the AI key stays Confirm here
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  AiBookContext book;
  std::unique_ptr<AiVoice> voice;
  AiVendor vendor = AiVendor::kXiaozhi;
  bool wifiStarted = false;
  bool sessionStarted = false;
  uint32_t enteredMs = 0;
  uint32_t lastDrawMs = 0;
  std::string startError;
  AiVoice::View view;
  bool talking = false;
  bool touchTalk = false;
  Rect talkButton;
  Rect header;
  Rect pickRect;  // "Gemini · model ›": tap to change AI
  Rect interpretRect;  // "Interpret (Việt ⇄ English)": tap to switch live interpreting on or off
  bool interpret = false;  // PLAN 42: the session translates what it hears instead of answering
  void restartSession();
  bool lastBookTried = false;
  // The open book read on past its page (get_current_page): the EPUB's text after the page, loaded on the first call.
  AiBookContext readOn;
  bool readOnLoaded = false;
  std::string openBookPath;     // open_book: opened once the answer has been spoken
  std::vector<aitools::ListedBook> listed;  // the last list_books answer, for open_book's "number"
  uint32_t openBookAskedMs = 0;

  void setTalk(bool down);
  void stepVolume(int steps);
  std::string runTool(const AiVoice::ToolCall& call, bool* error);
};

#endif  // CROSSINK_AI_VOICE
