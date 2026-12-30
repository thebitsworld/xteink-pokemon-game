#include "BluetoothTyping.h"

namespace typing {
namespace {

constexpr uint8_t SHIFT = 0x22;            // left and right
constexpr uint8_t CTRL_ALT_GUI = 0xDD;     // left and right
constexpr uint8_t ERROR_ROLL_OVER = 0x01;  // too many keys down: the report names none of them
constexpr uint8_t CAPS_LOCK = 0x39;

// Usages 0x1E-0x38: the digits, the control keys (0) and the punctuation.
constexpr char PLAIN[] = "1234567890\0\0\0\0 -=[]\\\\;'`,./";
constexpr char SHIFTED[] = "!@#$%^&*()\0\0\0\0 _+{}||:\"~<>?";
constexpr uint8_t PLAIN_FIRST = 0x1E;
constexpr uint8_t PLAIN_LAST = 0x38;
static_assert(sizeof(PLAIN) == PLAIN_LAST - PLAIN_FIRST + 2 && sizeof(SHIFTED) == sizeof(PLAIN));

// Usages 0x54-0x63, Num Lock taken as on. 0x58 is the keypad's Enter.
constexpr char KEYPAD[] = "/*-+\0001234567890.";
constexpr uint8_t KEYPAD_FIRST = 0x54;
constexpr uint8_t KEYPAD_LAST = 0x63;
static_assert(sizeof(KEYPAD) == KEYPAD_LAST - KEYPAD_FIRST + 2);

char characterFor(const uint8_t usage, const uint8_t mods, const bool capsLock) {
  const bool shift = (mods & SHIFT) != 0;
  if (usage >= 0x04 && usage <= 0x1D) return static_cast<char>((shift != capsLock ? 'A' : 'a') + usage - 0x04);
  if (usage >= PLAIN_FIRST && usage <= PLAIN_LAST) return (shift ? SHIFTED : PLAIN)[usage - PLAIN_FIRST];
  if (usage >= KEYPAD_FIRST && usage <= KEYPAD_LAST) return KEYPAD[usage - KEYPAD_FIRST];
  if (usage == 0x64) return shift ? '|' : '\\';  // the extra key beside left Shift
  return 0;
}

bool holds(const Report& report, const uint8_t usage) {
  for (const uint8_t key : report.keys) {
    if (key == usage) return true;
  }
  return false;
}

bool empty(const Report& report) {
  for (const uint8_t key : report.keys) {
    if (key != 0) return false;
  }
  return true;
}

Session theSession;

}  // namespace

bool translate(const uint8_t usage, const uint8_t mods, const bool capsLock, Key& out) {
  out = {};
  switch (usage) {
    case 0x28:
    case 0x58:
      out.edit = Edit::Enter;
      return true;
    case 0x29:
      out.edit = Edit::Escape;
      return true;
    case 0x2A:
      out.edit = Edit::Backspace;
      return true;
    case 0x4C:
      out.edit = Edit::Delete;
      return true;
    case 0x4F:
      out.edit = Edit::Right;
      return true;
    case 0x50:
      out.edit = Edit::Left;
      return true;
    case 0x4A:
    case 0x52:  // Up and Down: the ends of the one field there is
      out.edit = Edit::Home;
      return true;
    case 0x4D:
    case 0x51:
      out.edit = Edit::End;
      return true;
    default:
      break;
  }
  if (mods & CTRL_ALT_GUI) return false;
  out.ch = characterFor(usage, mods, capsLock);
  return out.ch != 0;
}

void Session::clearTyped() {
  for (Key& key : queue) key = {};
  for (Key& key : pending) key = {};
  first = count = pendingCount = 0;
  repeatUsage = 0;
  capsLock = false;
}

void Session::setOpen(const bool nowOpen) {
  if (nowOpen == open) return;
  open = nowOpen;
  clearTyped();
  quiet = !open && keyboard;
  quietTimed = false;
}

void Session::restart() { clearTyped(); }

void Session::report(const Report& report, const uint32_t nowMs, KeyRole (*roleOf)(uint8_t usage)) {
  if (holds(report, ERROR_ROLL_OVER)) return;  // what was held still is, as far as anyone can tell
  if (repeatUsage != 0 && !holds(report, repeatUsage)) repeatUsage = 0;
  for (const uint8_t usage : report.keys) {
    if (usage == 0 || holds(last, usage)) continue;
    const KeyRole role = roleOf ? roleOf(usage) : KeyRole::Free;
    if (role == KeyRole::Learned) {
      learnedButtonUsed();
      continue;
    }
    if (!open) continue;
    if (usage == CAPS_LOCK) {
      capsLock = !capsLock;
      continue;
    }
    Key key;
    if (!translate(usage, report.mods, capsLock, key)) continue;
    const bool decides = key.edit == Edit::Char && (role != KeyRole::Default || (report.mods & SHIFT));
    if (!keyboard) {
      if (remote) continue;
      if (key.edit != Edit::Char) {
        pendingCount = 0;  // steering: the letters before it were too
        continue;
      }
      if (!decides) {
        holdBack(key, nowMs);
        continue;
      }
      keyboard = true;
      if (pendingCount > 0 && nowMs - pendingAtMs <= PENDING_MS) {
        for (uint8_t i = 0; i < pendingCount; ++i) push(pending[i]);
      }
      pendingCount = 0;
    }
    if (decides) {
      if (decidedBy == 0) decidedBy = key.ch;
      proven = proven || key.ch != decidedBy;
    }
    activity = true;
    push(key);
    // The last key pressed is the one that repeats, as on any computer.
    repeatUsage = key.edit == Edit::Enter || key.edit == Edit::Escape ? 0 : usage;
    repeatKey = key;
    repeatSinceMs = nowMs;
    repeatAtMs = nowMs + REPEAT_DELAY_MS;
  }
  last = report;
}

void Session::holdBack(const Key& key, const uint32_t nowMs) {
  if (pendingCount == PENDING || (pendingCount > 0 && nowMs - pendingAtMs > PENDING_MS)) pendingCount = 0;
  pending[pendingCount++] = key;
  pendingAtMs = nowMs;
}

void Session::learnedButtonUsed() {
  if (keyboard) return;
  remote = true;
  pendingCount = 0;
}

bool Session::swallows(const uint8_t usage) const {
  if (!keyboard) return false;
  if (quiet) return true;
  if (!open) return false;
  Key key;
  return usage == 0 || usage == CAPS_LOCK || translate(usage, 0, false, key);
}

void Session::tick(const uint32_t nowMs) {
  if (quiet && !quietTimed) {
    quietTimed = true;
    quietSinceMs = nowMs;
  }
  if (quiet && (empty(last) || nowMs - quietSinceMs >= QUIET_MAX_MS)) quiet = false;
  if (repeatUsage == 0 || static_cast<int32_t>(nowMs - repeatAtMs) < 0) return;
  if (nowMs - repeatSinceMs >= REPEAT_MAX_MS) {
    repeatUsage = 0;
    return;
  }
  push(repeatKey);
  activity = true;
  repeatAtMs = nowMs + REPEAT_INTERVAL_MS;  // from now: a slow frame does not pay out the repeats it missed
}

void Session::linkUp(const bool knownKeyboard) { keyboard = knownKeyboard; }

void Session::linkDown() {
  // What was typed stays; nothing is held any more.
  keyboard = proven = remote = quiet = capsLock = false;
  decidedBy = 0;
  repeatUsage = pendingCount = 0;
  last = {};
}

void Session::push(const Key& key) {
  if (count == QUEUE) return;
  queue[(first + count) % QUEUE] = key;
  ++count;
}

bool Session::take(Key& out) {
  if (!open || count == 0) return false;
  out = queue[first];
  queue[first] = {};
  first = static_cast<uint8_t>((first + 1) % QUEUE);
  --count;
  return true;
}

bool Session::takeActivity() {
  const bool was = activity;
  activity = false;
  return was;
}

Session& session() { return theSession; }

}  // namespace typing
