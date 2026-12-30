#pragma once
// Text typed on a Bluetooth keyboard (PLAN 256): turns the keyboard's reports into the edits the text entry screen
// makes, and keeps every key away from the other screens.
//
// The main loop says each frame whether a text entry is on screen and unlocked (setOpen()); bt::pump() hands over the
// reports and asks swallows() before it lets a key act as a button. KeyboardEntryActivity takes the typed keys.
//
// Remotes and gamepads often call themselves keyboards, and they must go on steering the on-screen keyboard. So a link
// is a keyboard only once it sent, in a text entry, a character that is no button (KeyRole), or one with Shift held; and
// never once it used a learned button. Letters that are buttons by default (W, A, S, D...) steer until then; those typed
// right before the character that decides are put in front of it. bt::pump() remembers a device that proved to be one.
//
// US layout. No I/O, no allocation, no logging (these are passwords); main task only; host-testable.

#include <cstdint>

namespace typing {

enum class Edit : uint8_t { Char, Enter, Escape, Backspace, Delete, Left, Right, Home, End };

struct Key {
  Edit edit = Edit::Char;
  char ch = 0;  // Edit::Char only: printable ASCII
};

// What a key is to the controller: a button by default, a button the user taught (or a known remote's), or neither.
enum class KeyRole : uint8_t { Free, Default, Learned };

// The keys held: a HID keyboard report without its report id.
struct Report {
  uint8_t mods = 0;
  uint8_t keys[6] = {};
};

// What a HID keyboard usage types with these modifiers. False for keys that do nothing in a text entry; characters with
// Ctrl, Alt or GUI held are shortcuts and type nothing.
bool translate(uint8_t usage, uint8_t mods, bool capsLock, Key& out);

class Session {
 public:
  static constexpr uint32_t REPEAT_DELAY_MS = 500;
  static constexpr uint32_t REPEAT_INTERVAL_MS = 60;
  // A keyboard that never says a key came up must not type for ever.
  static constexpr uint32_t REPEAT_MAX_MS = 10000;
  // Undecided letters this far apart are not one word being typed.
  static constexpr uint32_t PENDING_MS = 2000;
  // A device that never says a key came up gets its buttons back this long after the entry closed.
  static constexpr uint32_t QUIET_MAX_MS = 3000;

  // Once per loop, before the reports: a text entry is on screen and nothing locks the reader.
  void setOpen(bool open);
  // A new text entry came up: what was typed for the one before is dropped.
  void restart();

  // `roleOf` null: no key is a button. Learned buttons never type, on any device.
  void report(const Report& report, uint32_t nowMs, KeyRole (*roleOf)(uint8_t usage));
  // A learned button was pressed, in a report this session may not see: the link is no keyboard, unless it is known to
  // be one.
  void learnedButtonUsed();
  // A press the raw button path read (`usage` 0: no key known). True when it must not act as a button.
  bool swallows(uint8_t usage) const;
  // Once per loop, after the reports: repeats a held key.
  void tick(uint32_t nowMs);

  // `knownKeyboard`: this device typed before.
  void linkUp(bool knownKeyboard);
  void linkDown();
  bool isKeyboard() const { return keyboard; }
  // Two different characters that are no button came in: more than a stray press, worth remembering the device for.
  bool isProven() const { return proven; }
  bool isOpen() const { return open; }

  bool take(Key& out);
  // Something was typed since the last call: the reader is in use.
  bool takeActivity();

 private:
  void push(const Key& key);
  void clearTyped();
  void holdBack(const Key& key, uint32_t nowMs);

  static constexpr uint8_t QUEUE = 24;
  Key queue[QUEUE];
  uint8_t first = 0;
  uint8_t count = 0;
  Report last;
  bool open = false;
  bool keyboard = false;
  bool proven = false;
  char decidedBy = 0;   // the first character that was no button
  bool remote = false;  // a learned button was used on this link: it stays a remote
  // Letters that also steer, typed before the device showed what it is.
  static constexpr uint8_t PENDING = 8;
  Key pending[PENDING];
  uint8_t pendingCount = 0;
  uint32_t pendingAtMs = 0;
  // The entry closed with keys maybe still down (the Enter that ended it): they act as nothing until all are up.
  bool quiet = false;
  bool quietTimed = false;
  uint32_t quietSinceMs = 0;
  bool capsLock = false;
  bool activity = false;
  uint8_t repeatUsage = 0;
  Key repeatKey;
  uint32_t repeatSinceMs = 0;
  uint32_t repeatAtMs = 0;
};

Session& session();

}  // namespace typing
