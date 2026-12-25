#include <HalStorage.h>
#include <VanQuyenGame.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "vanquyen/VanQuyenSaveTransfer.h"
#include "vanquyen/VanQuyenService.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                                \
  do {                                                                                  \
    if (!(condition)) {                                                                 \
      std::fprintf(stderr, "%s:%d check failed: %s\n", __FILE__, __LINE__, #condition); \
      ++failures;                                                                       \
    }                                                                                   \
  } while (false)

namespace st = vanquyen::save_transfer;
using Bytes = std::vector<uint8_t>;
using st::ApplyResult;
using st::ReadResult;

constexpr uint32_t OLD_MINUTES = 5000;
constexpr uint32_t OLD_BAK_MINUTES = 4990;
constexpr uint32_t NEW_MINUTES = 120;

Bytes save(const uint32_t minutes) {
  vanquyen::State state{};
  state.lifetimeMinutes = minutes;
  state.linhKhi = minutes * 10;
  uint8_t bytes[vanquyen::SAVE_BYTES];
  vanquyen::encodeState(state, bytes);
  return Bytes(bytes, bytes + sizeof(bytes));
}

void put(const char* path, const Bytes& bytes) {
  HalFile file = Storage.open(path, O_WRONLY | O_CREAT | O_TRUNC);
  file.write(bytes.data(), bytes.size());
  file.close();
}

Bytes get(const char* path) {
  HalFile file = Storage.open(path, O_RDONLY);
  if (!file) return {};
  Bytes bytes(static_cast<size_t>(file.fileSize64()));
  file.read(bytes.data(), bytes.size());
  file.close();
  return bytes;
}

// What the game shows after a restart: the minutes of its save, 0 for a new game, -1 for an error.
int64_t minutesAfterRestart() {
  vanquyen::VanQuyenService service;
  const auto state = std::make_unique<vanquyen::State>();
  const auto status = service.load(*state);
  if (status == vanquyen::LoadStatus::Error) return -1;
  return status == vanquyen::LoadStatus::Fresh ? 0 : state->lifetimeMinutes;
}

void putReceiver(const bool withGame) {
  Storage.clear();
  if (!withGame) return;
  put(st::SAVE_PATH, save(OLD_MINUTES));
  put(st::SAVE_BAK, save(OLD_BAK_MINUTES));
  // Of an older transfer.
  put(st::BACKUP_PATH, save(1));
  put(st::BACKUP_BAK, save(2));
}

void checkInstalled(const bool hadGame) {
  CHECK(get(st::SAVE_PATH) == save(NEW_MINUTES));
  CHECK(!Storage.exists(st::SAVE_BAK));
  CHECK(!Storage.exists(st::READY_PATH));
  CHECK(!Storage.exists(st::STAGING_PATH));
  CHECK(get(st::BACKUP_PATH) == (hadGame ? save(OLD_MINUTES) : Bytes{}));
  CHECK(get(st::BACKUP_BAK) == (hadGame ? save(OLD_BAK_MINUTES) : Bytes{}));
}

void aReceivedSaveReplacesTheGameAndKeepsABackup() {
  for (const bool hadGame : {true, false}) {
    putReceiver(hadGame);
    CHECK(st::hasLocalSave() == hadGame);
    CHECK(st::applyPending() == ApplyResult::Nothing);
    put(st::STAGING_PATH, save(NEW_MINUTES));
    CHECK(st::verifyStaged() == ReadResult::Ok);
    CHECK(st::commitStaged());
    // The game itself is not touched before the install.
    CHECK(get(st::SAVE_PATH) == (hadGame ? save(OLD_MINUTES) : Bytes{}));
    CHECK(st::applyPending() == ApplyResult::Installed);
    checkInstalled(hadGame);
    CHECK(st::applyPending() == ApplyResult::Nothing);
    CHECK(minutesAfterRestart() == NEW_MINUTES);
  }
}

void badAndNewerSavesAreRefused() {
  putReceiver(true);
  CHECK(st::verifyStaged() == ReadResult::Missing);
  Bytes flipped = save(NEW_MINUTES);
  flipped[40] ^= 1U;
  put(st::STAGING_PATH, flipped);
  CHECK(st::verifyStaged() == ReadResult::Corrupt);
  Bytes cut = save(NEW_MINUTES);
  cut.pop_back();
  put(st::STAGING_PATH, cut);
  CHECK(st::verifyStaged() == ReadResult::Corrupt);
  put(st::STAGING_PATH, Bytes{});
  CHECK(st::verifyStaged() == ReadResult::Corrupt);
  put(st::STAGING_PATH, Bytes{'n', 'o'});
  CHECK(st::verifyStaged() == ReadResult::Corrupt);
  // A later version is longer; its header is all this firmware can read.
  Bytes newer = save(NEW_MINUTES);
  newer[4] = static_cast<uint8_t>(vanquyen::SAVE_VERSION + 1);
  newer.resize(newer.size() + 30);
  put(st::STAGING_PATH, newer);
  CHECK(st::verifyStaged() == ReadResult::NewerVersion);
  Storage.setFailRead(true);
  CHECK(st::verifyStaged() == ReadResult::Error);
  Storage.setFailRead(false);
  st::discardStaged();
  CHECK(!Storage.exists(st::STAGING_PATH));
  CHECK(minutesAfterRestart() == OLD_MINUTES);
}

// The power goes at every single change to the card, from the received file to
// the end of the install; then the reader starts again.
void aPowerCutAnywhereLeavesTheOldOrTheNewGame() {
  for (const bool hadGame : {true, false}) {
    size_t steps = 0;
    for (size_t cut = 0;; ++cut) {
      putReceiver(hadGame);
      Storage.setPowerCut(cut);
      put(st::STAGING_PATH, save(NEW_MINUTES));
      const bool committed = st::verifyStaged() == ReadResult::Ok && st::commitStaged();
      const bool finished = committed && st::applyPending() == ApplyResult::Installed;
      Storage.clearPowerCut();
      const int64_t minutes = minutesAfterRestart();
      if (committed) {
        // The sender may have heard "OK" and moved its own away.
        CHECK(minutes == NEW_MINUTES);
        checkInstalled(hadGame);
      } else {
        CHECK(minutes == (hadGame ? OLD_MINUTES : 0));
        CHECK(get(st::SAVE_BAK) == (hadGame ? save(OLD_BAK_MINUTES) : Bytes{}));
      }
      if (finished) {
        steps = cut;
        break;
      }
    }
    CHECK(steps >= (hadGame ? 8U : 4U));
  }
}

// The same with a second cut while the next start finishes the install.
void aSecondPowerCutIsNoWorse() {
  for (size_t first = 0; first < 12; ++first) {
    for (size_t second = 0; second < 8; ++second) {
      putReceiver(true);
      put(st::STAGING_PATH, save(NEW_MINUTES));
      CHECK(st::commitStaged());
      Storage.setPowerCut(first);
      st::applyPending();
      Storage.setPowerCut(second);
      const int64_t between = minutesAfterRestart();
      CHECK(between == NEW_MINUTES || between == -1);  // never the old game, never a new one
      Storage.clearPowerCut();
      CHECK(minutesAfterRestart() == NEW_MINUTES);
      checkInstalled(true);
    }
  }
}

void aCommittedFileThatWentBadGivesTheOldGameBack() {
  for (size_t cut = 0; cut < 4; ++cut) {
    putReceiver(true);
    put(st::STAGING_PATH, save(NEW_MINUTES));
    CHECK(st::commitStaged());
    Storage.setPowerCut(cut);
    st::applyPending();
    Storage.clearPowerCut();
    if (!Storage.exists(st::READY_PATH)) break;
    Storage.setByte(st::READY_PATH, 50, 0xEE);
    CHECK(st::applyPending() == ApplyResult::Restored);
    CHECK(!Storage.exists(st::READY_PATH));
    CHECK(get(st::SAVE_BAK) == save(OLD_BAK_MINUTES));
    CHECK(minutesAfterRestart() == OLD_MINUTES);
  }
}

void anUnfinishedInstallBlocksWhatWouldLoseIt() {
  putReceiver(true);
  put(st::STAGING_PATH, save(NEW_MINUTES));
  CHECK(st::commitStaged());
  put(st::STAGING_PATH, save(7));
  CHECK(!st::commitStaged());
  CHECK(!st::moveLocalSaveToBackup());
  Storage.setFailRename(true);
  CHECK(st::applyPending() == ApplyResult::Pending);
  CHECK(minutesAfterRestart() == -1);
  Storage.setFailRename(false);
  CHECK(minutesAfterRestart() == NEW_MINUTES);
}

// Received, committed, then the reader went back to older firmware: the save waits untouched for the update.
void aPendingSaveFromNewerFirmwareIsToldApart() {
  putReceiver(true);
  CHECK(!st::pendingNeedsNewerFirmware());
  Bytes newer = save(NEW_MINUTES);
  newer[4] = static_cast<uint8_t>(vanquyen::SAVE_VERSION + 1);
  newer.resize(newer.size() + 30);
  put(st::READY_PATH, newer);
  CHECK(st::applyPending() == ApplyResult::Pending);
  CHECK(st::pendingNeedsNewerFirmware());
  CHECK(Storage.exists(st::READY_PATH) && Storage.exists(st::SAVE_PATH));
  put(st::STAGING_PATH, save(7));
  CHECK(!st::commitStaged());
  // A card error is something else: there a restart may help.
  Storage.setFailRead(true);
  CHECK(!st::pendingNeedsNewerFirmware());
  Storage.setFailRead(false);
}

// Move on the sender: the whole game or none of it, never only the older .bak.
void movingTheGameAwayIsAllOrNothing() {
  bool finished = false;
  for (size_t cut = 0; !finished; ++cut) {
    putReceiver(true);
    Storage.setPowerCut(cut);
    finished = st::moveLocalSaveToBackup();
    Storage.clearPowerCut();
    CHECK(minutesAfterRestart() == (finished ? 0 : OLD_MINUTES));
  }
  CHECK(!st::hasLocalSave());
  CHECK(get(st::BACKUP_PATH) == save(OLD_MINUTES));
  CHECK(get(st::BACKUP_BAK) == save(OLD_BAK_MINUTES));
}

// The game keeps its state in RAM and saves on the way out of a book.
void theOldStateInRamIsNeverWrittenOverTheReceivedSave() {
  putReceiver(true);
  vanquyen::VanQuyenService service;
  const auto state = std::make_unique<vanquyen::State>();
  CHECK(service.load(*state) == vanquyen::LoadStatus::Ok && state->lifetimeMinutes == OLD_MINUTES);
  put(st::STAGING_PATH, save(NEW_MINUTES));
  CHECK(st::commitStaged());
  service.forgetSave();
  // Credited before the install step ran: it goes on top of the new game.
  CHECK(service.creditMinutes(3, 10));
  CHECK(minutesAfterRestart() == NEW_MINUTES + 3);
  CHECK(get(st::BACKUP_PATH) == save(OLD_MINUTES));

  // An install that cannot finish: nothing at all is written.
  putReceiver(true);
  CHECK(service.load(*state) == vanquyen::LoadStatus::Ok);
  service.forgetSave();
  put(st::STAGING_PATH, save(NEW_MINUTES));
  CHECK(st::commitStaged());
  Storage.setFailRename(true);
  CHECK(!service.creditMinutes(3, 10));
  Storage.setFailRename(false);
  CHECK(minutesAfterRestart() == NEW_MINUTES);

  // Moved away: a new game, not the old one again.
  putReceiver(true);
  service.forgetSave();
  CHECK(service.load(*state) == vanquyen::LoadStatus::Ok);
  CHECK(st::moveLocalSaveToBackup());
  service.forgetSave();
  CHECK(service.load(*state) == vanquyen::LoadStatus::Fresh && state->lifetimeMinutes == 0);
}

}  // namespace

int main() {
  aReceivedSaveReplacesTheGameAndKeepsABackup();
  badAndNewerSavesAreRefused();
  aPowerCutAnywhereLeavesTheOldOrTheNewGame();
  aSecondPowerCutIsNoWorse();
  aCommittedFileThatWentBadGivesTheOldGameBack();
  anUnfinishedInstallBlocksWhatWouldLoseIt();
  aPendingSaveFromNewerFirmwareIsToldApart();
  movingTheGameAwayIsAllOrNothing();
  theOldStateInRamIsNeverWrittenOverTheReceivedSave();
  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  return 0;
}
