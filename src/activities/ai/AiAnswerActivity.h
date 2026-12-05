#pragma once

#if CROSSINK_AI

#include <ai_proto.h>

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "ai/ai_provider.h"
#include "components/TouchActionButtons.h"  // Rect
#include "util/ButtonNavigator.h"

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
class AiAnswerActivity final : public Activity {
 public:
  AiAnswerActivity(GfxRenderer& renderer, MappedInputManager& input, std::string title, std::string question,
                   AiAnswerNote note = {});
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return job && (!doneSeen || job->Get().speaking); }

 private:
  std::string title;
  std::string question;
  AiAnswerNote note;
  std::string answer;  // the whole answer once it is complete ("" before, or after an error)
  bool saved = false;  // this answer is in the notes already
  bool confirmHoldHandled = false;
  Rect saveRect;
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

  void startJob();
  void openPicker();
  void saveNote();
  void setText(std::string value);
  void layout();
  void turn(int direction);
};

#endif  // CROSSINK_AI
