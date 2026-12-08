#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace freeink {

// Logical keys for known non-keyboard reports. Apps choose their actions; raw
// report identities stay unchanged so saved per-button bindings remain valid.
enum class RemoteKey : uint8_t { Right = 0, Left = 1, PageDown = 2, PageUp = 3, Count = 4 };

struct RemoteButtonBinding {
  uint32_t code;  // RawButtonEvent::code()
  RemoteKey key;
  bool anyReport = false;
};

struct RemoteButtonProfile {
  const char* namePrefix;
  uint8_t count;
  RemoteButtonBinding buttons[4];
};

inline constexpr RemoteButtonProfile kRemoteButtonProfiles[] = {
    // xteink-pokemon: Metalio page turners, codes from the Metalio E-INK4 Plus vendor firmware
    // (github.com/CloudZao/Metalio-E-INK4-Plus main/boards/common/bluetooth/free2_buttons.h,
    // free3r_buttons.h, smart1e_buttons.h and docs/ble-pager.md, 2026-11-27). Listed before
    // "Free3": the first matching prefix wins. HBTR002-X / HBTR003-X send swipes (report 2,
    // direction from the X coordinates) that a fixed code cannot name; JX-11 has no codes there.
    // Free 2 / Free2-R: report 1 one byte 01 = previous, 02 = next; reports 3 and 4 the same
    // value in byte 0 of three.
    {"Free 2", 2, {{0x000001, RemoteKey::Left, true}, {0x000002, RemoteKey::Right, true}}},
    {"Free2", 2, {{0x000001, RemoteKey::Left, true}, {0x000002, RemoteKey::Right, true}}},
    // Free3-R: report 3, 02 00 00 = previous, 01 00 00 = next. Its third button keeps the
    // "Free3" entry's tap/hold (the vendor uses 08 00 00, the hold, as standby).
    {"Free3-R", 4, {{0x030002, RemoteKey::Left}, {0x030001, RemoteKey::Right},
                    {0x000102, RemoteKey::PageDown, true}, {0x000008, RemoteKey::PageUp, true}}},
    // Smart 1-E: report 1 one byte, 01 = previous, 02 = next (06 = standby, left to learning).
    {"Smart 1-E", 2, {{0x010001, RemoteKey::Left}, {0x010002, RemoteKey::Right}}},
    // Free3's third button reports byte 1 on tap, byte 0 on hold. Its page
    // buttons keep using the generic HID decode. Report IDs vary by model.
    {"Free3", 2, {{0x000102, RemoteKey::PageDown, true}, {0x000008, RemoteKey::PageUp, true}}},
    // BOOX Keypage has two observed code sets, both on report 3.
    {"BOOX Keypage", 4, {{0x030002, RemoteKey::Right}, {0x030001, RemoteKey::Left},
                         {0x030004, RemoteKey::Right}, {0x030008, RemoteKey::Left}}},
};

// Index into kRemoteButtonProfiles, or -1 when generic HID decoding applies.
inline int remoteButtonProfileIndex(const char* name) {
  if (name == nullptr) return -1;
  for (size_t i = 0; i < sizeof(kRemoteButtonProfiles) / sizeof(kRemoteButtonProfiles[0]); ++i) {
    const char* prefix = kRemoteButtonProfiles[i].namePrefix;
    if (strncmp(name, prefix, strlen(prefix)) == 0) return static_cast<int>(i);
  }
  return -1;
}

}  // namespace freeink
