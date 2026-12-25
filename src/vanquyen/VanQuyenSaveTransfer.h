#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <VanQuyenGame.h>

#include <cstddef>
#include <cstdint>

namespace vanquyen {

// SD-card side of moving the Vạn Quyển save between two readers (the radio
// side is NearbySyncActivity). The save is one self-checked file, so its
// journal is shorter than the Pokemon one (PokemonSaveTransfer.h):
//
//   1. the received save is written to  vanquyen-transfer.part
//   2. verifyStaged(): version, size and CRC, by decodeState()
//   3. commitStaged(): clears the previous backup, renames
//      .part -> vanquyen-transfer.ready  (the commit point: from here on the
//      new save WILL be installed, at the latest the next time the game loads)
//   4. applyPending(): moves the current .bak and .bin into
//      vanquyen-backup/, then renames .ready -> vanquyen.bin
//
// Step 4 can be cut anywhere and run again. VanQuyenService runs it before it
// reads the save, so the game never sees the state between two steps.
namespace save_transfer {

constexpr const char* SAVE_PATH = "/.crosspoint/vanquyen.bin";
constexpr const char* SAVE_BAK = "/.crosspoint/vanquyen.bak";
constexpr const char* STAGING_PATH = "/.crosspoint/vanquyen-transfer.part";
constexpr const char* READY_PATH = "/.crosspoint/vanquyen-transfer.ready";
constexpr const char* BACKUP_DIRECTORY = "/.crosspoint/vanquyen-backup";
constexpr const char* BACKUP_PATH = "/.crosspoint/vanquyen-backup/vanquyen.bin";
constexpr const char* BACKUP_BAK = "/.crosspoint/vanquyen-backup/vanquyen.bak";

enum class ReadResult : uint8_t {
  Ok,
  Missing,
  Corrupt,       // the bytes are not a save this or an older firmware wrote whole
  NewerVersion,  // written by newer firmware
  Error,         // the card or the memory failed: nothing is known about the file
};

// Reads and checks a save file (every version decodeState() knows). The
// State is large: keep `out` off the loop task's stack.
ReadResult readSaveFile(const char* path, State& out);

// True when this reader has a save, readable or not.
bool hasLocalSave();

// Step 2: checks STAGING_PATH.
ReadResult verifyStaged();
// Step 3. Only call after verifyStaged() returned Ok. False while an earlier
// transfer still waits for step 4.
bool commitStaged();
void discardStaged();

enum class ApplyResult : uint8_t {
  Nothing,    // no transfer waits
  Installed,  // the received save is in place
  Restored,   // the committed file went bad on the card: the old save is back
  Pending,    // could not finish; try again later, and do not touch the save
};
// Step 4.
ApplyResult applyPending();
// True when what waits for step 4 was written by newer firmware (this reader went back to an older one in between):
// a restart does not help, only an update does.
bool pendingNeedsNewerFirmware();

// The sender's "move" option: puts its own save into BACKUP_DIRECTORY and
// leaves the reader without one. The .bak goes first, so a cut leaves the
// whole game or none of it, never a .bak that brings an older one back.
bool moveLocalSaveToBackup();

}  // namespace save_transfer
}  // namespace vanquyen

#endif
