#pragma once

#if CROSSINK_AI && CROSSINK_TTS

// xteink-pokemon (PLAN 106a): an AI answer read aloud by the reader's own offline voices (the read-aloud engine,
// vtts, voices from /voices/ on the card), so no text-to-speech request spends the vendor's quota. It drives
// READ_ALOUD (src/audio/ReadAloudService) from the app's task: the answer's finished sentences are queued as the text
// streams in; the voice (Vietnamese or English) is picked from the first sentences, as read aloud picks by the page.
// The book's read aloud and this never play together: the answer screen stops the book's first, and leaving the
// screen stops this.

#include <ai_proto.h>

#include <deque>
#include <string>

class AiLocalVoice {
 public:
  /** The voices the saved choices give are on the card (for the AI's language): "On the reader" can work. */
  static bool voicesPresent();
  /** Why the voices cannot be used ("" if they can), for the answer screen. */
  static std::string missingText();

  /** The answer so far (`text`, plain), `complete` once it is all in. Starts the voice with the first sentence. */
  void feed(const std::string& text, bool complete);
  /** Hand queued sentences to the engine. Every loop pass. */
  void tick();
  void stop();
  /** Loading, speaking or with sentences still to speak. */
  bool speaking() const;
  /** The sound output was changed or lost: resume() goes on from there. */
  bool paused() const;
  void resume();
  /** Less than `ms` of speech is ready while more is coming (the screen waits with a refresh then). */
  bool bufferBelow(uint32_t ms) const;
  /** Why it stopped or never started ("" while fine). */
  const std::string& error() const { return error_; }

 private:
  bool started_ = false;
  bool failed_ = false;
  size_t fed_ = 0;  // bytes of the answer handed to the splitter
  uint32_t nextId_ = 1;
  SentenceSplitter splitter_;
  std::deque<std::string> queue_;
  std::string error_;
  void start(const std::string& sample);
};

#endif  // CROSSINK_AI && CROSSINK_TTS
