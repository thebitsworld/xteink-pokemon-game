#pragma once
// Metalio Plus: the two touch keys printed on the cover glass below the panel (left at raw X~200, right at ~300 on the
// owner's unit; InputManager::coverKeyMask). Each key runs the shortcut action chosen in Settings > Controls > Side
// buttons > Front keys, one for a tap and one for a hold (the power key's list of actions). Page actions go in as
// page-turner input, so every reader and list follows them: Previous page is Back outside a book.
// Every call does nothing on other readers.

namespace plus_front_keys {

// Once per main-loop frame, after the frame's remote input edges were cleared (bt::pump / remoteBeginFrame) and
// before the activities run. Skip it while the quick lock holds.
void tick();

}  // namespace plus_front_keys
