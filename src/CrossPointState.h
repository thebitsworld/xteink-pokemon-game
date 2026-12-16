#pragma once
#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>

#include "PendingOverlayResume.h"

class CrossPointState : public PersistableStore<CrossPointState> {
  mutable std::mutex _mutex;
  CrossPointState() = default;
  friend class PersistableStore<CrossPointState>;

 public:
  // Access the state mutex for protecting multi-field reads/writes from other cores.
  std::mutex& getMutex() const { return _mutex; }

  static constexpr uint8_t SLEEP_RECENT_COUNT = 16;
  static constexpr uint8_t BOOT_RECENT_COUNT = 16;

  std::string openEpubPath;
  std::string favoriteSleepImagePath;
  std::string preferredSleepFolderPath;
  std::string slideshowFolderPath;
  uint16_t recentSleepImages[SLEEP_RECENT_COUNT] = {};  // circular buffer of recent wallpaper indices
  uint8_t recentSleepPos = 0;                           // next write slot
  uint8_t recentSleepFill = 0;                          // valid entries (0..SLEEP_RECENT_COUNT)
  std::string favoriteBootImagePath;
  uint16_t recentBootImages[BOOT_RECENT_COUNT] = {};  // circular buffer of recent boot-screen indices
  uint8_t recentBootPos = 0;                          // next write slot
  uint8_t recentBootFill = 0;                         // valid entries (0..BOOT_RECENT_COUNT)
  uint8_t readerActivityLoadCount = 0;
  bool lastSleepFromReader = false;
  // The reader went to sleep in a Game Boy game (set by enterDeepSleep());
  // gameBoyResumePath is that ROM, whose state was saved to <rom>.resume, and
  // the next wake reopens it.
  bool lastSleepFromGameBoy = false;
  std::string gameBoyResumePath;
  bool showBootScreen = true;
  // One-shot marker set when a Quick Lock timeout puts the device to sleep.
  // The next boot uses it only to discard Quick Lock's temporary frontlight state.
  bool quickLockResumePending = false;
  // True only when Quick Lock turned an active frontlight off. It survives a
  // normal Quick Lock session so its matching unlock can restore the light.
  bool quickLockRestoreFrontlight = false;
  // Release notes revision the user has dismissed / last auto-tried a language pack update for (0 = never).
  uint16_t releaseNotesSeen = 0;
  uint16_t releaseNotesUpdateTried = 0;
  // xteink-pokemon (PLAN 178): the getting-started guide's step to show over Home (1-10), 255 = done. A new install
  // and a reader updating from before the guide (no key) both start at 1: everyone sees it once.
  uint8_t welcomeStep = 1;
  // xteink-pokemon (PLAN 183): the quote under Today's Carousel covers (its place in the set) and the day it was
  // picked (a day number, 0 = clock unknown).
  uint32_t quoteIndex = 0;
  uint32_t quoteDay = 0;
  PendingOverlayResume pendingOverlayResume{};

  void setPendingOverlayResume(PendingOverlayResume value);
  bool consumePendingOverlayResume(PendingOverlayResume& value);

  // Returns true if idx was shown within the last checkCount picks.
  // Walks backwards from the most recently written slot.
  bool isRecentSleep(uint16_t idx, uint8_t checkCount) const;

  void pushRecentSleep(uint16_t idx);
  void clearRecentSleepHistory();

  void pushRecentBoot(uint16_t idx);
  ~CrossPointState() = default;

  bool saveToFile() const;

  bool loadFromFile();
  static const char* getFilePath() { return "/.crosspoint/state.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);
  uint16_t pendingBookmarkSpine = UINT16_MAX;
  float pendingBookmarkProgress = -1.0f;
  uint16_t pendingBookmarkParagraphIndex = UINT16_MAX;
  uint16_t pendingClippingIndex = UINT16_MAX;

  // Set by background move task on failure; read and cleared by ActivityManager to show AlertActivity.
  // Title/body are written before the flag is set to ensure they are visible when flag is read.
  std::atomic<bool> hasPendingAlert{false};
  std::atomic<bool> pendingAlertGoHomeOnBack{false};
  char pendingAlertTitle[64] = {};
  char pendingAlertBody[256] = {};

 private:
  bool loadFromBinaryFile();
  // Last successfully written snapshot; guarded by storeMutex.
  mutable uint32_t lastSavedCrc = 0;
  mutable bool lastSavedCrcValid = false;
};

// Helper macro to access settings
#define APP_STATE CrossPointState::getInstance()
