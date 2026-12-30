#include "VoiceRecorderSmokeTest.h"

#if CROSSINK_VOICE_RECORDER && defined(SIMULATOR)

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <WavFile.h>

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "GfxRenderer.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/recorder/RecorderPower.h"
#include "activities/recorder/VoiceRecorderActivity.h"
#include "audio/RecorderAudio.h"
#include "platform/PlusAudio.h"

extern ActivityManager activityManager;
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;

// The voice recorder (PLAN 128) on a card that stalls at every flush (CROSSINK_SIM_REC_STALL_MS): a recording cut by a
// power loss is repaired, a new one has every sample, plays, pauses, is deleted, and leaving the screen saves.
struct VoiceRecorderSmokeTest {
  static constexpr const char* CUT = "/recordings/2026-01-02 03-04.wav";
  static inline int step = 0;
  static inline unsigned long since = 0;
  static inline bool pressing = false;
  static inline std::string made;
  static inline uint32_t heldAt = 0;

  static void require(const bool ok, const char* message) {
    if (ok) return;
    LOG_ERR("SMOKE", "Voice recorder, step %d: %s", step, message);
    std::_Exit(2);
  }
  static void next() {
    ++step;
    since = millis();
  }

  static void writeCutRecording() {
    Storage.ensureDirectoryExists(voicerec::RECORDINGS_DIR);
    HalFile file = Storage.open(CUT, O_RDWR | O_CREAT);
    uint8_t header[voicerec::WAV_HEADER_BYTES];
    voicerec::buildWavHeader(header, 0);
    const std::vector<uint8_t> sound(2 * voicerec::WAV_BYTES_PER_SECOND, 7);
    require(file && file.write(header, sizeof(header)) == sizeof(header) &&
                file.write(sound.data(), sound.size()) == sound.size(),
            "could not write the cut recording");
    file.close();
  }

  // The file is one unbroken stretch of what the simulated microphone hears, from its first sample.
  static uint32_t checkSound(const std::string& path) {
    const voicerec::WavInfo info = voicerec::openRecording(path);
    require(info.playable && !info.needsRepair, "the recording's header is wrong");
    HalFile file = Storage.open(path.c_str());
    require(file && file.fileSize64() == info.dataBytes + voicerec::WAV_HEADER_BYTES, "the file's size is wrong");
    std::vector<int16_t> sound(info.dataBytes / 2);
    require(file.seek(info.dataOffset) && file.read(sound.data(), info.dataBytes) == static_cast<int>(info.dataBytes),
            "could not read the recording");
    for (size_t i = 0; i < sound.size(); ++i) {
      const double t = static_cast<double>(i) / voicerec::WAV_RATE;
      const double wanted = 9000 * (0.55 + 0.45 * std::sin(t * 2.1)) * std::sin(t * 2 * M_PI * 440);
      require(std::abs(sound[i] - wanted) < 2, "samples are missing or doubled");
    }
    return info.lengthMs();
  }

  static bool tap(const Rect& r) {
    const int x = r.x + r.width / 2, y = r.y + r.height / 2;
    if (!pressing) {
      mappedInputManager.simulatorInjectTouchDown(x, y);
      pressing = true;
      return false;
    }
    mappedInputManager.simulatorInjectTouchRelease(x, y);
    pressing = false;
    return true;
  }
  static bool press(const MappedInputManager::Button button) {
    if (!pressing) {
      mappedInputManager.simulatorInjectPress(button);
      pressing = true;
      return false;
    }
    mappedInputManager.simulatorInjectRelease(button);
    pressing = false;
    return true;
  }

  static bool tick() {
    if (!std::getenv("CROSSINK_SIMULATOR_SMOKE_VOICE_RECORDER")) return false;
    auto& recorder = voicerec::VoiceRecorder::instance();
    auto& player = voicerec::RecordingPlayer::instance();
    const unsigned long waited = millis() - since;
    require(step == 0 || waited < 30000, "nothing happened for 30 s");
    if (step == 0) {
      SETTINGS.clockDateHasBeenSynced = true;
      SETTINGS.plusSpeakerVolume = 50;
      writeCutRecording();
      activityManager.pushActivity(makeUniqueNoThrow<VoiceRecorderActivity>(renderer, mappedInputManager));
      next();
      return true;
    }
    if (step == 20) {  // Home is up
      if (!activityManager.isHomeActivity()) return true;
      require(!recorder.active(), "leaving the screen did not stop the recording");
      HalFile dir = Storage.open(voicerec::RECORDINGS_DIR);
      int files = 0;
      while (HalFile file = dir.openNextFile()) ++files;
      require(files == 2, "leaving the screen did not save the recording");
      LOG_INF("SMOKE", "Simulator smoke test passed: voice recorder");
      std::_Exit(0);
    }
    if (step == 13) {  // the delete question: Cancel is chosen first
      if (!activityManager.isCurrentActivityNamed("Confirmation") || waited < 400) return true;
      if (press(MappedInputManager::Button::Down)) next();
      return true;
    }
    if (step == 14) {
      if (waited > 200 && press(MappedInputManager::Button::Confirm)) next();
      return true;
    }
    if (!activityManager.isCurrentActivityNamed("VoiceRecorder")) return true;
    auto& screen = *static_cast<VoiceRecorderActivity*>(activityManager.simulatorCurrentActivity());
    if (waited < 300) return true;  // drawn
    using Control = VoiceRecorderActivity::Control;
    switch (step) {
      case 1: {
        require(screen.rows.size() == 1 && screen.rows[0].read && screen.rows[0].ms == 2000,
                "the cut recording does not show its 2 s");
        require(!voicerec::openRecording(CUT).needsRepair, "the cut recording was not repaired");
        next();
        break;
      }
      case 2:
        if (tap(screen.mainButton)) next();
        break;
      case 3:
        if (recorder.elapsedMs() < 11000) break;  // two flushes, each with a stall
        require(voicerec::keepsAwake() && activityManager.blocksGlobalInput(), "the reader may sleep or leave");
        require(voicerec::stopByPower(), "Power does not stop it");
        next();
        break;
      case 4:
        if (recorder.active() || screen.rows.size() != 2) break;
        require(!voicerec::stopByPower() && !voicerec::keepsAwake(), "still busy after the save");
        made = VoiceRecorderActivity::pathOf(screen.rows[0]);
        require(made != CUT, "the new recording is not the first");
        require(recorder.lostMs() == 0, "sound was lost while the card stalled");
        require(checkSound(made) >= 11000, "the recording is too short");
        next();
        break;
      case 5: {
        const Rect row{screen.header.x, screen.header.y + screen.header.height + 4, 200, 20};
        if (tap(row)) next();
        break;
      }
      case 6:
        require(screen.open == 0 && player.lengthMs() >= 11000, "the recording's page did not open");
        if (tap(screen.controls[Control::PlayPause])) next();
        break;
      case 7:
        if (player.positionMs() < 1500) break;
        require(player.state() == voicerec::PlayState::Playing, "it does not play");
        if (tap(screen.controls[Control::PlayPause])) next();
        break;
      case 8:
        require(player.state() == voicerec::PlayState::Paused, "it did not pause");
        if (heldAt == 0) heldAt = player.positionMs();
        if (waited < 1000) break;
        require(player.positionMs() == heldAt && heldAt < 4000, "a paused recording moved");
        if (tap(screen.controls[Control::Forward10])) next();
        break;
      case 9:
        require(player.positionMs() == std::min(heldAt + 10000, player.lengthMs()), "10 s forward went elsewhere");
        if (tap(screen.controls[Control::PlayPause])) next();
        break;
      case 10:
        if (player.state() != voicerec::PlayState::Stopped) break;  // played to its end
        require(player.positionMs() == 0 && !plusaudio::isOpen(), "the end did not rewind or close the speaker");
        next();
        break;
      case 11:
        if (tap(screen.controls[Control::Delete])) step = 13, since = millis();
        break;
      case 15:
        require(screen.open < 0 && screen.rows.size() == 1 && !Storage.exists(made.c_str()), "it was not deleted");
        next();
        break;
      case 16:
        if (tap(screen.mainButton)) next();
        break;
      case 17:
        if (recorder.elapsedMs() < 1000) break;
        next();
        step = 20;
        activityManager.goHome();
        break;
      default:
        break;
    }
    return true;
  }
};

bool tickVoiceRecorderSmokeTest() { return VoiceRecorderSmokeTest::tick(); }

#elif defined(SIMULATOR)
bool tickVoiceRecorderSmokeTest() { return false; }
#endif
