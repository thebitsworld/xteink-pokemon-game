#pragma once

#if CROSSINK_VOICE_RECORDER

#include <RecordingNames.h>

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "audio/RecordingPlayer.h"
#include "audio/VoiceRecorder.h"
#include "components/TouchActionButtons.h"  // Rect

// Apps > Voice recorder (xteink-pokemon, Metalio Plus, PLAN 128): the recordings in /recordings, newest first, with
// their length, and a Record button; the recording screen (time, sound level, Stop); a recording's page (play, pause,
// stop, 10 s back and forward, a tap on the bar, volume, sound output, rename, delete).
//
// Recording starts by a tap on Record only and always shows: while it runs nothing opens over this screen but a
// reminder (which says so), and leaving the screen stops and saves it.
class VoiceRecorderActivity final : public Activity {
 public:
  VoiceRecorderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  // The AI key, the panels, gestures and Home wait until the recording is saved.
  bool blocksGlobalInput() const override { return voicerec::VoiceRecorder::instance().active(); }

 private:
  friend struct VoiceRecorderSmokeTest;

  struct Row {
    voicerec::RecordingEntry entry;
    bool read = false;  // the header was read (this page's rows, before they are drawn)
    bool playable = false;
    uint32_t ms = 0;
  };
  enum Control : int { Back10, PlayPause, Stop, Forward10, VolumeDown, VolumeUp, Output, Rename, Delete, CONTROL_COUNT };

  std::vector<Row> rows;
  int page = 0;
  int open = -1;  // the recording whose page shows, -1 the list
  std::string notice;

  // What was drawn, for deciding when to draw again.
  unsigned long lastDrawMs = 0;
  uint32_t drawnSecond = UINT32_MAX;
  voicerec::RecorderState drawnRecorder = voicerec::RecorderState::Idle;
  voicerec::PlayState drawnPlayer = voicerec::PlayState::Stopped;
  unsigned long recordingSinceMs = 0;  // a second tap on Record must not stop it at once,
  unsigned long recordingEndedMs = 0;  // nor one on Stop start the next
  std::string highestNumbered;         // the file with the highest number, listed or not

  Rect header;
  Rect mainButton;  // Record, or Stop
  Rect timeRect;
  Rect bar;
  Rect controls[CONTROL_COUNT];

  static std::string pathOf(const Row& row);
  std::string titleOf(const Row& row) const;
  int perPage() const;
  int pageCount() const;
  void setNotice(std::string text);
  void reload();
  void readPage();  // lengths of the rows about to be drawn; a cut recording is repaired here
  void showPage(int next);
  void startRecording();
  void finishRecording();
  void openRow(int index);
  void closeRow();
  void activate(int control);
  void renameOpen();
  bool renameFile(const std::string& from, const std::string& to);
  void deleteOpen();

  void loopRecording();
  void loopList();
  void loopPlayer();
  void renderRecording(int x, int y, int w);
  void renderList(int x, int y, int w);
  void renderPlayer(int x, int y, int w);
  void drawMainButton(const char* label, bool stop);
};

#endif  // CROSSINK_VOICE_RECORDER
