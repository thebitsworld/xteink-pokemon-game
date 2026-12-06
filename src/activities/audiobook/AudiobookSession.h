#pragma once

// The open audiobook (xteink-pokemon, CROSSINK_AUDIOBOOK): one book at a time, kept open across screens so it plays on
// while the listener browses, reads or changes settings. Owns the engine (src/audio/AudiobookEngine.h), the reading
// stats credit, the sleep timer and the saved place; the player screen and the lock screen are only views of it.
//
// The main loop calls tick() every pass: the engine's housekeeping, the credit, the sleep timer, and the saves (on
// pause or end, on a chapter change, every 30 s while playing). A book paused for a minute gives back the speaker and
// its decode task; play() starts them again from the saved place. Read aloud and the AI take the speaker with
// releaseSpeaker(), which pauses the book first. Sleep closes it (stopForSleep()).

#if CROSSINK_AUDIOBOOK

#include <AudiobookProgress.h>
#include <Id3Tags.h>

#include <cstdint>
#include <string>
#include <vector>

#include "activities/audiobook/AudiobookReadingCredit.h"
#include "audio/AudiobookEngine.h"

namespace audiobook {

class Session {
 public:
  static Session& instance();

  // Opens the book in `folderPath` (its folder name `folder`) paused at its saved place; the book already open stays
  // as it is. Another open book is saved and closed first.
  void open(const std::string& folder, const std::string& folderPath);
  void close();
  bool isOpen() const { return open_; }

  const std::string& folder() const { return folder_; }
  const std::string& folderPath() const { return folderPath_; }
  const std::string& title() const { return title_; }
  const std::string& author() const { return author_; }
  const std::string& firstChapterPath() const { return firstChapterPath_; }
  uint16_t chapterCount() const { return static_cast<uint16_t>(files_.size()); }
  // The chapter's title tag, else its file name; read from the card the first time (main loop).
  const std::string& chapterTitle(uint16_t index);
  // The title to show at `ms` into chapter file `index`: the file's own chapter (ID3 CHAP) playing there when it has
  // titled ones, else chapterTitle(). Main loop only (reads the card once per file).
  const std::string& chapterTitleAt(uint16_t index, uint32_t ms);
  // Which CHAP chapter of file `index` plays at `ms` (-1 when the file has none): screens redraw when it moves.
  int markAt(uint16_t index, uint32_t ms);

  // --- playback
  void play();
  void pause();
  void togglePlay();
  void skip(int seconds);
  void changeChapter(int delta);
  void cycleSpeed();
  void cycleSleepTimer();
  void stepVolume(int steps);

  // --- state for the screens
  EngineState state() const;
  EngineError error() const { return engineReady_ ? engine_.error() : EngineError::None; }
  bool playing() const;
  // Playing or opening the speaker: keeps the reader awake.
  bool keepsAwake() const;
  uint16_t chapter() const;
  uint32_t positionMs() const;
  uint32_t chapterLengthMs() const;
  uint8_t speedIndex() const { return speedIndex_; }
  SleepTimer sleepTimer() const { return sleepTimer_; }
  // Minutes left on a timed sleep timer, rounded up.
  uint32_t sleepMinutesLeft() const;
  bool timerStopped() const { return timerStopped_; }
  uint8_t bookPercent() const;
  // Moves when the state, the chapter or a setting changes (not with the clock): screens redraw on it.
  uint32_t revision() const { return revision_; }

  // --- the main loop and the rest of the firmware
  void tick();
  // Read aloud or the AI want the speaker: pause, save, give the speaker and the task back.
  void releaseSpeaker();
  // Before deep sleep: save and stop everything.
  void stopForSleep();

 private:
  Session() = default;
  void saveProgress();
  void ensureEngine();
  void releaseEngine();
  void bump() { ++revision_; }
  // The CHAP chapters inside file `index` (read once per file; the last file's list is kept).
  const std::vector<Id3Chapter>& marks(uint16_t index);

  bool open_ = false;
  std::string folder_;
  std::string folderPath_;
  std::string title_;
  std::string author_;
  std::string firstChapterPath_;
  std::vector<std::string> files_;
  std::vector<std::string> titles_;  // "" until read
  std::vector<bool> titleRead_;
  std::vector<Id3Chapter> marks_;
  uint16_t marksFor_ = UINT16_MAX;

  AudiobookEngine engine_;
  bool engineReady_ = false;
  AudiobookReadingCredit credit_;
  // The place while the engine is not running (and the start place for ensureEngine()).
  uint16_t chapter_ = 0;
  uint32_t positionMs_ = 0;
  uint64_t positionByte_ = 0;
  uint32_t chapterMs_ = 0;
  bool finished_ = false;

  uint8_t speedIndex_ = NORMAL_SPEED_INDEX;
  SleepTimer sleepTimer_ = SleepTimer::Off;
  unsigned long sleepDeadlineMs_ = 0;
  bool timerStopped_ = false;

  bool wasPlaying_ = false;
  uint16_t savedChapter_ = 0;
  unsigned long lastSaveMs_ = 0;
  unsigned long pausedSinceMs_ = 0;
  EngineState seenState_ = EngineState::Idle;
  uint32_t revision_ = 0;
};

inline Session& session() { return Session::instance(); }

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
