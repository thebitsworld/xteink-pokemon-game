#pragma once

// The reader side of read aloud (CROSSINK_TTS; xteink-pokemon, after EchoPoint's ReadAloudReader, MIT): where
// reading stands, which sentences are queued, and how the view follows the sentence being spoken.
//
// The reading position is a word of a laid-out page {chapter, page, word}, with the source offset kept beside it
// for a new layout. Page turns only move the view. A session starts at the displayed page, feeds whole sentences to
// the service from the displayed chapter, and turns the page when the next sentence starts on another page. A view
// that leaves the spoken sentence stops following until it lands there again or the user asks to go back.
//
// Differences from EchoPoint: sentences come only from the chapter on screen (CrossInk's other chapter caches depend
// on the render mode the reader picked, and opening one with the wrong spec deletes it). At a chapter's end the
// follower shows the next chapter and reading goes on there; a reader that browsed to another chapter pauses the
// speech once the queued sentences are spoken, until it returns ("Go to reading position").
//
// Everything runs on the main loop, under the render lock the caller holds.

#if CROSSINK_TTS

#include <Epub.h>
#include <Epub/Section.h>
#include <ReadAloudText.h>

#include <memory>
#include <string>
#include <vector>

#include "audio/ReadAloudService.h"

namespace readaloud {

class ReadAloudReader {
 public:
  // What the reader shows while a tick runs.
  struct Context {
    Section* section = nullptr;  // the displayed chapter, if it is loaded
    int spine = 0;               // the displayed chapter's index
    int page = -1;               // section->currentPage, or -1 without a section
    bool covered = false;        // another screen is over the page: the view must not move
  };

  // The sentence being spoken, in source offsets. Words that overlap [start, end) are marked.
  struct Highlight {
    bool valid = false;
    uint16_t spine = 0;
    uint32_t start = 0;
    uint32_t end = 0;
  };

  // What the reader must do after a tick; it holds the render lock.
  struct Action {
    enum class Show : uint8_t { Keep, Page, Spine };
    Show show = Show::Keep;         // follow the speech: another page of this chapter, or another chapter
    int page = 0;                   // Show::Page and Show::Spine
    uint16_t spine = 0;             // Show::Spine
    bool repaintHighlight = false;  // the highlight moved on the displayed page
    bool jumped = false;            // a start moved it: show it at once
    bool stopped = false;           // the session ended: clear the highlight and repaint
    Error error = Error::None;      // why, when it was not on purpose
  };

  bool active() const { return active_; }
  bool following() const { return following_; }
  // The view stays where the user put it (a restart after a settings change while browsing).
  void stopFollowing() { following_ = false; }
  const Highlight& highlight() const { return highlight_; }
  VoiceId voice() const { return voice_; }

  // Picks the voice for `epub` and the saved choices and checks its files. `sampleWords` are the words of the
  // displayed page, for choosing the language of an untagged book.
  Error prepare(const Epub& epub, const std::vector<Word>& sampleWords);
  // Opens a session with the voice of the last prepare(), reading from page `page` of the displayed chapter.
  Error start(const std::shared_ptr<Epub>& epub, const Context& view, int page);
  // Ends the session. The service stops too.
  void stop();

  // One loop pass: the external stop, the view check, the sentence now speaking, the feeder.
  Action tick(const Context& view);

  // The reading position: the sentence being spoken, or the next one queued. False without a session.
  bool readingPosition(uint16_t& spine, int& page) const;
  // Everything on the `pageCount` pages built so far of chapter `spine` is queued or spoken: the next words are on a page
  // that is not there yet.
  bool waitsForPage(int spine, int pageCount) const {
    return active_ && cursorSpine_ == spine && pageCount > 0 && waitPageCount_ == pageCount;
  }
  // The view moves to the reading position and following starts again. The caller shows it.
  void resumeFollowing(int spine, int page);

  // The text of a popup for a failed start or an unexpected stop.
  static std::string errorText(Error error, VoiceId voice);
  // The voice the saved choices (Read aloud settings: voice, size) give for text in `language` (Auto picks by it).
  // The AI's answers read aloud with the reader's voice use it too (PLAN 106a).
  static VoiceId voiceFor(Voice language);

 private:
  struct Meta {
    uint32_t id = 0;
    uint16_t spine = 0;
    int page = 0;     // page of its first word
    int endPage = 0;  // page of its last word
    uint32_t start = UNKNOWN_OFFSET;
    uint32_t end = UNKNOWN_OFFSET;
    bool silence = false;
  };
  enum class Feed : uint8_t { Queued, Wait, ChapterDone, Failed };

  Feed feedOnce(const Context& view, int room);
  bool advanceChapter(const Context& view, Action& action);
  bool enqueueSentence(const Utterance& sentence, int page, int endPage);
  bool enqueueSilence(int page);
  void remember(const Meta& meta);
  const Meta* find(uint32_t id) const;
  bool touchesPage(const Meta& meta, const Context& view) const;
  void followTo(const Meta& meta, const Context& view, Action& action);
  void showPlaying(const Meta& meta, const Context& view, Action& action);
  void resumeIfShowing(const Context& view);
  void relayout(const Context& view);
  void jumpTo(uint16_t spine, int page, uint32_t offset);
  void finish();

  static constexpr size_t META_RING = 16;
  static constexpr int MAX_QUEUED = 3;
  static constexpr int MAX_FEED_PAGES = 4;
  static constexpr uint16_t MAX_CODEPOINTS = 400;
  static constexpr uint16_t SILENT_PAGE_MS = 1500;

  std::shared_ptr<Epub> epub_;
  VoiceId voice_ = VoiceId::EnS;
  Config config_;
  bool active_ = false;
  bool following_ = true;
  // A turn is owed: the chapter was not loaded, or the page was covered, when the sentence began.
  bool followPending_ = false;
  // After a start the first sentence queued stands in as playing, so the highlight shows it while the voice loads.
  bool jumped_ = false;
  bool endOfBook_ = false;
  uint32_t generation_ = 0;
  uint32_t nextId_ = 1;
  uint32_t layout_ = 0;  // the displayed section's layout signature the pages below count in

  // Where the next words come from: `cursorWord_` words of page `cursorPage_` were read already. After a new layout
  // the page is found again from `cursorOffset_`, and the words that end before it count as read.
  uint16_t cursorSpine_ = 0;
  int cursorPage_ = 0;
  size_t cursorWord_ = 0;
  uint32_t cursorOffset_ = UNKNOWN_OFFSET;
  bool cursorByOffset_ = false;

  uint8_t failedLoads_ = 0;   // consecutive failed loads of one page
  bool feedWaiting_ = false;  // the last feed had to wait; retried after FEED_RETRY_MS
  unsigned long feedWaitMs_ = 0;
  int waitPageCount_ = 0;  // the built pages the last feed used up in an unfinished chapter; 0 = it did not
  int loggedWaitSpine_ = -1;

  Meta ring_[META_RING];
  size_t ringCount_ = 0;
  size_t ringNext_ = 0;
  Meta playing_;
  bool havePlaying_ = false;
  uint32_t lastPlayingId_ = 0;
  Highlight highlight_;

  // The last page the follower showed, and the last view checked for a way back to the speech.
  int followSpine_ = -1;
  int followPage_ = -1;
  int checkedSpine_ = -1;
  int checkedPage_ = -1;

  std::vector<Word> words_;
  std::vector<uint16_t> wordPage_;   // per word in words_: its page
  std::vector<uint16_t> wordIndex_;  // per word in words_: its index among the page's collected words
  std::vector<Utterance> sentences_;
};

}  // namespace readaloud

#endif
