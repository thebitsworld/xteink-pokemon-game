#pragma once

#if CROSSINK_AI && CROSSINK_ASK_AI  // Ask AI in the reader (CROSSINK_ASK_AI, built on no reader since 2026-12-16)

#include <ai_proto.h>

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "ai/ai_provider.h"
#include "components/TouchActionButtons.h"  // Rect
#include "util/ButtonNavigator.h"

#if CROSSINK_TTS
#include "ai/ai_local_voice.h"
#endif

// Where "Save to notes" files an answer: the book's clippings (My Clippings.txt, as the assistant's add_note tool),
// headed by what was asked (`heading`, e.g. "Who or what is this?: the fox"). No title: the answer cannot be saved.
struct AiAnswerNote {
  std::string title, author, chapter;
  int page = 0;  // 1-based page in the chapter
  std::string heading;
  std::string path;   // the EPUB: the note joins its clippings (Bookmarks & Clippings, /notes)
  int spine = 0;      // its spine item, and the item's page count when the answer was asked
  int pageCount = 0;
};

// An AI answer, streamed onto pages (xteink-pokemon, from inkdesk-metalio's ai_answer_view). Joins the last Wi-Fi
// network (Bluetooth paused meanwhile, as in Desk), asks AiConfig's text provider, and shows the text as it arrives.
// Back closes at once: the job is told to stop and ends on its own task. Confirm (or the "Save" button) saves the
// answer to the book's notes; a held Confirm (or a tap on "Answered by ... ›") changes who answers.
//
// Less quota (PLAN 106): an answer is kept on the card (src/ai/ai_answer_cache) and the same question shows it again
// without a network call, with "Ask again" to ask anyway; a used-up quota or a rate limit offers "Ask <another AI>"
// (a key's vendor, or xiaozhi on the Plus); answers read aloud use the reader's own voices when the owner chose so
// (Settings > System > AI > Answer voice). The action button ("Ask again" / "Ask Claude") sits beside "Save"; a held
// Confirm runs it when there is one.
class AiAnswerActivity final : public Activity {
 public:
  AiAnswerActivity(GfxRenderer& renderer, MappedInputManager& input, std::string title, std::string question,
                   AiAnswerNote note = {}, AiTaskContext context = {});
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;

 private:
  enum class Speak : uint8_t { None, Service, Reader };
  enum class Action : uint8_t { None, AskAgain, AskOther, ResumeVoice };

  std::string title;
  std::string question;
  AiAnswerNote note;
  AiTaskContext context;
  std::string answer;  // the whole answer once it is complete ("" before, or after an error)
  bool saved = false;  // this answer is in the notes already
  bool confirmHoldHandled = false;
  Rect saveRect;
  Rect actionRect;
  Action action = Action::None;
  AiVendor otherVendor = AiVendor::kCount;  // Action::AskOther: who
  AiVendor askedVendor = AiVendor::kCount;  // who this answer is from
  std::string askedModel;
  std::string actionLabel;
  Action actionBefore = Action::None;  // what Action::ResumeVoice stands in for, and its label
  std::string labelBefore;
  std::string cacheKey;     // where the answer is kept on the card ("" = not kept)
  bool fromCache = false;   // the page shows a kept answer
  Speak speak = Speak::None;
  std::string voiceNote;    // the reader's voices are missing: said under the answer
#if CROSSINK_TTS
  AiLocalVoice localVoice;
#endif
  std::shared_ptr<AiTextJob> job;
  bool wifiStarted = false;
  bool doneSeen = false;
  int seenVersion = -1;
  size_t shownTextLen = 0;     // how much of the answer the page shows (whole sentences while it streams)
  bool shownComplete = false;
  uint32_t lastDrawMs = 0;
  std::string text;    // what the page shows: the answer, or a status / error line
  std::string footer;  // "Answered by Claude · claude-haiku-5-5 ›" (tap: change AI)
  std::string picked;  // aiPickSummary when the question was asked
  Rect footerRect;
  std::vector<std::string> lines;
  std::vector<size_t> starts;
  size_t page = 0, nextOffset = 0;
  int lineHeight = 1;
  Rect header, body;
  ButtonNavigator navigator;

  void startJob(bool bypassCache = false, AiVendor vendorOverride = AiVendor::kCount);
  bool showCached();
  void chooseSpeak(AiVendor vendor);
  void stopSpeaking();
  bool speakingNow() const;
  bool voicePaused() const;
  void offerResume();
  void offerOtherVendor(AiVendor failed);
  void runAction();
  void openPicker();
  void saveNote();
  void setText(std::string value);
  void layout();
  void turn(int direction);
};

#endif  // CROSSINK_AI && CROSSINK_ASK_AI
