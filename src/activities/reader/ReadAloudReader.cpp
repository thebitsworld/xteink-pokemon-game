#include "ReadAloudReader.h"

#if CROSSINK_TTS

#include <Arduino.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "CrossPointSettings.h"
#include "ReadAloudPageWords.h"

namespace readaloud {
namespace {

constexpr size_t SAMPLE_BYTES = 3000;  // enough text to tell the language of a page
constexpr uint8_t MAX_FAILED_LOADS = 3;
constexpr unsigned long FEED_RETRY_MS = 250;

bool known(const uint32_t offset) { return offset != UNKNOWN_OFFSET; }

const char* voiceName(const Voice voice) { return voice == Voice::Vi ? "vi" : voice == Voice::En ? "en" : "unknown"; }

// The words of the page, up to SAMPLE_BYTES of text, for language detection.
std::string sampleText(const std::vector<Word>& words) {
  std::string text;
  for (const Word& word : words) {
    if (word.flags & SKIP) continue;
    if (text.size() >= SAMPLE_BYTES) break;
    text += word.text;
    text += ' ';
  }
  return text;
}

// The language to speak: the book's tag when it has a usable one, else the page text.
Voice chooseLanguage(const Epub& epub, const std::vector<Word>& sampleWords) {
  const Voice tag = voiceForTag(epub.getLanguage());
  const Voice text = detectFromText(sampleText(sampleWords));
  Voice chosen = tag;
  // A book may be tagged wrongly: Vietnamese text in a book tagged English is read in Vietnamese.
  if (tag == Voice::Unknown) {
    chosen = text == Voice::Unknown ? Voice::En : text;
  } else if (tag == Voice::En && text == Voice::Vi) {
    chosen = Voice::Vi;
  }
  LOG_INF("TTS", "Language: book tag '%s' (%s), page text %s, speaking %s", epub.getLanguage().c_str(), voiceName(tag),
          voiceName(text), voiceName(chosen));
  return chosen;
}

// "Auto" reads a Vietnamese book with the Vietnamese voice that also reads English words, anything else in English.
VoiceId pickVoice(const VoiceChoice choice, const VoiceSize size, const Voice language) {
  const bool small = size == VoiceSize::S;
  switch (choice) {
    case VoiceChoice::English:
      return small ? VoiceId::EnS : VoiceId::EnM;
    case VoiceChoice::Vietnamese:
      return small ? VoiceId::ViS : VoiceId::ViM;
    case VoiceChoice::VietnameseEnglish:
      return small ? VoiceId::ViEnS : VoiceId::ViEnM;
    case VoiceChoice::Auto:
      break;
  }
  if (language == Voice::Vi) return small ? VoiceId::ViEnS : VoiceId::ViEnM;
  return small ? VoiceId::EnS : VoiceId::EnM;
}

// The first known source offset on a page, or UNKNOWN_OFFSET.
uint32_t firstOffsetOfPage(Section& section, const int page) {
  const auto loaded = section.loadPage(page);
  if (!loaded) return UNKNOWN_OFFSET;
  std::vector<Word> words;
  collectPageWords(*loaded, words);
  for (const Word& word : words) {
    if (known(word.start)) return word.start;
  }
  return UNKNOWN_OFFSET;
}

// The page that holds `offset`: the last page whose first word starts at or before it (pages without words are
// skipped over). `fallback` when the offset is unknown or no page has a known offset.
int pageForOffset(Section& section, const uint32_t offset, const int fallback) {
  if (!known(offset) || section.pageCount == 0) return fallback;
  int lo = 0;
  int hi = static_cast<int>(section.pageCount) - 1;
  int found = -1;
  while (lo <= hi) {
    const int mid = lo + (hi - lo) / 2;
    int probe = mid;
    uint32_t start = UNKNOWN_OFFSET;
    while (probe <= hi && !known(start = firstOffsetOfPage(section, probe))) ++probe;
    if (probe > hi) {
      hi = mid - 1;
    } else if (start <= offset) {
      found = probe;
      lo = probe + 1;
    } else {
      hi = mid - 1;
    }
  }
  return found >= 0 ? found : fallback;
}

}  // namespace

Error ReadAloudReader::prepare(const Epub& epub, const std::vector<Word>& sampleWords) {
  const auto choice = static_cast<VoiceChoice>(
      std::min<uint8_t>(SETTINGS.readAloudVoice, static_cast<uint8_t>(VOICE_CHOICE_COUNT - 1)));
  const auto size =
      static_cast<VoiceSize>(std::min<uint8_t>(SETTINGS.readAloudVoiceSize, static_cast<uint8_t>(VOICE_SIZE_COUNT - 1)));
  const Voice language = choice == VoiceChoice::Auto ? chooseLanguage(epub, sampleWords) : Voice::Unknown;
  voice_ = pickVoice(choice, size, language);
  config_.voice = voice_;
  config_.method = Method::Sonic;
  config_.speedIndex = SETTINGS.readAloudSpeed;
  config_.cores = 2;
  const Error error = READ_ALOUD.prepare(config_);
  if (error != Error::None) LOG_ERR("TTS", "Read aloud is not ready: error %u", static_cast<unsigned>(error));
  return error;
}

Error ReadAloudReader::start(const std::shared_ptr<Epub>& epub, const Context& view, const int page) {
  stop();
  if (!view.section) return Error::EngineInitFailed;
  const Error error = READ_ALOUD.start(config_);
  if (error != Error::None) {
    LOG_ERR("TTS", "Read aloud did not start: error %u", static_cast<unsigned>(error));
    return error;
  }
  epub_ = epub;
  active_ = true;
  following_ = true;
  followPending_ = false;
  jumped_ = true;
  endOfBook_ = false;
  generation_ = READ_ALOUD.generation();
  layout_ = view.section->layoutSignature();
  cursorSpine_ = static_cast<uint16_t>(view.spine);
  cursorPage_ = std::max(0, page);
  cursorWord_ = 0;
  cursorOffset_ = UNKNOWN_OFFSET;
  cursorByOffset_ = false;
  failedLoads_ = 0;
  feedWaiting_ = false;
  ringCount_ = ringNext_ = 0;
  havePlaying_ = false;
  lastPlayingId_ = 0;
  highlight_ = {};
  followSpine_ = view.spine;
  followPage_ = view.page;
  checkedSpine_ = checkedPage_ = -1;
  loggedWaitSpine_ = -1;
  LOG_INF("TTS", "Reading starts at chapter %u page %d", static_cast<unsigned>(cursorSpine_), cursorPage_);
  return Error::None;
}

void ReadAloudReader::stop() {
  if (!active_) return;
  READ_ALOUD.stop();
  finish();
}

void ReadAloudReader::finish() {
  active_ = false;
  highlight_ = {};
  havePlaying_ = false;
  jumped_ = false;
  ringCount_ = ringNext_ = 0;
  endOfBook_ = false;
  epub_.reset();
  std::vector<Word>().swap(words_);
  std::vector<uint16_t>().swap(wordPage_);
  std::vector<uint16_t>().swap(wordIndex_);
  std::vector<Utterance>().swap(sentences_);
}

VoiceId ReadAloudReader::voiceFor(const Voice language) {
  const auto choice = static_cast<VoiceChoice>(
      std::min<uint8_t>(SETTINGS.readAloudVoice, static_cast<uint8_t>(VOICE_CHOICE_COUNT - 1)));
  const auto size =
      static_cast<VoiceSize>(std::min<uint8_t>(SETTINGS.readAloudVoiceSize, static_cast<uint8_t>(VOICE_SIZE_COUNT - 1)));
  return pickVoice(choice, size, language);
}

std::string ReadAloudReader::errorText(const Error error, const VoiceId voice) {
  char text[200];
  switch (error) {
    case Error::None:
      return {};
    case Error::VoiceFileMissing:
      snprintf(text, sizeof(text), tr(STR_TTS_ERR_VOICE_MISSING), ReadAloudService::voiceFileName(voice));
      return text;
    case Error::LexiconFileMissing:
      return tr(STR_TTS_ERR_WORD_LIST_MISSING);
    case Error::NotEnoughMemory:
      return tr(STR_TTS_ERR_MEMORY);
    case Error::EngineInitFailed:
      return tr(STR_TTS_ERR_ENGINE);
    case Error::AudioBusy:
      return tr(STR_TTS_ERR_AUDIO_BUSY);
    case Error::OutputFailed:
      break;
  }
  return tr(STR_TTS_ERR_OUTPUT);
}

// ---------------------------------------------------------------------------
// Reading position

bool ReadAloudReader::readingPosition(uint16_t& spine, int& page) const {
  if (!active_) return false;
  if (havePlaying_) {
    spine = playing_.spine;
    page = playing_.page;
    return true;
  }
  if (ringCount_ > 0) {
    const Meta& oldest = ring_[(ringNext_ + META_RING - ringCount_) % META_RING];
    spine = oldest.spine;
    page = oldest.page;
    return true;
  }
  spine = cursorSpine_;
  page = cursorPage_;
  return true;
}

void ReadAloudReader::resumeFollowing(const int spine, const int page) {
  following_ = true;
  followSpine_ = spine;
  followPage_ = page;
  checkedSpine_ = checkedPage_ = -1;
}

const ReadAloudReader::Meta* ReadAloudReader::find(const uint32_t id) const {
  for (size_t i = 0; i < ringCount_; ++i) {
    const Meta& meta = ring_[i];
    if (meta.id == id) return &meta;
  }
  return nullptr;
}

void ReadAloudReader::remember(const Meta& meta) {
  ring_[ringNext_] = meta;
  ringNext_ = (ringNext_ + 1) % META_RING;
  ringCount_ = std::min(ringCount_ + 1, META_RING);
}

// ---------------------------------------------------------------------------
// View helpers

bool ReadAloudReader::touchesPage(const Meta& meta, const Context& view) const {
  return view.section && view.page >= 0 && meta.spine == view.spine && meta.page <= view.page &&
         view.page <= meta.endPage;
}

// Following: the view goes to the page of the sentence that starts now.
void ReadAloudReader::followTo(const Meta& meta, const Context& view, Action& action) {
  followPending_ = false;
  if (meta.spine != view.spine) {
    action.show = Action::Show::Spine;
    action.spine = meta.spine;
    action.page = meta.page;
    followSpine_ = meta.spine;
    followPage_ = -1;
  } else if (!view.section) {
    // The chapter is being loaded again: turn when it is there. Until then whatever page it shows is the
    // follower's page, not a move by the user.
    followPending_ = true;
    followSpine_ = view.spine;
    followPage_ = -1;
  } else if (meta.page != view.page && meta.page < static_cast<int>(view.section->pageCount)) {
    action.show = Action::Show::Page;
    action.page = meta.page;
    followPage_ = meta.page;
  }
}

// Not following: the view may have come to the page of the sentence being spoken.
void ReadAloudReader::resumeIfShowing(const Context& view) {
  if (following_ || !havePlaying_ || !view.section) return;
  if (view.spine == checkedSpine_ && view.page == checkedPage_) return;
  checkedSpine_ = view.spine;
  checkedPage_ = view.page;
  if (touchesPage(playing_, view)) {
    LOG_INF("TTS", "The view is on the spoken sentence again: following");
    resumeFollowing(view.spine, view.page);
  }
}

// A new layout (font, margins, orientation) renumbers the pages: reading begins again at the sentence that was
// being spoken, found by its source offset in the new pages.
void ReadAloudReader::relayout(const Context& view) {
  // The sentence being spoken, else the oldest one queued, else the cursor; only one in the displayed chapter.
  uint32_t offset = cursorSpine_ == view.spine ? cursorOffset_ : UNKNOWN_OFFSET;
  const Meta* oldest = ringCount_ > 0 ? &ring_[(ringNext_ + META_RING - ringCount_) % META_RING] : nullptr;
  if (havePlaying_ && playing_.spine == view.spine && known(playing_.start)) {
    offset = playing_.start;
  } else if (oldest && oldest->spine == view.spine && known(oldest->start)) {
    offset = oldest->start;
  }
  const int page = view.section ? pageForOffset(*view.section, offset, std::max(0, view.page)) : std::max(0, view.page);
  LOG_INF("TTS", "New layout: reading again from chapter %d page %d (offset %u)", view.spine, page,
          static_cast<unsigned>(offset));
  jumpTo(static_cast<uint16_t>(view.spine), page, offset);
  // The reader keeps its place across the new layout: the page it shows is the follower's page.
  if (following_) {
    followSpine_ = view.spine;
    followPage_ = view.page;
  }
}

void ReadAloudReader::jumpTo(const uint16_t spine, const int page, const uint32_t offset) {
  generation_ = READ_ALOUD.flush();
  cursorSpine_ = spine;
  cursorPage_ = page;
  cursorWord_ = 0;
  cursorOffset_ = offset;
  cursorByOffset_ = known(offset);
  endOfBook_ = false;
  feedWaiting_ = false;
  failedLoads_ = 0;
  ringCount_ = ringNext_ = 0;
  // The highlight stays until the first new sentence replaces it, so its repaint clears it.
  jumped_ = true;
}

// ---------------------------------------------------------------------------
// Tick

ReadAloudReader::Action ReadAloudReader::tick(const Context& view) {
  Action action;
  if (!active_) return action;

  // The service ended the session: the AI took the speaker, the speaker failed, or the engine did.
  if (!READ_ALOUD.isActive()) {
    action.stopped = true;
    action.error = READ_ALOUD.lastError();
    LOG_INF("TTS", "The session ended outside the reader (error %u)", static_cast<unsigned>(action.error));
    finish();
    return action;
  }

  if (view.section && view.spine == cursorSpine_) {
    const uint32_t layout = view.section->layoutSignature();
    if (layout_ == 0) {
      layout_ = layout;  // the first sight of a chapter reading moved on to
    } else if (layout != layout_) {
      layout_ = layout;
      relayout(view);
    }
  }

  // The user moved the view away from the speech: reading goes on, the view stays.
  if (following_ && view.section && !view.covered) {
    if (followSpine_ == view.spine && followPage_ < 0) {
      followPage_ = view.page;  // after a jump to another chapter: the page it landed on
    } else if (followSpine_ != view.spine || followPage_ != view.page) {
      following_ = false;
      LOG_INF("TTS", "The view moved to chapter %d page %d: not following", view.spine, view.page);
    }
  }
  resumeIfShowing(view);

  // A turn that waited for the chapter to be loaded again, or for the page to be shown again.
  if (followPending_ && following_ && havePlaying_ && view.section && !view.covered) followTo(playing_, view, action);

  // The sentence that is being spoken now.
  const Playing playing = READ_ALOUD.playing();
  if (playing.valid && playing.gen == generation_ && playing.id != lastPlayingId_) {
    lastPlayingId_ = playing.id;
    if (const Meta* meta = find(playing.id)) showPlaying(*meta, view, action);
  }

  // The sentences after it.
  if (endOfBook_) {
    if (READ_ALOUD.outstanding() == 0) {
      LOG_INF("TTS", "End of the book");
      READ_ALOUD.stop();
      action.stopped = true;
      finish();
    }
    return action;
  }
  // A feed that had to wait (page not built, sentence runs on) loads pages from the card: not again every frame.
  if (feedWaiting_ && millis() - feedWaitMs_ < FEED_RETRY_MS) return action;
  feedWaiting_ = false;
  for (int pass = 0; pass < 4 && action.show != Action::Show::Spine; ++pass) {
    const int room = MAX_QUEUED - READ_ALOUD.outstanding();
    if (room <= 0) break;
    const Feed fed = feedOnce(view, room);
    if (fed == Feed::Queued) continue;
    if (fed == Feed::ChapterDone && advanceChapter(view, action)) continue;
    if (!endOfBook_) {
      feedWaiting_ = true;
      feedWaitMs_ = millis();
    }
    break;
  }
  // After a start the highlight and the view move at once, also while the voice loads.
  if (jumped_ && ringCount_ > 0) {
    jumped_ = false;
    const Meta first = ring_[(ringNext_ + META_RING - ringCount_) % META_RING];
    lastPlayingId_ = first.id;
    action.jumped = true;
    showPlaying(first, view, action);
  }
  return action;
}

void ReadAloudReader::showPlaying(const Meta& meta, const Context& view, Action& action) {
  const bool hadHighlight = havePlaying_ && highlight_.valid && touchesPage(playing_, view);
  playing_ = meta;
  havePlaying_ = true;
  highlight_ = (meta.silence || !known(meta.start) || !known(meta.end))
                   ? Highlight{}
                   : Highlight{true, meta.spine, meta.start, meta.end};
  if (following_) {
    if (view.covered) {
      followPending_ = true;  // the page turns once it is shown again
    } else {
      followTo(playing_, view, action);
    }
  } else {
    checkedSpine_ = checkedPage_ = -1;
    resumeIfShowing(view);
  }
  if (action.show == Action::Show::Keep) {
    action.repaintHighlight = action.repaintHighlight || hadHighlight || (highlight_.valid && touchesPage(meta, view));
  }
}

// ---------------------------------------------------------------------------
// Feeder

bool ReadAloudReader::enqueueSentence(const Utterance& sentence, const int page, const int endPage) {
  SpeechItem item;
  item.id = sentence.id;
  item.text = sentence.text.c_str();
  if (!READ_ALOUD.enqueue(item)) return false;
  Meta meta;
  meta.id = sentence.id;
  meta.spine = sentence.spine;
  meta.page = page;
  meta.endPage = std::max(page, endPage);
  meta.start = sentence.start;
  meta.end = sentence.end;
  remember(meta);
  return true;
}

bool ReadAloudReader::enqueueSilence(const int page) {
  SpeechItem item;
  item.id = nextId_;
  item.silenceMs = SILENT_PAGE_MS;
  if (!READ_ALOUD.enqueue(item)) return false;
  Meta meta;
  meta.id = nextId_++;
  meta.spine = cursorSpine_;
  meta.page = meta.endPage = page;
  meta.silence = true;
  remember(meta);
  return true;
}

ReadAloudReader::Feed ReadAloudReader::feedOnce(const Context& view, const int room) {
  waitPageCount_ = 0;
  if (cursorSpine_ >= epub_->getSpineItemsCount()) {
    endOfBook_ = true;
    return Feed::Wait;
  }
  if (!view.section || view.spine != cursorSpine_) {
    if (loggedWaitSpine_ != cursorSpine_) {
      loggedWaitSpine_ = cursorSpine_;
      LOG_INF("TTS", "Waiting: chapter %u is not on screen", static_cast<unsigned>(cursorSpine_));
    }
    return Feed::Wait;
  }
  loggedWaitSpine_ = -1;
  Section& section = *view.section;
  const bool complete = !section.isBuilding() && !section.isPartial();
  const int pageCount = section.pageCount;
  const auto usedUp = [&] {
    if (complete) return Feed::ChapterDone;
    waitPageCount_ = pageCount;
    return Feed::Wait;
  };
  if (pageCount <= 0 || cursorPage_ >= pageCount) return usedUp();

  words_.clear();
  wordPage_.clear();
  wordIndex_.clear();
  bool anyLeft = false;  // a spoken word not read yet, on the pages looked at
  int page = cursorPage_;
  int examined = 0;
  for (; page < pageCount && examined < MAX_FEED_PAGES; ++page, ++examined) {
    const auto loaded = section.loadPage(page);
    if (!loaded) {
      LOG_ERR("TTS", "Could not load chapter %u page %d", static_cast<unsigned>(cursorSpine_), page);
      if (++failedLoads_ >= MAX_FAILED_LOADS) {
        failedLoads_ = 0;
        LOG_ERR("TTS", "Skipping chapter %u page %d", static_cast<unsigned>(cursorSpine_), page);
        cursorPage_ = page + 1;
        cursorWord_ = 0;
      }
      return Feed::Failed;
    }
    failedLoads_ = 0;
    const size_t first = words_.size();
    collectPageWords(*loaded, words_);
    const size_t collected = words_.size() - first;
    bool spokenOnPage = false;
    for (size_t i = first; i < words_.size(); ++i) spokenOnPage = spokenOnPage || (words_[i].flags & SKIP) == 0;
    // Words before the cursor were read already: by count in this layout, by offset after a new one.
    size_t skip = 0;
    if (page == cursorPage_) {
      if (cursorByOffset_) {
        for (size_t i = first; i < words_.size(); ++i) {
          if (known(words_[i].end) && words_[i].end <= cursorOffset_) skip = i - first + 1;
        }
        cursorByOffset_ = false;
        cursorWord_ = skip;
      } else {
        skip = std::min(cursorWord_, collected);
      }
    }
    for (size_t k = 0; k < collected; ++k) {
      wordPage_.push_back(static_cast<uint16_t>(page));
      wordIndex_.push_back(static_cast<uint16_t>(k));
    }
    if (skip > 0) {
      words_.erase(words_.begin() + static_cast<std::ptrdiff_t>(first),
                   words_.begin() + static_cast<std::ptrdiff_t>(first + skip));
      wordPage_.erase(wordPage_.begin() + static_cast<std::ptrdiff_t>(first),
                      wordPage_.begin() + static_cast<std::ptrdiff_t>(first + skip));
      wordIndex_.erase(wordIndex_.begin() + static_cast<std::ptrdiff_t>(first),
                       wordIndex_.begin() + static_cast<std::ptrdiff_t>(first + skip));
    }
    bool leftOnPage = false;
    for (size_t i = first; i < words_.size(); ++i) leftOnPage = leftOnPage || (words_[i].flags & SKIP) == 0;

    if (!spokenOnPage && !anyLeft) {
      // A page with nothing to read (a picture, an empty page) and no sentence running onto it: a short silence
      // keeps the view moving with the speech.
      if (!enqueueSilence(page)) return Feed::Wait;
      cursorPage_ = page + 1;
      cursorWord_ = 0;
      return Feed::Queued;
    }
    anyLeft = anyLeft || leftOnPage;
    if (!anyLeft) continue;

    const bool chapterEnds = page + 1 >= pageCount && complete;
    const bool giveUpWaiting = examined + 1 >= MAX_FEED_PAGES;
    sentences_.clear();
    uint32_t id = nextId_;
    splitUtterances(words_.data(), words_.size(), chapterEnds || giveUpWaiting, MAX_CODEPOINTS, cursorSpine_, id,
                    sentences_);
    if (sentences_.empty()) continue;  // the sentence goes on over the page end

    size_t queued = 0;
    size_t firstWord = 0;
    while (queued < sentences_.size() && static_cast<int>(queued) < room) {
      const Utterance& sentence = sentences_[queued];
      while (firstWord < sentence.lastWord && (words_[firstWord].flags & SKIP)) ++firstWord;
      if (!enqueueSentence(sentence, wordPage_[firstWord], wordPage_[sentence.lastWord])) break;
      firstWord = sentence.lastWord + 1;
      ++queued;
    }
    if (queued == 0) return Feed::Wait;
    nextId_ += static_cast<uint32_t>(queued);
    const Utterance& last = sentences_[queued - 1];
    cursorPage_ = wordPage_[last.lastWord];
    cursorWord_ = static_cast<size_t>(wordIndex_[last.lastWord]) + 1;
    if (known(last.end)) cursorOffset_ = last.end;
    return Feed::Queued;
  }
  if (anyLeft) {  // a sentence runs past the pages built so far
    if (!complete && page >= pageCount) waitPageCount_ = pageCount;
    return Feed::Wait;
  }
  if (page < pageCount) {
    // Every page looked at was read already (or held nothing spoken): go on from the next one.
    cursorPage_ = page;
    cursorWord_ = 0;
    return Feed::Queued;
  }
  return usedUp();
}

// The cursor chapter is read to its end: go on in the next one. Following, the page goes to it once what was queued
// is read (the reader builds it); otherwise reading waits for the user there.
bool ReadAloudReader::advanceChapter(const Context& view, Action& action) {
  const int next = cursorSpine_ + 1;
  if (next >= epub_->getSpineItemsCount()) {
    endOfBook_ = true;
    return false;
  }
  if (view.spine != next) {
    if (!following_ || view.covered || READ_ALOUD.outstanding() > 0) return false;
    LOG_INF("TTS", "Chapter %d done: showing chapter %d", static_cast<int>(cursorSpine_), next);
    action.show = Action::Show::Spine;
    action.spine = static_cast<uint16_t>(next);
    action.page = 0;
    followSpine_ = next;
    followPage_ = -1;
  }
  cursorSpine_ = static_cast<uint16_t>(next);
  cursorPage_ = 0;
  cursorWord_ = 0;
  cursorOffset_ = UNKNOWN_OFFSET;
  cursorByOffset_ = false;
  layout_ = 0;  // taken from the chapter when it shows
  return true;
}

}  // namespace readaloud

#endif
